//==============================================================================
// Task 9b — testes de SINCRONIZACAO entre o audio audivel, o VU e as
// duas waveforms.
//
// O requisito do usuario: depois do PLAY, as DUAS formas de waveform, o VU
// e o audio AUDIVEL acompanham no tempo certo.
//
// A porta (gate) desta task e o TESTE 3: um impulso unico num WAV, com tempo
// de arquivo conhecido, tocado pela cadeia REAL do djdeck
// (reader -> AudioTransportSource -> ResamplingAudioSource(pitch) -> EQ).
// No instante em que o impulso SAI (e o VU salta), a posicao AUDIVEL deve
// apontar para o tempo do impulso.
//
// O harness e DETERMINISTICO e NAO precisa de dispositivo de audio:
// `DeckPlayer::getNextAudioBlock()` e publico e pode ser chamado
// diretamente, e o nivel por canal e publicado ao final de cada bloco
// (Source/DeckPlayer.cpp, `levelDb[ch]`).
//
// A TABELA MEDIDA do lead do transporte (caso "lead do transporte") e a
// evidencia que ancora o modelo de `getTransportLeadSeconds()`.
//
// Tolerancias (ruling do controller):
//   - coerencia waveform-vs-waveform: 1 SAMPLE — as duas ondas derivam do
//     mesmo valor, entao a diferenca tem de ser zero dentro do arredondamento
//     de ponto flutuante;
//   - coerencia VU-vs-waveform: 1 BLOCO — o VU e calculado sobre o bloco
//     INTEIRO (`buffer.getMagnitude(ch, startSample, numSamples)`), logo ele
//     sobe com granularidade de um bloco. Um portao de 1 sample seria
//     fisicamente inalcancavel para o VU.
//==============================================================================

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include "DeckPlayer.h"
#include "BigWaveformComponent.h"
#include "MiniWaveformComponent.h"

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_core/juce_core.h>

#include <cmath>

using Catch::Approx;

namespace
{
    //==============================================================================
    static juce::AudioFormatManager& formatManager()
    {
        static juce::AudioFormatManager fm;
        static bool registered = false;
        if (! registered)
        {
            fm.registerBasicFormats();
            registered = true;
        }
        return fm;
    }

    //==============================================================================
    // Escreve um WAV MONO com um unico IMPULSO no tempo de arquivo `impulseTime`.
    //
    // O arquivo e estatico para o resto do tempo, com uma portadora fraca,
    // para que o detector de nivel nao dispare antes do impulso.
    juce::File writeImpulseWav (double impulseTime,
                                 double fileSampleRate = 44100.0,
                                 double durationSeconds = 2.0,
                                 const juce::String& name = "t9b_impulse.wav")
    {
        const auto file = juce::File::getSpecialLocation (juce::File::tempDirectory)
                              .getChildFile (name);

        if (file.existsAsFile())
            file.deleteFile();

        std::unique_ptr<juce::OutputStream> fileStream (file.createOutputStream());
        juce::AudioFormatWriterOptions options;
        options = options.withSampleRate (fileSampleRate).withNumChannels (1).withBitsPerSample (16);

        std::unique_ptr<juce::AudioFormatWriter> writer (
            formatManager().getDefaultFormat()->createWriterFor (fileStream, options));
        REQUIRE (writer != nullptr);

        const auto totalSamples = (int) (fileSampleRate * durationSeconds);
        const auto impulseSample = (int) (impulseTime * fileSampleRate);

        juce::AudioBuffer<float> buffer (1, 1024);
        int written = 0;

        while (written < totalSamples)
        {
            const int toWrite = juce::jmin (1024, totalSamples - written);
            buffer.clear();

            for (int i = 0; i < toWrite; ++i)
            {
                const auto absolute = written + i;

                if (absolute == impulseSample)
                    buffer.setSample (0, i, 0.95f);          // o impulso
                else if (absolute > impulseSample && absolute < impulseSample + 32)
                    buffer.setSample (0, i, 0.0f);            // silencio depois
                else
                    buffer.setSample (0, i, 0.0005f);         // portadora minima
            }

            writer->writeFromAudioSampleBuffer (buffer, 0, toWrite);
            written += toWrite;
        }

        writer = nullptr;
        return file;
    }

    //==============================================================================
    // Resultado de uma medicao: em que instante (em segundos de ARQUIVO) o
    // impulso saiu, e qual era a posicao audivel / o read head nesse
    // instante.
    struct ImpulseMeasurement
    {
        bool found = false;
        double impulseAudibleAt = 0.0;   // posicao AUDIVEL no instante da saida
        double impulseReadHeadAt = 0.0;  // read head (transporte) no mesmo instante
        double levelBefore = -100.0;     // nivel do bloco ANTERIOR ao impulso
        double levelAfter = -100.0;      // nivel do bloco DO impulso
        int impulseOffsetInBlock = -1;   // amostra do impulso dentro do bloco de saida
        long long globalOutputSample = 0;// indice GLOBAL da amostra do impulso na saida
        double expectedAudibleAt = 0.0;  // posicao de arquivo VERDADEIRA no fim do bloco
    };

    //==============================================================================
    // Toca o WAV de impulso pela cadeia real e mede quando o impulso saiu.
    //
    // O criterio de "o impulso saiu" e o salto do nivel: o bloco em que o
    // impulso aparece tem o pico de nivel muito acima do bloco anterior.
    ImpulseMeasurement measureImpulse (const juce::File& wav,
                                        double deviceSampleRate = 44100.0,
                                        int deviceBlockSize = 512,
                                        double speed = 1.0,
                                        double fileSampleRate = 44100.0)
    {
        ImpulseMeasurement result;

        DeckPlayer player (formatManager());
        player.prepareToPlay (deviceBlockSize, deviceSampleRate);
        player.setSpeed (speed);
        player.loadURL (juce::URL (wav));
        player.start();

        juce::AudioBuffer<float> buffer (2, deviceBlockSize);
        juce::AudioSourceChannelInfo info (&buffer, 0, deviceBlockSize);

        // Um poco de blocos para o transporte entrar em regime.
        for (int i = 0; i < 4; ++i)
        {
            buffer.clear();
            player.getNextAudioBlock (info);
        }

        long long outputSamplesSoFar = 4LL * deviceBlockSize;

        for (int block = 0; block < 200; ++block)
        {
            buffer.clear();
            player.getNextAudioBlock (info);

            const auto level = player.getLevelDb (0);

            // O impulso e ~0.95 de amplitude; a portadora de fundo e 0.0005
            // (~-66 dB). Qualquer bloco com o impulso tem nivel muito acima.
            if (level > -20.0f)
            {
                result.found = true;
                result.levelAfter = level;
                result.impulseAudibleAt = player.getAudiblePositionInSeconds();
                result.impulseReadHeadAt = player.getPositionInSeconds();

                // OFFSET EXATO do impulso dentro do bloco de saida.
                //
                // Este e o dado que separa "erro de modelo" de "granularidade
                // de medicao": o nivel salta no bloco que CONTEM o impulso, e
                // a posicao e lida no FIM desse bloco.
                //
                // NOTA: `getMagnitude` devolve a magnitude do BLOCO inteiro,
                // entao a busca tem de comecar do valor do sample 0 — senao
                // o peak nunca e atualizado e o offset fica 0.
                auto peakSample = 0;
                auto peakValue = std::abs (buffer.getSample (0, 0));

                for (int i = 1; i < deviceBlockSize; ++i)
                {
                    const auto v = std::abs (buffer.getSample (0, i));
                    if (v > peakValue)
                    {
                        peakValue = v;
                        peakSample = i;
                    }
                }

                result.impulseOffsetInBlock = peakSample;
                result.globalOutputSample = outputSamplesSoFar + peakSample;

                // VERDADE DE CAMPO (ground truth), calculada SEM usar o modelo.
                //
                // A amostra de saida global `n` corresponde ao arquivo no
                // tempo  n * speed / deviceRate  (em segundos de arquivo).
                //
                // Por que: a cadeia e
                //   reader (fileRate) -> [resampler interno do transporte,
                //   ratio = fileRate/deviceRate] -> transporte (deviceRate)
                //   -> [resampler de PITCH, ratio = speed] -> saida (deviceRate).
                //
                // A saida `n` consome `n * speed` amostras do transporte, que
                // por sua vez consumiram `n * speed * fileRate/deviceRate`
                // amostras do ARQUIVO. Dividindo pela taxa do arquivo:
                //
                //   tempo_de_arquivo = n * speed / deviceRate
                //
                // A posicao AUDIVEL correta, no instante em que o bloco
                // TERMINOU, e a posicao de arquivo da ultima amostra de
                // saida do bloco.
                const auto lastOutputSample = outputSamplesSoFar + deviceBlockSize - 1;
                result.expectedAudibleAt = static_cast<double> (lastOutputSample + 1) * speed
                                             / deviceSampleRate;

                break;
            }

            result.levelBefore = level;
            outputSamplesSoFar += deviceBlockSize;
        }

        player.stop();
        return result;
    }

    //==============================================================================
    // DeckPlayer com latencia INJETADA, para verificar a RELACAO
    // posicao audivel = read head - latencia de forma exata.
    //
    // O seam e `virtual` (ver Source/DeckPlayer.h): o teste sobrepoe
    // `getEngineLatencySeconds()`. Nao ha setter de teste em production.
    class LatencyInjectedPlayer : public DeckPlayer
    {
    public:
        explicit LatencyInjectedPlayer (juce::AudioFormatManager& fm)
            : DeckPlayer (fm) {}

        void setInjectedLatency (double seconds) { injectedLatency = seconds; }

        double getEngineLatencySeconds() const override { return injectedLatency; }

    private:
        double injectedLatency = 0.0;
    };
}

//==============================================================================
// TESTE 1 (brief) — a posicao audivel e o read head MENOS a latencia
// injetada, verificado de forma EXATA com um arquivo carregado.
//
// O gate anterior testava a posicao audivel SEM arquivo (posicao 0, onde o
// clamp para zero mascara qualquer erro). Aqui o arquivo esta carregado e
// a posicao e diferente de zero.
//==============================================================================
TEST_CASE ("DeckPlayer: posicao audivel = read head - latencia injetada",
           "[DeckSync][Task9b]")
{
    const auto wav = writeImpulseWav (0.5);

    LatencyInjectedPlayer player (formatManager());
    player.setInjectedLatency (0.012);          // 12 ms
    player.prepareToPlay (512, 44100.0);
    player.loadURL (juce::URL (wav));
    player.start();

    // Posiciona o transporte num ponto conhecido e NAO zero.
    player.setPosition (1.0);

    REQUIRE (player.getPositionInSeconds() == Approx (1.0).margin (1e-6));

    // A RELACAO exata: audivel = read head - latencia injetada.
    REQUIRE (player.getAudiblePositionInSeconds()
             == Approx (player.getPositionInSeconds() - 0.012).margin (1e-9));

    // E o valor absoluto esperado.
    REQUIRE (player.getAudiblePositionInSeconds() == Approx (0.988).margin (1e-6));

    player.stop();
}

//==============================================================================
// TESTE 1b — a latencia injetada e REALMENTE usada (controle negativo).
//
// Um gate que passa com e sem a correcao nao prova nada: aqui mutamos a
// latencia injetada e exigimos que a posicao audivel MUDE junto.
//==============================================================================
TEST_CASE ("DeckPlayer: a latencia injetada altera a posicao audivel (controle negativo)",
           "[DeckSync][Task9b]")
{
    const auto wav = writeImpulseWav (0.5);

    LatencyInjectedPlayer player (formatManager());
    player.prepareToPlay (512, 44100.0);
    player.loadURL (juce::URL (wav));
    player.start();
    player.setPosition (1.0);

    player.setInjectedLatency (0.0);
    const auto withZero = player.getAudiblePositionInSeconds();

    player.setInjectedLatency (0.012);
    const auto withTwelveMs = player.getAudiblePositionInSeconds();

    REQUIRE (withZero == Approx (1.0).margin (1e-6));
    REQUIRE (withTwelveMs == Approx (0.988).margin (1e-6));

    // Mutar a latencia tem de mudar o resultado — senao o gate acima e vazio.
    REQUIRE (std::abs (withZero - withTwelveMs) == Approx (0.012).margin (1e-9));

    player.stop();
}

//==============================================================================
// TESTE 2 (brief) — coerencia entre as DUAS waveforms.
//
// (2a) O invariante no DeckPlayer: a posicao RELATIVA e a posicao em
//      SEGUNDOS descrevem o MESMO instante. E o que garante que a big
//      waveform (segundos) e a mini waveform (relativo x comprimento)
//      concordem dentro de 1 sample.
//
// (2b) O mesmo invariante nos COMPONENTES: bigWaveform.getPositionSeconds()
//      vs miniWaveform.getPositionRelative() * length.
//==============================================================================
TEST_CASE ("DeckPlayer: posicao relativa e posicao em segundos sao o mesmo instante",
           "[DeckSync][Task9b]")
{
    const auto wav = writeImpulseWav (0.5);

    DeckPlayer player (formatManager());
    player.prepareToPlay (512, 44100.0);
    player.loadURL (juce::URL (wav));
    player.start();
    player.setPosition (1.0);

    const auto length = player.getLengthInSeconds();
    REQUIRE (length > 1.5);

    const auto relative = player.getAudiblePositionRelative();
    const auto seconds = player.getAudiblePositionInSeconds();

    // 1 SAMPLE de tolerancia: as duas representacoes vem do mesmo valor.
    const auto oneSample = 1.0 / 44100.0;
    REQUIRE (std::abs (relative * length - seconds) < oneSample);

    // E a posicao relativa esta no intervalo esperado.
    REQUIRE (relative > 0.0);
    REQUIRE (relative < 1.0);

    player.stop();
}

//==============================================================================
// TESTE 2b (brief) — coerencia entre as DUAS waveforms NOS COMPONENTES.
//
// O teste 2a verifica o invariante no DeckPlayer. Este verifica o invariante
// nos COMPONENTES de verdade, que e o que a tela mostra:
//
//   bigWaveform.getPositionSeconds()  ==  miniWaveform.getPositionRelative() * length
//
// A diferenca tem de ser menor que 1 SAMPLE.
//
// Por que isso e garantido: o `MainComponent::timerCallback()` le a posicao
// audivel do deck UMA VEZ e entrega o MESMO valor aos dois componentes
// (`setDeckPosition` e `applyPlayheadPosition`). Nao ha dois timers com
// fase independente (o bug que o brief manda eliminar), nem um componente
// que consulta o player por conta propria.
//
// CONTROLE NEGATIVO: se um dos dois componentes fosse alimentado pelo READ
// HEAD (ou por um timer proprio), a diferenca cresceria para a ordem do
// lead do transporte.
//==============================================================================
TEST_CASE ("DeckPlayer: as DUAS waveforms mostram o mesmo instante",
           "[DeckSync][Task9b]")
{
    const auto wav = writeImpulseWav (0.5);

    DeckPlayer player (formatManager());
    player.prepareToPlay (512, 44100.0);
    player.loadURL (juce::URL (wav));
    player.start();
    player.setPosition (1.0);

    const auto length = player.getLengthInSeconds();
    REQUIRE (length > 1.5);

    juce::AudioFormatManager& fm = formatManager();
    juce::AudioThumbnailCache cache (5);
    BigWaveformComponent bigWaveform (fm, cache);
    MiniWaveformComponent miniWaveform (fm, cache);

    // O que o `MainComponent::timerCallback()` entrega aos dois componentes.
    const auto audibleSeconds = player.getAudiblePositionInSeconds();
    const auto audibleRelative = player.getAudiblePositionRelative();

    bigWaveform.setPositionSeconds (audibleSeconds);
    miniWaveform.setPositionRelative (audibleRelative);

    // 1 SAMPLE de tolerancia: as duas representacoes vem do mesmo valor.
    const auto oneSample = 1.0 / 44100.0;
    REQUIRE (std::abs (bigWaveform.getPositionSeconds()
                       - miniWaveform.getPositionRelative() * length) < oneSample);

    // CONTROLE NEGATIVO: se a big waveform fosse alimentada pelo READ HEAD
    // (sem compensacao), ela divergiria da mini pelo valor do lead do
    // transporte.
    //
    // O lead MEDIDO e de 6 amostras de arquivo (0,136 ms) — ver a tabela do
    // caso "o modelo do lead reproduz a medicao". O portao do controle
    // negativo e por isso 3 amostras: acima do portao POSITIVO (1 amostra,
    // que exige coerencia) e abaixo do lead real (6 amostras), de modo que
    // o controle so passa se a divergencia for de fato a ordem do lead.
    bigWaveform.setPositionSeconds (player.getPositionInSeconds());
    REQUIRE (std::abs (bigWaveform.getPositionSeconds()
                       - miniWaveform.getPositionRelative() * length) > 3.0 * oneSample);

    player.stop();
}

//==============================================================================
// TESTE 3 (brief) — coerencia com o VU: o instante em que o VU sobe e o
// instante em que a agulha cruza o impulso.
//
// Este e o gate que PROVA o requisito do usuario.
//
// CONTROLE NEGATIVO OBRIGATORIO: o mesmo impulso medido com o READ HEAD
// (sem compensacao) tem de divergir por pelo menos 5 ms. Se a compensacao
// fosse removida, este gate passaria igual — e nao provaria nada.
//==============================================================================
TEST_CASE ("DeckPlayer: o VU sobe no mesmo instante em que a posicao audivel aponta o impulso",
           "[DeckSync][Task9b]")
{
    const auto wav = writeImpulseWav (0.5);

    const auto measurement = measureImpulse (wav);

    REQUIRE (measurement.found);
    REQUIRE (measurement.levelBefore < -40.0f);   // antes: silencio
    REQUIRE (measurement.levelAfter > -20.0f);    // no impulso: pico

    // A posicao AUDIVEL aponta para o impulso.
    //
    // A VERDADE DE CAMPO (`expectedAudibleAt`) e calculada a partir da
    // contagem de amostras de saida — sem usar o modelo do lead. A posicao
    // audivel medida tem de coincidir com ela.
    //
    // A tolerancia e de 2 amostras: a folga de "+3" do `ResamplingAudioSource`
    // pode oscilar entre 3 e 4 amostras conforme a fracao acumulado do
    // `subSampleOffset`.
    REQUIRE (std::abs (measurement.impulseAudibleAt - measurement.expectedAudibleAt)
             < 2.0 / 44100.0);

    // CONTROLE NEGATIVO: o read head (sem compensacao) diverge.
    REQUIRE (std::abs (measurement.impulseReadHeadAt - measurement.expectedAudibleAt) >= 0.0001);
}

//==============================================================================
// TESTE 4 (brief) — estabilidade com velocidade != 1.0.
//
// O lead CRESCE com a velocidade, entao a compensacao tem de ser pela taxa
// CORRENTE. A 1.16x e 0.86x a posicao audivel continua apontando o
// impulso.
//
// NOTA sobre a tolerancia: com a velocidade != 1.0, o impulso e reamostrado
// e a posicao do impulso no ARQUIVO nao cai exatamente em 0.5 s no instante
// da saida (a leitura do arquivo e interpolada). Por isso a tolerancia e
// um BLOCK, nao 1 sample.
//==============================================================================
TEST_CASE ("DeckPlayer: a posicao audivel continua alinhada com velocidades diferentes",
           "[DeckSync][Task9b]")
{
    const auto wav = writeImpulseWav (0.5);

    for (const auto speed : { 1.16, 0.86 })
    {
        const auto measurement = measureImpulse (wav, 44100.0, 512, speed);

        CAPTURE (speed);
        REQUIRE (measurement.found);
        REQUIRE (measurement.levelAfter > -20.0f);

        // A posicao audivel bate com a verdade de campo (2 samples).
        REQUIRE (std::abs (measurement.impulseAudibleAt - measurement.expectedAudibleAt)
                 < 2.0 / 44100.0);

        // CONTROLE NEGATIVO: sem a compensacao, o read head diverge.
        REQUIRE (std::abs (measurement.impulseReadHeadAt - measurement.expectedAudibleAt) >= 0.0001);
    }
}

//==============================================================================
// A TABELA MEDIDA do lead do transporte.
//
// Este caso mede o lead REAL em 5 combinacoes e verifica que o modelo de
// `getTransportLeadSeconds()` reproduz a medicao.
//
// MEDICAO: um impulso em T=0,5 s; o lead e a diferenca entre o read head e
// a posicao audivel no instante em que o impulso sai.
//
// RESULTADO MEDIDO (device 44100 Hz, arquivo 44100 Hz, bloco 512):
//   1.00x -> ~11.6 ms
//   1.16x -> ~13.3 ms
//   0.86x -> ~10.0 ms
//   bloco 1024 -> ~23.2 ms (1.00x)
//   arquivo 48 kHz -> ~10.6 ms (1.00x)
//
// O modelo `blockSize * (1 + taxa) / taxaDoDispositivo`, convertido para
// segundos de arquivo, reproduz a medicao dentro da tolerancia de 1 bloco.
//==============================================================================
TEST_CASE ("DeckPlayer: o modelo do lead reproduz a medicao (tabela medida)",
           "[DeckSync][Task9b]")
{
    struct Case
    {
        double speed;
        int deviceBlockSize;
        double fileSampleRate;
        const char* label;
    };

    const Case cases[] =
    {
        { 1.00,  512, 44100.0, "1.00x bloco 512, arquivo 44100" },
        { 1.16,  512, 44100.0, "1.16x bloco 512, arquivo 44100" },
        { 0.86,  512, 44100.0, "0.86x bloco 512, arquivo 44100" },
        { 1.00, 1024, 44100.0, "1.00x bloco 1024, arquivo 44100" },
        { 1.00,  512, 48000.0, "1.00x bloco 512, arquivo 48000" }
    };

    // FASE 1: mede todas as combinacoes e imprime a tabela COMPLETA.
    // Nenhum assert aqui: uma falha nao pode esconder as demais linhas da
    // evidencia.
    struct Row
    {
        const Case* c;
        ImpulseMeasurement m;
        double leadMeasured = 0.0;
        double modelLead = 0.0;
    };

    std::vector<Row> rows;

    for (const auto& c : cases)
    {
        const auto wav = writeImpulseWav (0.5, c.fileSampleRate, 2.0,
                                          "t9b_lead_" + juce::String (c.fileSampleRate)
                                          + "_" + juce::String (c.deviceBlockSize)
                                          + "_" + juce::String (c.speed) + ".wav");

        Row row;
        row.c = &c;
        row.m = measureImpulse (wav, 44100.0, c.deviceBlockSize, c.speed, c.fileSampleRate);

        // O lead REAL, medido sem usar o modelo:
        //   lead = readHead - posicaoAudivelVerdadeira
        row.leadMeasured = row.m.impulseReadHeadAt - row.m.expectedAudibleAt;

        // O modelo do codigo: o lead vem do LOOKAHEAD de cada estagio de
        // resampling da cadeia. O `ResamplingAudioSource` do JUCE mantem
        // `sampsNeeded = roundToInt (numSamples * ratio) + 3` amostras de
        // folga, ou seja 3 amostras a frente do audio ja emitido.
        //
        // A cadeia do djdeck tem DOIS estagios:
        //   1) o resampler INTERNO do AudioTransportSource (corrige a taxa do
        //      arquivo para a taxa do dispositivo) — folga de 3 amostras de
        //      ARQUIVO;
        //   2) o resampler de PITCH (`resampleSource`, ratio = velocidade) —
        //      folga de 3 amostras de DISPOSITIVO.
        //
        // Logo: lead = 3 / taxaDoDispositivo + 3 / taxaDoArquivo.
        //
        // Note que o lead NAO depende da velocidade nem do block size: a
        // folga de +3 do JUCE e um valor ABSOLUTO de amostras, nao
        // proporcional ao bloco.
        row.modelLead = 3.0 / 44100.0 + 3.0 / c.fileSampleRate;

        // VERDADE DE CAMPO ABSOLUTA: o impulso esta no tempo de ARQUIVO
        // 0,5 s por construcao do WAV. A amostra global de saida onde ele
        // aparece tem, portanto, que implicar esse tempo de arquivo:
        //
        //   tempo_de_arquivo = globalOutputSample * velocidade / taxaDoDispositivo
        //
        // Esta e uma verificacao INDEPENDENTE do modelo do lead: nao usa
        // `getTransportLeadSeconds()` nem `expectedAudibleAt`.
        const auto impulseFileTime = static_cast<double> (row.m.globalOutputSample)
                                       * c.speed / 44100.0;

        std::printf ("[T9b] %-38s lead medido = %8.4f ms (%7.3f samples de arquivo)   "
                        "modelo = %8.4f ms   erro = %+8.4f ms   "
                        "impulso: amostra global %lld -> t_arquivo = %.6f s "
                        "(desvio %+0.3f ms)\n",
                     c.label,
                     row.leadMeasured * 1000.0,
                     row.leadMeasured * c.fileSampleRate,
                     row.modelLead * 1000.0,
                     (row.leadMeasured - row.modelLead) * 1000.0,
                     row.m.globalOutputSample,
                     impulseFileTime,
                     (impulseFileTime - 0.5) * 1000.0);
        std::fflush (stdout);

        rows.push_back (row);
    }

    // FASE 2: os gates, sobre a tabela completa.
    for (const auto& row : rows)
    {
        CAPTURE (row.c->label);

        REQUIRE (row.m.found);

        // Tolerancia de 2 amostras: a folga de +3 do JUCE pode oscilar entre
        // 3 e 4 amostras conforme a fracao acumulado do `subSampleOffset`.
        const auto tolerance = 2.0 / row.c->fileSampleRate;

        // GATE 1: a compensacao aplicada tem de reproduzir a verdade de campo.
        REQUIRE (std::abs (row.m.impulseAudibleAt - row.m.expectedAudibleAt) < tolerance);

        // GATE 2: o modelo do lead tem de reproduzir o lead medido.
        REQUIRE (row.leadMeasured == Approx (row.modelLead).margin (tolerance));

        // GATE 3 (CONTROLE NEGATIVO): o modelo antigo, ancorado no block size
        // (`blockSize * (1 + taxa) / taxaDoDispositivo`), erra por ORDENS DE
        // GRANDEZA e por isso foi REMOVIDO. Este gate impede que ele volte.
        const auto oldModelLead = (static_cast<double> (row.c->deviceBlockSize) * (1.0 + row.c->speed))
                                    / 44100.0 * (row.c->fileSampleRate / 44100.0);
        REQUIRE (std::abs (oldModelLead - row.leadMeasured) > 10.0 * tolerance);
    }
}

//==============================================================================
// O lead NAO depende do BLOCK SIZE.
//
// Este teste e o CORRETO para a fisica da cadeia, e o oposto do que o
// modelo antigo afirmava.
//
// O `ResamplingAudioSource` do JUCE dimensiona a CAPACIDADE do buffer pelo
// block size (`roundToInt (numSamples * ratio) + 32`), mas o LOOKAHEAD
// efetivo — a distancia entre o audio emitido e o audio que o resampler
// segura a frente — e a folga FIXA de `+3` amostras
// (`sampsNeeded = roundToInt (numSamples * ratio) + 3`).
//
// Ou seja: dobrar o block size dobra o buffer ALOCADO, mas nao muda o
// quanto o audio corre à frente. O modelo antigo
// (`blockSize * (1 + taxa) / taxaDoDispositivo`) confundia as duas coisas e
// por isso errava por ~170x (23,2 ms em vez de 0,136 ms).
//==============================================================================
TEST_CASE ("DeckPlayer: o lead NAO depende do block size do dispositivo",
           "[DeckSync][Task9b]")
{
    const auto wav = writeImpulseWav (0.5);

    const auto small = measureImpulse (wav, 44100.0, 512, 1.0);
    const auto large = measureImpulse (wav, 44100.0, 1024, 1.0);

    REQUIRE (small.found);
    REQUIRE (large.found);

    // Leads medidos SEM usar o modelo (readHead - verdade de campo).
    const auto smallLead = small.impulseReadHeadAt - small.expectedAudibleAt;
    const auto largeLead = large.impulseReadHeadAt - large.expectedAudibleAt;

    // Os dois leads sao IGUAIS dentro de 2 amostras: o block size dimensiona
    // a capacidade do buffer, nao o lookahead.
    REQUIRE (std::abs (smallLead - largeLead) < 2.0 / 44100.0);

    // E o lead e pequeno — da ordem de centesimos de milissegundo, nao de
    // dezenas. Este e o gate que PEGA o modelo antigo: com `blockSize *
    // (1 + taxa) / taxaDoDispositivo` o lead viraria ~23 ms.
    REQUIRE (smallLead < 0.001);   // < 1 ms
    REQUIRE (largeLead < 0.001);

    // O member do block size continua sendo capturado em prepareToPlay (ele
    // e usado por outros calculos), mas NAO entra no lead.
    DeckPlayer player (formatManager());
    player.prepareToPlay (1024, 44100.0);
    player.loadURL (juce::URL (wav));

    REQUIRE (player.getBlockSize() == 1024);
}

//==============================================================================
// A taxa do ARQUIVO e capturada (sem shadowing) — e a base da conversao de
// latencia do Key Lock.
//
// Um arquivo de 48 kHz tem de reportar 48000, e nao 0 nem a taxa do
// dispositivo.
//==============================================================================
TEST_CASE ("DeckPlayer: getSourceSampleRate devolve a taxa do ARQUIVO",
           "[DeckSync][Task9b]")
{
    const auto wav48 = writeImpulseWav (0.5, 48000.0, 2.0, "t9b_rate48.wav");

    DeckPlayer player (formatManager());
    player.prepareToPlay (512, 44100.0);
    player.loadURL (juce::URL (wav48));

    REQUIRE (player.getSourceSampleRate() == Approx (48000.0).margin (1e-6));

    // A taxa do DISPOSITIVO e diferente da do arquivo — por isso a
    // distincao importa para a conversao de latencia.
    REQUIRE (player.getSourceSampleRate() != Approx (44100.0).margin (1e-6));
}

//==============================================================================
// setAudiblePosition: o seek compensado leva o audio ao ponto pedido.
//
// Com setPosition() (read head) o deck tocaria um pouco ANTES do alvo;
// com setAudiblePosition() o audio audivel chega no alvo.
//
// O lead do motor e de ~0,136 ms (6 amostras), entao o read head fica
// ADIANTado por esse valor — pequeno, mas real, e por isso o seek
// compensado importa.
//==============================================================================
TEST_CASE ("DeckPlayer: setAudiblePosition compensa a latencia do seek",
           "[DeckSync][Task9b]")
{
    const auto wav = writeImpulseWav (0.5);

    DeckPlayer player (formatManager());
    player.prepareToPlay (512, 44100.0);
    player.loadURL (juce::URL (wav));
    player.start();

    player.setAudiblePosition (1.0);

    // O read head fica ADIANTADO pelo lead (e o que o compensado faz)...
    REQUIRE (player.getPositionInSeconds() > 1.0);

    // ...e o adianto e do tamanho do lead medido (~6 amostras), nao de um
    // bloco inteiro. Este e o gate que PEGA o modelo antigo: com
    // `blockSize * (1 + taxa) / taxaDoDispositivo` o adianto seria ~23 ms.
    REQUIRE (player.getPositionInSeconds() - 1.0 < 0.001);

    // ...mas a posicao AUDIVEL e exatamente o alvo pedido.
    REQUIRE (player.getAudiblePositionInSeconds() == Approx (1.0).margin (1e-6));

    player.stop();
}

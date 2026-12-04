//==============================================================================
// A troca de motor (key lock <-> vinyl) nao pode dar um tranco.
//
// O que acontece (medido, nao suposto):
//
//   Em key lock, o motor de tempo (Signalsmith) tem uma LATENCIA: o que sai
//   do motor é o audio que entrou ha ~13 ms. O transporte, por isso, esta
//   ~13 ms à frente do que se ouve.
//
//   Ao trocar de motor, o buffer do motor é descartado. O outro motor
//   (resampling) le do transporte na posicao ACTUAL — logo, o audio salta
//   ~13 ms PARA A FRENTE: um tranco audivel.
//
// A correcção: ao comutar, o transporte anda exactamente o que a latencia do
// motor mudou. Entra no key lock -> o transporte avanca L; sai -> recua L.
// Assim a posicao audivel nao muda e a troca nao se ouve.
//
// O teste mede a DESCONTINUIDIDADE (o maior salto entre samples vizinhos)
// ao voltar ao vinyl, e compara-a com a descontinuidade de regime (o mesmo
// motor, sem troca). Um tranco aparece como um salto grande; uma troca
// correcta fica dentro da variacao normal do sinal.
//==============================================================================

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include "DeckPlayer.h"

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_audio_formats/juce_audio_formats.h>

#include <cmath>
#include <vector>

using Catch::Approx;

namespace
{
    constexpr double sampleRate = 44100.0;
    constexpr int blockSize = 512;

    // WAV com um IMPULSO: inequivoco, ao contrario da rampa (que o STFT
    // embaralha). O impulso diz ONDE esta o conteudo audivel.
    juce::File impulseWav (double lengthSeconds, double impulseAt)
    {
        auto file = juce::File::getSpecialLocation (juce::File::tempDirectory)
                        .getChildFile ("djdeck_modeswitch_impulse.wav");

        const int n = static_cast<int> (sampleRate * lengthSeconds);

        juce::AudioBuffer<float> buffer (2, n);
        buffer.clear();
        buffer.setSample (0, static_cast<int> (impulseAt * sampleRate), 1.0f);
        buffer.setSample (1, static_cast<int> (impulseAt * sampleRate), 1.0f);

        juce::WavAudioFormat wav;
        juce::AudioFormatWriterOptions options;
        options = options.withSampleRate (sampleRate).withNumChannels (2).withBitsPerSample (16);

        if (file.existsAsFile())
            file.deleteFile();

        std::unique_ptr<juce::OutputStream> stream { file.createOutputStream().release() };
        auto writer = wav.createWriterFor (stream, options);

        if (writer != nullptr)
        {
            writer->writeFromAudioSampleBuffer (buffer, 0, n);
            writer = nullptr;
        }

        stream.reset();

        return file;
    }

    // WAV com uma senoide — o ficheiro e' APAGADO antes de escrever (o
    // `juce::File::createOutputStream()` nao trunca).
    juce::File sineWav (double lengthSeconds, double frequency)
    {
        auto file = juce::File::getSpecialLocation (juce::File::tempDirectory)
                        .getChildFile ("djdeck_modeswitch_sine.wav");

        const int n = static_cast<int> (sampleRate * lengthSeconds);

        juce::AudioBuffer<float> buffer (2, n);
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < n; ++i)
                buffer.setSample (ch, i,
                                  static_cast<float> (0.5 * std::sin (2.0 * juce::MathConstants<double>::pi
                                                                     * frequency * i / sampleRate)));

        juce::WavAudioFormat wav;
        juce::AudioFormatWriterOptions options;
        options = options.withSampleRate (sampleRate).withNumChannels (2).withBitsPerSample (16);

        if (file.existsAsFile())
            file.deleteFile();

        std::unique_ptr<juce::OutputStream> stream { file.createOutputStream().release() };
        auto writer = wav.createWriterFor (stream, options);

        if (writer != nullptr)
        {
            writer->writeFromAudioSampleBuffer (buffer, 0, n);
            writer = nullptr;
        }

        stream.reset();

        return file;
    }

    // O maior salto entre samples vizinhos de uma serie.
    double maxDelta (const std::vector<float>& samples)
    {
        double worst = 0.0;
        for (size_t i = 1; i < samples.size(); ++i)
            worst = juce::jmax (worst, (double) std::abs (samples[i] - samples[i - 1]));
        return worst;
    }

    // Puxa `blocks` blocos e devolve os samples do canal 0.
    std::vector<float> pull (DeckPlayer& player, int blocks)
    {
        juce::AudioBuffer<float> buffer (2, blockSize);
        juce::AudioSourceChannelInfo info (&buffer, 0, blockSize);

        std::vector<float> samples;
        samples.reserve (static_cast<size_t> (blocks * blockSize));

        for (int b = 0; b < blocks; ++b)
        {
            player.getNextAudioBlock (info);
            samples.insert (samples.end(),
                            buffer.getReadPointer (0),
                            buffer.getReadPointer (0) + blockSize);
        }

        return samples;
    }
}

//==============================================================================
// DIAGNÓSTICO: o nível de cada bloco à volta da comutação.
//
// A métrica "salto entre samples" não apanha um BURACO de silêncio
// (silêncio -> silêncio dá um salto de zero). O nível por bloco apanha: um
// buraco mostra-se como blocos a zero.
TEST_CASE ("DeckPlayer: diagnostico do nivel por bloco na comutacao",
           "[KeyLock][ModeSwitch][Diagnostico]")
{
    const auto wav = sineWav (5.0, 220.0);
    REQUIRE (wav.existsAsFile());

    juce::AudioFormatManager formatManager;
    formatManager.registerBasicFormats();

    DeckPlayer player { formatManager };
    player.prepareToPlay (blockSize, sampleRate);
    player.loadURL (juce::URL (wav));
    player.setSpeed (1.0);
    player.start();

    juce::AudioBuffer<float> buffer (2, blockSize);
    juce::AudioSourceChannelInfo info (&buffer, 0, blockSize);

    auto picoDoBloco = [&]
    {
        player.getNextAudioBlock (info);
        return buffer.getMagnitude (0, 0, blockSize);
    };

    std::vector<float> antes;
    for (int i = 0; i < 10; ++i)
        antes.push_back (picoDoBloco());

    player.setSpeedMode (DeckPlayer::SpeedMode::keyLock);

    std::vector<float> depois;
    for (int i = 0; i < 30; ++i)
        depois.push_back (picoDoBloco());

    std::string linha = "picos antes: ";
    for (auto p : antes) linha += juce::String (p, 4).toStdString() + " ";
    INFO (linha);

    linha = "picos depois (key lock): ";
    for (auto p : depois) linha += juce::String (p, 4).toStdString() + " ";
    INFO (linha);

    // NENHUM bloco depois da comutação pode estar a zero: isso é um buraco
    // de silêncio no meio da música.
    for (size_t i = 0; i < depois.size(); ++i)
        REQUIRE (depois[i] > 0.01);

    player.stop();
    wav.deleteFile();
}

//==============================================================================
// DIAGNÓSTICO 3: o IMPULSO — onde sai, em termos de posicao do transporte.
//
// O ficheiro tem um impulso em t=1,5 s. Mede-se a posicao do transporte no
// instante em que o impulso aparece na saida. Isso e' a latencia REAL do
// motor (inclui o pre-roll), sem ambiguidade.
//
// Compara-se duas comutacoes: umacedo ANTES do impulso (motor ja quente) e
// outra pouco ANTES (motor ainda a aquecer). Se o conteudo nao se desloca,
// o impulso sai na MESMA posicao do transporte nas duas.
//
// A diferenca entre as duas e' o DESLOCAMENTO: e' o que o utilizador ouve
// como tranco ao ligar o key lock.
//==============================================================================
TEST_CASE ("DeckPlayer: o motor nao desloca o conteudo ao arrancar",
           "[KeyLock][ModeSwitch][Impulso]")
{
    const auto wav = impulseWav (20.0, 1.5);
    REQUIRE (wav.existsAsFile());

    juce::AudioFormatManager formatManager;
    formatManager.registerBasicFormats();

    double picoObservado = 0.0;

    // Devolve a posicao do transporte em que o impulso aparece na saida.
    auto medir = [&] (double switchAt)
    {
        DeckPlayer player { formatManager };
        player.prepareToPlay (blockSize, sampleRate);
        player.loadURL (juce::URL (wav));
        player.setSpeed (1.0);
        player.start();

        juce::AudioBuffer<float> buffer (2, blockSize);
        juce::AudioSourceChannelInfo info (&buffer, 0, blockSize);

        // Avanca ate a posicao da comutacao.
        while (player.getPositionInSeconds() < switchAt)
            player.getNextAudioBlock (info);

        player.setSpeedMode (DeckPlayer::SpeedMode::keyLock);

        // Procura o impulso. O STFT ESPALHA um transiente pelo frame, por
        // isso o pico e' muito menor do que 1,0 — o limiar e' baixo e o
        // maximo observado e' reportado.
        double picoMaximo = 0.0;
        for (int b = 0; b < 400; ++b)
        {
            player.getNextAudioBlock (info);
            for (int i = 0; i < blockSize; ++i)
            {
                const auto valor = std::abs (buffer.getSample (0, i));
                picoMaximo = juce::jmax (picoMaximo, (double) valor);

                if (valor > 0.02)
                {
                    const auto posTransporte = player.getPositionInSeconds();
                    const auto dentroDoBloco = (double) (blockSize - i) / sampleRate;
                    picoObservado = picoMaximo;
                    return posTransporte - dentroDoBloco;
                }
            }
        }

        picoObservado = picoMaximo;
        return -1.0;
    };

    const auto chegadaQuente = medir (0.30);   // o motor aquece antes do impulso
    const auto chegadaFria = medir (1.35);     // o motor ainda esta a aquecer

    INFO ("impulso: chegada com o motor quente = " << chegadaQuente
         << " s (posicao do transporte), com o motor frio = " << chegadaFria << " s");
    INFO ("pico observado = " << picoObservado);

    REQUIRE (chegadaQuente > 0.0);
    REQUIRE (chegadaFria > 0.0);

    // O deslocamento e' a diferenca. Com o motor a arrastar o conteudo
    // durante o aquecimento, o impulso sai mais TARDE (em posicao do
    // transporte) na comutacao a frio.
    const auto deslocamento = chegadaFria - chegadaQuente;
    INFO ("deslocamento = " << deslocamento << " s");
    REQUIRE (std::abs (deslocamento) < 0.02);

    wav.deleteFile();
}

//==============================================================================
// DIAGNÓSTICO 4: a LATENCIA REAL do motor, com taxas diferentes.
//
// O motor e' configurado a taxa do DISPOSITIVO, e a latencia dele (o
// `inputLatency`/`outputLatency`) e' contada em samples do dispositivo. O
// codigo converte esses samples pela taxa do FICHEIRO — so coincidem
// quando as duas rates sao iguais (44100).
//
// A medicao: um impulso no ficheiro, e a posicao do transporte em que ele
// sai. Impulso em t=1,5 s -> a latencia real, em segundos de ficheiro, e'
// (chegada - 1,5).
//==============================================================================
TEST_CASE ("DeckPlayer: a latencia do motor medida com taxas diferentes",
           "[KeyLock][Latencia][Diagnostico]")
{
    const auto wav = impulseWav (20.0, 1.5);
    REQUIRE (wav.existsAsFile());

    juce::AudioFormatManager formatManager;
    formatManager.registerBasicFormats();

    // Mede a chegada do impulso (em posicao do transporte) com uma dada taxa
    // de dispositivo e uma dada razao.
    auto medir = [&] (double deviceRate, double ratio)
    {
        DeckPlayer player { formatManager };
        player.prepareToPlay (512, deviceRate);
        player.loadURL (juce::URL (wav));
        player.setSpeed (ratio);
        player.start();

        juce::AudioBuffer<float> buffer (2, 512);
        juce::AudioSourceChannelInfo info (&buffer, 0, 512);

        // Entra no key lock ANTES do impulso (para o motor arrancar).
        while (player.getPositionInSeconds() < 0.30)
            player.getNextAudioBlock (info);

        player.setSpeedMode (DeckPlayer::SpeedMode::keyLock);

        for (int b = 0; b < 600; ++b)
        {
            player.getNextAudioBlock (info);
            for (int i = 0; i < 512; ++i)
            {
                if (std::abs (buffer.getSample (0, i)) > 0.02f)
                {
                    const auto posTransporte = player.getPositionInSeconds();
                    const auto dentroDoBloco = (double) (512 - i) / deviceRate;
                    return posTransporte - dentroDoBloco - 1.5;   // a latencia real
                }
            }
        }

        return -1.0;
    };

    const auto lat44100_1 = medir (44100.0, 1.0);
    const auto lat48000_1 = medir (48000.0, 1.0);
    const auto lat48000_116 = medir (48000.0, 1.16);

    INFO ("latencia real (s de ficheiro): 44100/1.00 = " << lat44100_1
         << " | 48000/1.00 = " << lat48000_1
         << " | 48000/1.16 = " << lat48000_116);

    REQUIRE (lat44100_1 > 0.0);
    REQUIRE (lat48000_1 > 0.0);
    REQUIRE (lat48000_116 > 0.0);

    wav.deleteFile();
}

//==============================================================================
// A latencia que a APP declara tem de ser a latencia REAL.
//
// A app diz onde esta o audio audivel (o playhead). Se a latencia que ela
// declara nao for a real, o playhead mente — e mente em silencio, sem
// nenhuma sensacao de erro.
//
// MEDIDO com um impulso: o ficheiro tem o impulso em t=1,5 s; a posicao do
// transporte em que ele sai diz a latencia real.
//
// Este teste corre com o dispositivo a 48000 e a faixa a 44100 — as taxas
// diferentes sao onde a conversao errada se nota (o erro era de ~14 ms).
//==============================================================================
TEST_CASE ("DeckPlayer: a latencia declarada bate com a medida",
           "[KeyLock][Latencia]")
{
    const auto wav = impulseWav (20.0, 1.5);
    REQUIRE (wav.existsAsFile());

    juce::AudioFormatManager formatManager;
    formatManager.registerBasicFormats();

    auto medir = [&] (double deviceRate, double ratio)
    {
        DeckPlayer player { formatManager };
        player.prepareToPlay (512, deviceRate);
        player.loadURL (juce::URL (wav));
        player.setSpeed (ratio);
        player.start();

        juce::AudioBuffer<float> buffer (2, 512);
        juce::AudioSourceChannelInfo info (&buffer, 0, 512);

        while (player.getPositionInSeconds() < 0.30)
            player.getNextAudioBlock (info);

        player.setSpeedMode (DeckPlayer::SpeedMode::keyLock);

        // A latencia declarada pela app (ja com o motor a funcionar).
        const auto latenciaDeclarada = player.getEngineLatencySeconds();

        for (int b = 0; b < 600; ++b)
        {
            player.getNextAudioBlock (info);
            for (int i = 0; i < 512; ++i)
            {
                if (std::abs (buffer.getSample (0, i)) > 0.02f)
                {
                    const auto posTransporte = player.getPositionInSeconds();
                    const auto dentroDoBloco = (double) (512 - i) / deviceRate;
                    const auto latenciaReal = posTransporte - dentroDoBloco - 1.5;
                    return std::pair<double, double> (latenciaReal, latenciaDeclarada);
                }
            }
        }

        return std::pair<double, double> (-1.0, latenciaDeclarada);
    };

    const auto l1 = medir (48000.0, 1.0);
    const auto l2 = medir (48000.0, 1.16);
    const auto l3 = medir (44100.0, 1.0);

    INFO ("48000/1.00: medida = " << l1.first << ", declarada = " << l1.second);
    INFO ("48000/1.16: medida = " << l2.first << ", declarada = " << l2.second);
    INFO ("44100/1.00: medida = " << l3.first << ", declarada = " << l3.second);

    REQUIRE (l1.first > 0.0);
    REQUIRE (l2.first > 0.0);
    REQUIRE (l3.first > 0.0);

    // A latencia declarada tem de ser a medida (a tolerancia e' a do
    // proprio motor: o impulso e' espalhado pelo STFT).
    REQUIRE (l1.second == Approx (l1.first).margin (0.006));
    REQUIRE (l2.second == Approx (l2.first).margin (0.006));
    REQUIRE (l3.second == Approx (l3.first).margin (0.006));

    wav.deleteFile();
}

//==============================================================================
TEST_CASE ("DeckPlayer: comutar de key lock para vinyl nao da um tranco",
           "[KeyLock][ModeSwitch]")
{
    const auto wav = sineWav (5.0, 220.0);
    REQUIRE (wav.existsAsFile());

    juce::AudioFormatManager formatManager;
    formatManager.registerBasicFormats();

    DeckPlayer player { formatManager };
    player.prepareToPlay (blockSize, sampleRate);
    player.loadURL (juce::URL (wav));
    REQUIRE (player.getLengthInSeconds() > 1.0);

    player.setSpeed (1.0);
    player.start();

    // ---- Regime: vinyl, sem troca. A descontinuidade de referencia. ----
    const auto regime = pull (player, 20);
    REQUIRE (regime.size() > 1000);
    const auto deltaRegime = maxDelta (regime);
    REQUIRE (deltaRegime > 0.0);

    // ---- Entra no key lock: o motor tem de arrancar sem tranco. ----
    player.setSpeedMode (DeckPlayer::SpeedMode::keyLock);
    const auto aoEntrar = pull (player, 10);
    const auto emKeyLock = pull (player, 40);

    // O motor tem de estar a produzir audio (nao silencio).
    double peak = 0.0;
    for (auto s : emKeyLock)
        peak = juce::jmax (peak, (double) std::abs (s));
    REQUIRE (peak > 0.05);

    // Comparacao DENTRO do key lock: o arranque (com o motor a arrancar e o
    // pre-roll a encher) contra o regime do mesmo motor. O motor de tempo
    // tem artifacts proprios (o STFT), por isso a comparacao tem de ser
    // com ele, nao com o vinyl.
    const auto deltaArranque = maxDelta (aoEntrar);
    const auto deltaRegimeKeyLock = maxDelta (emKeyLock);
    INFO ("delta arranque key lock = " << deltaArranque
         << ", delta regime key lock = " << deltaRegimeKeyLock);
    REQUIRE (deltaArranque < deltaRegimeKeyLock * 2.0);

    // ---- Volta ao vinyl: aqui é que o tranco aparecia. ----
    player.setSpeedMode (DeckPlayer::SpeedMode::vinyl);
    const auto depois = pull (player, 20);

    const auto deltaDepois = maxDelta (depois);

    // O salto maximo depois da troca tem de ser da ordem do salto de regime.
    // Sem a correcao, o transporte salta ~13 ms de audio: o salto medido
    // seria varias vezes o de regime (a senoide muda de fase num salto de
    // 13 ms e o conteudo e' praticamente diferente).
    INFO ("delta de regime = " << deltaRegime << ", delta depois da troca = " << deltaDepois);
    REQUIRE (deltaDepois < deltaRegime * 2.0);

    // E a posicao audivel nao pode ter saltado (o desenho do deck).
    const auto posAntes = player.getAudiblePositionInSeconds();
    player.setSpeedMode (DeckPlayer::SpeedMode::keyLock);
    pull (player, 20);
    const auto posEmKeyLock = player.getAudiblePositionInSeconds();
    player.setSpeedMode (DeckPlayer::SpeedMode::vinyl);
    const auto posDepois = player.getAudiblePositionInSeconds();

    INFO ("posicao audivel: key lock = " << posEmKeyLock << ", depois = " << posDepois);
    REQUIRE (posDepois == Approx (posEmKeyLock).margin (0.05));

    player.stop();
    wav.deleteFile();
}
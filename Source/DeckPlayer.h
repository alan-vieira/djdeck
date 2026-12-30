#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_core/juce_core.h>

#include <atomic>
#include <memory>

#include "TimeStretchAudioSource.h"

#include <functional>

//==============================================================================
// Processador de áudio de um único deck.
//
// Encapsula AudioFormatManager -> AudioFormatReaderSource -> AudioTransportSource
// e expõe controles de transporte, ganho, velocidade e posição.
//
// CADEIA DE ÁUDIO (docs/DOCUMENTACAO_LAYOUT_UI.md §5.1):
//
//   AudioFormatReaderSource
//     -> AudioTransportSource        (transporte + pitch)
//       -> ResamplingAudioSource     (resample ratio)
//         -> [ TRIM + fader ]        <- ganho linear
//           -> [ EQ 3 bandas ]       <- low/mid/high
//             -> [ Filtro ]          <- passa-baixa/alta
//               -> [ crossfader ]    <- ganho do crossfader
//                 -> saida para o MixerAudioSource
//
// REGRA: o DeckPlayer e a UNICA classe que toca no audio. Os componentes de UI
// so chamam setters — nunca escrevem em coeficientes de filtro em uso.
//
// O crossfader NAO pode ser implementado no MixerAudioSource: ele nao tem
// controle de ganho por fonte. Por isso ele vive aqui, antes da soma.
class DeckPlayer : public juce::AudioSource
{
public:
    DeckPlayer(juce::AudioFormatManager& formatManagerToUse);
    ~DeckPlayer() override;

    // juce::AudioSource
    void prepareToPlay(int samplesPerBlockExpected, double sampleRate) override;
    void getNextAudioBlock(const juce::AudioSourceChannelInfo& bufferToFill) override;
    void releaseResources() override;

    // Transporte
    void loadURL(juce::URL audioURL);
    void start();
    void stop();
    bool isPlaying() const;

    // Ganho (0.0 a 1.0) — fader de canal (LEVEL).
    void setGain(double gain);
    double getGain() const;

    // Ganho de canal com nome explícito (usado pelo fader MIXING como balanço).
    void setChannelGain(double gain);

    // Estado CUE/PFL do deck.
    void setCue(bool on);
    bool isCue() const { return cueActive; }

    // TRIM — ganho de entrada, ±12 dB, neutro = 0 dB.
    void setTrimDb(double db);
    double getTrimDb() const { return trimDb; }

    // EQ de 3 bandas — ±12 dB cada, 0 dB = flat.
    void setEqLowDb(double db);
    void setEqMidDb(double db);
    void setEqHighDb(double db);
    double getEqLowDb() const  { return eqLowDb; }
    double getEqMidDb() const  { return eqMidDb; }
    double getEqHighDb() const { return eqHighDb; }

    // Filtro — -1.0 = passa-alta (20 kHz), 0.0 = neutro, +1.0 = passa-baixa (20 Hz).
    void setFilterAmount(double amount);
    double getFilterAmount() const { return filterAmount; }

    // Mapeia o valor bipolar do filtro (-1..+1) para a frequencia de corte em
    // Hz, com varrimento EXPONENCIAL (logaritmico) sobre 20 Hz..20 kHz —
    // incrementos iguais do knob produzem incrementos auditivamente iguais.
    //
    //   amount >= 0  -> passa-baixa: 20 kHz (centro) desce ate 20 Hz (+1)
    //   amount <  0  -> passa-alta:  20 Hz (centro) sobe ate 20 kHz (-1)
    //
    // O mapeamento ANTERIOR era linear em Hz e o lado passa-alta estava
    // INVERTIDO (corte ~20 kHz colado ao centro e 20 Hz na deflexao maxima):
    // o som sumia ao virar uma fracao de grao para a esquerda e voltava na
    // deflexao maxima — audível como "trancos", nao como um varrimento.
    // Funcao pura, exposta para teste (tests/test_deckplayer_filter.cpp).
    static float filterCutoffHz (float amount) noexcept;

    // Ganho do crossfader (0.0 a 1.0), multiplicado no ganho do canal.
    void setCrossfadeGain(double gain);
    double getCrossfadeGain() const { return crossfadeGain; }

    // Velocidade de reprodução (pitch/resampling)
    //==============================================================================
    // A3: o modo de velocidade.
    //
    //   vinyl   — o `ResamplingAudioSource` muda a taxa e o PITCH sobe com ela
    //             (o comportamento histórico do DJ).
    //   keyLock — o `TimeStretchAudioSource` muda a taxa e o PITCH fica intacto.
    //
    // Os dois motores são fontes PARALELAS do mesmo transporte, e apenas UMA é
    // chamada por bloco — o sinal nunca passa por dois estágios de velocidade.
    // A razão lógica (getSpeed()) é a MESMA nos dois modos: é o valor que um
    // comando externo (o sync) escreve, e não depende de quem o executa.
    //==============================================================================
    enum class SpeedMode { vinyl, keyLock };

    void setSpeedMode(SpeedMode mode);
    SpeedMode getSpeedMode() const noexcept;

    // Razão de reprodução lógica — a fonte de verdade do produto.
    void setSpeed(double ratio);
    double getSpeed() const;

    // A taxa a desenhar: a que o motor esta' a CORRER (a rampada), nao a que
    // lhe foi pedida — o mesmo criterio da latencia (ver
    // `getEngineLatencySeconds`). Durante a rampa de pitch as duas diferem, e
    // desenhar pela alvo mostrava a onda no sitio errado por ~20 ms a cada
    // toque no pitch, com o playhead parado.
    //
    // Sem motor (resampling puro) a razao logica e' a propria taxa.
    double getPlaybackRateForDraw() const;

    // TRIM do slider de pitch (±16%), relativo à base definida por setSpeed().
    //
    // Porque relativo: um comando externo (o sync) pode definir uma razão fora
    // da faixa do slider, e o slider não pode truncar em silêncio — passaria a
    // mostrar um valor que não é o real. Com o trim, um toque no slider ajusta a
    // base em vez de a destruir.
    void setSpeedTrim(double percent);

    // O trim em vigor (o valor do slider de pitch).
    [[nodiscard]] double getSpeedTrim() const noexcept { return trimPercent; }

    //==========================================================================
    // Congela o tempo AUDÍVEL na base.
    //
    // Chamado quando um comando externo que mandava no tempo (o SYNC) se
    // desliga. Enquanto o sync manda, ele escreve a BASE e o trim multiplica-a;
    // ao desligar, se a base ficasse a do sync o tempo saltaria pelo factor do
    // trim. Aqui a base passa a ser o que se ouve agora, e o trim continua
    // onde o utilizador o deixou (deixa de ser cosmético, mas não salta).
    void freezeAudibleSpeedIntoBase();

    // BPM efectivo: o BPM da faixa × a razão do player. Fonte de verdade única
    // (o jog passa a ler daqui, em vez de calcular a partir do slider).
    double getEffectiveBpm() const;

    // Posicao
    void setPosition(double posInSeconds);
    void setPositionRelative(double pos); // 0.0 a 1.0
    double getPositionRelative() const;
    double getPositionInSeconds() const;
    double getLengthInSeconds() const;

    // Task 9b: posicao AUDIVEL (o que se ouve AGORA), em segundos de arquivo.
    //
    // getPositionInSeconds() devolve o READ HEAD do transporte, que adianta
    // em relacao ao audio audivel. Usar isso para desenhar o waveform faz a
    // onda "adiantar" em relacao ao som.
    //
    // Esta e a UNICA fonte de tempo para waveform, VU, jog e header: todos
    // derivam daqui, para que representem o MESMO instante.
    double getAudiblePositionInSeconds() const;

    // A mesma posicao audivel, em proporcao (0.0 a 1.0) do comprimento.
    // E o que a mini waveform usa.
    double getAudiblePositionRelative() const;

    // SEEK para uma posicao AUDIVEL (segundos de arquivo).
    //
    // Usar ESTA API — e nao setPosition() — para saltar para um ponto que o
    // usuario escolheu pela tela (hot cue, grade de batidas). setPosition()
    // posiciona o READ HEAD, e o read head adianta em relacao ao audio que
    // se ouve: saltar com setPosition() deixaria o deck tocando ~11-13 ms
    // ANTES do ponto pedido. Aqui a latencia e compensada.
    void setAudiblePosition (double secondsInFile);

    // Latencia TOTAL do deck em SEGUNDOS DE ARQUIVO: o lead do transporte
    // (read-ahead) mais a latencia do motor de tempo, quando houver.
    //
    // Sem o Key Lock o motor de tempo nao existe e a latencia dele e ZERO:
    // esta chamada passa a somar a latencia do motor quando o motor entrar.
    //
    // A latencia do motor e' a DE AGORA: ela depende da taxa que o motor
    // esta' a correr, e durante uma rampa de pitch essa taxa ainda nao e' a
    // taxa pedida. Por isso esta funcao usa a taxa ACTUAL do motor (ver
    // `TimeStretchAudioSource::getCurrentRate`), e nao a taxa alvo.
    //
    // Usar a taxa alvo fazia a posicao audivel recuar 14,4 ms no instante em
    // que o pitch mudava — enquanto o conteudo nao se mexia. O playhead
    // saltava, a grade parecia deslizar, e a fase do sync (medida nesta
    // posicao) ganhava um erro que o servo nao fecha. Ver
    // tests/test_deckplayer_pitch_grid.cpp.
    virtual double getEngineLatencySeconds() const;

    // A latencia TOTAL do deck na TAXA ALVO — a que o motor tera DEPOIS de
    // um seek, porque o seek reposiciona o motor na taxa alvo.
    //
    // E' a que o seek usa para posicionar o transporte: se usasse a latencia
    // de AGORA, o audio sairia do sitio quando o seek caesse dentro de uma
    // rampa de pitch — que e' exactamente o que acontece no sync, que muda a
    // razao e logo depois salta para alinhar a fase.
    virtual double getTargetEngineLatencySeconds() const;

    // A latencia do MOTOR DE TEMPO (sem o lead do transporte) para um modo
    // dado: ZERO em vinyl. E' a base da correcao da troca de motor — ver
    // `setSpeedMode`.
    double engineLatencySecondsForMode (SpeedMode mode) const;

    // A latencia do MOTOR DE TEMPO para uma TAXA dada, pela formula
    //
    //     latencia(R) = inputLatency + R * outputLatency
    //
    // (MEDIDO a 44100, split=true: inputLatency = 2646, outputLatency = 3969;
    //  R = 1,00 -> 6615 samples, R = 1,16 -> 7250.)
    double engineLatencySecondsAtRate (SpeedMode mode, double rate) const;

    // Lead do transporte (read-ahead) em SEGUNDOS DE ARQUIVO.
    //
    // O lead vem do LOOKAHEAD dos dois estagios de resampling da cadeia
    // (reader -> AudioTransportSource -> ResamplingAudioSource(pitch)):
    // cada `juce::ResamplingAudioSource` segura `+3` amostras a frente do
    // audio ja emitido (`sampsNeeded = roundToInt (numSamples * ratio) + 3`).
    // Logo:
    //
    //   lead = 3 / taxaDoDispositivo + 3 / taxaDoArquivo
    //
    // MEDIDO no harness deterministico (sem dispositivo de audio), em 5
    // combinacoes de velocidade x block size x taxa do arquivo:
    //
    //   1.00x | bloco  512 | arquivo 44100 -> 0,1361 ms  (6,000 samples)
    //   1.16x | bloco  512 | arquivo 44100 -> 0,1370 ms  (6,040 samples)
    //   0.86x | bloco  512 | arquivo 44100 -> 0,1061 ms  (4,680 samples)
    //   1.00x | bloco 1024 | arquivo 44100 -> 0,1361 ms  (6,000 samples)
    //   1.00x | bloco  512 | arquivo 48000 -> 0,1134 ms  (5,442 samples)
    //
    // O lead NAO depende do block size (o block size dimensiona a CAPACIDADE
    // do buffer, nao o LOOKAHEAD) e e praticamente independente da
    // velocidade. Ver tests/test_deck_sync.cpp para a tabela medida e o
    // gate que a verifica.
    //
    // NOTA: este e o lead do MOTOR (ate a saida do `getNextAudioBlock`). A
    // latencia do DISPOSITIVO de audio (o buffer da placa de som) e um termo
    // SEPARADO e NAO esta incluido.
    virtual double getTransportLeadSeconds() const;

    // Taxa de amostragem do ARQUIVO carregado (nao a do dispositivo).
    // A posicao do deck e medida em segundos de ARQUIVO, entao a conversao
    // da latencia do motor tem de usar a taxa do arquivo.
    double getSourceSampleRate() const;

    // Block size do dispositivo (amostras por bloco de audio), informado
    // em prepareToPlay(). O lead do transporte depende dele.
    int getBlockSize() const noexcept { return blockSize; }

    // Nivel por canal, em dB. Publicado pela thread de audio e lido pela thread
    // de GUI (thread-safe via juce::Atomic).
    float getLevelDb(int channel) const;

    // Referencia ao atomic que publica o nivel. O VUMeterComponent recebe
    // esta referencia e le o valor diretamente, sem copiar.
    //
    // O DeckPlayer e destruido DEPOIS dos componentes de UI, entao a
    // referencia permanece valida durante toda a vida da UI.
    juce::Atomic<float>& getLevelSource (int channel);

    // BPM da faixa. 0 quando desconhecido — a deteccao de BPM ainda nao
    // existe no djdeck (ver docs/ROADMAP.md).
    double getBpm() const { return bpm; }
    void setBpm(double value) { bpm = value; }

private:
    // Aplica o ganho total (trim x fader x crossfader) no transporte.
    void applyGain();

    // Troca os coeficientes do EQ/filtro de forma segura: os parametros
    // desejados sao publicados pela thread de GUI em atomicos, e os
    // coeficientes so sao trocados na fronteira de bloco, na thread de audio.
    // Trocar no meio do bloco produz um clique.
    void updateFilterCoefficientsIfNeeded();

    // A3: recalcula a razão actual (base × trim) e aplica-a ao motor que
    // está em uso. Chamada pela GUI (setSpeed/setSpeedTrim/setSpeedMode) —
    // nunca de dentro do callback de áudio.
    void applyCurrentSpeed();

    juce::AudioFormatManager& formatManager;
    std::unique_ptr<juce::AudioFormatReaderSource> readerSource;
    juce::AudioTransportSource transportSource;
    juce::ResamplingAudioSource resampleSource{ &transportSource, false, 2 };

    // A3: fonte alternativa de key lock (pitch intacto). Envolve o MESMO
    // transporte — nunca o `resampleSource`, para o sinal não passar por dois
    // estágios de velocidade.
    std::unique_ptr<TimeStretchAudioSource> timeStretchSource;

    std::atomic<SpeedMode> speedMode { SpeedMode::vinyl };

    // Razão base (1.0, ou a que um comando externo escreveu) e o trim do
    // slider por cima dela. A razão actual é base × (1 + trim/100).
    double baseSpeed = 1.0;
    double trimPercent = 0.0;
    double currentSpeed = 1.0;

    // ---- Estado de DSP (thread de GUI escreve, thread de audio le) ----
    double trimDb = 0.0;
    bool cueActive = false;
    double eqLowDb = 0.0;
    double eqMidDb = 0.0;
    double eqHighDb = 0.0;
    double filterAmount = 0.0;
    double channelGain = 0.5;
    double crossfadeGain = 1.0;

    // Valores pedidos pela GUI, consumidos pela thread de audio.
    // M13: ganho linear total publicado pela thread de GUI e aplicado pela
    // thread de audio. Escrever direto no transporte a partir da GUI era uma
    // corrida de dados (o JUCE le o float do ganho sem lock).
    juce::Atomic<float> pendingGain{ 1.0f };

    juce::Atomic<float> pendingEqLowDb{ 0.0f };
    juce::Atomic<float> pendingEqMidDb{ 0.0f };
    juce::Atomic<float> pendingEqHighDb{ 0.0f };
    juce::Atomic<float> pendingFilterAmount{ 0.0f };

    // Ultimos coeficientes efetivamente aplicados (thread de audio).
    float appliedEqLowDb = 0.0f;
    float appliedEqMidDb = 0.0f;
    float appliedEqHighDb = 0.0f;
    float appliedFilterAmount = 0.0f;
    bool filterCoefficientsValid = false;

    // Valores suavizados de EQ/filtro (thread de audio apenas — a GUI nunca
    // escreve aqui). A GUI publica alvos nos atomicos acima; a thread de
    // audio aproxima estes valores do alvo um passo por bloco (rampa
    // one-pole, tau ~20 ms). Sem a rampa, os coeficientes pulavam para o
    // ultimo valor da GUI em cada fronteira de bloco (~11,6 ms a 44,1 kHz/
    // bloco de 512) e o movimento rapido da manivela produzia degraus
    // audiveis — os "trancos" relatados no filtro e no LOW.
    float smoothedEqLowDb  = 0.0f;
    float smoothedEqMidDb  = 0.0f;
    float smoothedEqHighDb = 0.0f;
    float smoothedFilter   = 0.0f;

    // Coeficiente da rampa one-pole: 1 - exp(-blockTime / tau).
    // Recalculado em prepareToPlay (depende do block size e da taxa).
    float paramRampAlpha = 0.5f;

    double currentSampleRate = 44100.0;
    double bpm = 0.0;

    // Block size do dispositivo (amostras por bloco de audio), informado
    // em prepareToPlay(). NAO entra no lead do transporte (medido: o lead e
    // independente do block size), mas e a configuracao real da cadeia e
    // pode ser consultada.
    int blockSize = 512;

    // Taxa de amostragem do ARQUIVO carregado. Distinta da taxa do
    // dispositivo: a posicao do deck e medida em segundos de ARQUIVO.
    double sourceSampleRate = 0.0;

    // A2: juce::IIRFilter guarda estado (v1/v2) DENTRO do objeto. Compartilhar
    // uma instancia entre os canais faz o canal 1 herdar o historico do canal 0
    // e corromper o sinal. Cada canal precisa das suas proprias instancias.
    struct ChannelEq
    {
        // EQ de 3 bandas: low shelf 250 Hz, peak 1 kHz, high shelf 4 kHz.
        juce::IIRFilter low;
        juce::IIRFilter mid;
        juce::IIRFilter high;

        // Filtro passa-baixa/alta (bypass no centro).
        juce::IIRFilter lowPass;
        juce::IIRFilter highPass;

        void reset()
        {
            low.reset();
            mid.reset();
            high.reset();
            lowPass.reset();
            highPass.reset();
        }
    };

    static constexpr int maxEqChannels = 2;
    ChannelEq eqFilters[maxEqChannels];

    // Nivel de PICO por canal, publicado ja em dB. D1: `getMagnitude()` mede
    // o maximo absoluto do trecho, nao RMS — o LED de clip depende disso.
    juce::Atomic<float> levelDb[2];

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(DeckPlayer)
};

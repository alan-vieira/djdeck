#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_core/juce_core.h>
#include <juce_dsp/juce_dsp.h>

#include <array>

//==============================================================================
// Frontend Log-Mel igual ao Beat This! (Task 4).
//
// Pipeline para entrada mono float32 (versao STREAMING, Task 7):
//   - Se a taxa de entrada for diferente de 22 050 Hz, reamostra com
//     juce::Interpolators::Lagrange, mantendo o estado do interpolador entre
//     blocos (sem reset entre blocos, apenas entre faixas via reset()).
//   - reflect-pad de 512 amostras em cada lado, igual ao PyTorch
//     (sem repetir o valor de borda).
//   - STFT: janela de Hann periodica (w[n] = 0.5 - 0.5*cos(2*pi*n/1024)),
//     FFT de 1024 pontos (juce::dsp::FFT ordem 10), salto de 441 amostras,
//     magnitude unilateral, normalizacao por sqrt(1024) (torchaudio
//     normalized="frame_length").
//   - Banco de filtros mel Slaney: 128 bandas, 30 Hz..11000 Hz,
//     sem normalizacao de area (norm=None).
//   - Saida: log1p(1000 * energia mel).
//
// O extrator e STREAMING: pushSamples() processa os samples recebidos
// incrementalmente e emite frames Log-Mel assim que as amostras necessarias
// estao disponiveis. Mantem apenas buffers tecnicos (overlap do resamplador,
// janela parcial do STFT e lookahead de 512 amostras para o reflect-pad
// final), nunca o PCM integral da faixa.
//
// Sem JuceHeader.h: inclui-se apenas os modulos utilizados.
class BeatThisFeatureExtractor
{
public:
    static constexpr int fftSize = 1024;
    static constexpr int hopSize = 441;
    static constexpr int melBands = 128;
    static constexpr double sampleRate = 22050.0;
    static constexpr int framesPerSecond = 50;

    BeatThisFeatureExtractor();
    ~BeatThisFeatureExtractor();

    bool initialise (double inputSampleRate);
    void reset();
    bool pushSamples (const float* mono, int numSamples);
    bool finish();

    using Frame = std::array<float, melBands>;
    const juce::Array<Frame>& getFrames() const noexcept { return frames; }

    // Numero de samples atualmente retidos no buffer de saida do resamplador.
    // Usado por testes para verificar que a memoria nao cresce com a faixa.
    int residentResampledSamples() const noexcept { return resampled.getNumSamples(); }

private:
    double inputSampleRate = 0.0;
    bool initialised = false;
    bool finished_ = false;

    // Resamplador Lagrange com estado entre blocos (reiniciado apenas via
    // reset() entre faixas).
    juce::Interpolators::Lagrange resampler;

    // Buffers de streaming (limitados; nunca retem o PCM integral).
    // inputBuffer: amostras brutas ainda nao consumidas pelo resamplador.
    juce::AudioBuffer<float> inputBuffer;
    int inputConsumedOffset = 0;   // offset de amostras ja consumidas em inputBuffer
    int totalInputsFed = 0;        // total de amostras brutas entregues ao resamplador

    // resampled: amostras ja reamostradas ainda nao consumidas pelo STFT.
    // buffer[0] contem a amostra absoluta resampledBase; apenas samples >=
    // firstStillNeeded(nextFrame) (a fronteira de descarte) sao mantidos, o
    // restante e descartado por compactacao. base e fronteira sao variaveis
    // distintas para manter o mapeamento absoluto->buffer correto.
    juce::AudioBuffer<float> resampled;
    int resampledBase = 0;         // indice absoluto de resampled[0]
    int totalResampled = 0;        // total de amostras reamostradas produzidas
    int nextFrame = 0;             // proximo frame STFT a produzir

    juce::dsp::FFT fft;
    juce::Array<float> window;   // hann periodica, fftSize
    juce::Array<float> melMatrix;// melBands x (fftSize/2 + 1), linha-major por banda
    juce::Array<Frame> frames;

    // Reamostra entradas pendentes, produzindo ate nOutDesired saidas.
    // Devolve o numero de saidas produzidas.
    int resamplePending (int nOutDesired);

    // Emite quantos frames STFT forem possíveis sem recorrer ao reflect-pad
    // final (apenas dados reais + reflect-pad inicial).
    void produceAvailableFrames();

    // Produz o frame `frameIndex` a partir dos dados em `resampled` (sem
    // reflect-pad final; o frame deve estar totalmente disponível).
    void produceFrame (int frameIndex);

    // Preenche `padded` (fftSize amostras) para o frame `frameIndex`.
    // Quando allowRightReflect e false, apenas dados reais e reflect-pad
    // inicial sao usados (o frame deve estar totalmente disponível).
    // Quando allowRightReflect e true (usado apenas em finish()), o
    // reflect-pad final e aplicado sobre as ultimas amostras.
    void gatherPadded (int frameIndex, float* padded, bool allowRightReflect) const;

    void processFrame (const float* padded);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BeatThisFeatureExtractor)
};

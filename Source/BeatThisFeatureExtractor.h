#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_core/juce_core.h>
#include <juce_dsp/juce_dsp.h>

#include <array>

//==============================================================================
// Frontend Log-Mel igual ao Beat This! (Task 4).
//
// Pipeline para entrada mono float32:
//   - Se a taxa de entrada for diferente de 22 050 Hz, reamostra com
//     juce::Interpolators::Lagrange (portavel, nao anti-alias, com estado
//     reiniciado via reset() entre faixas).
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

private:
    double inputSampleRate = 0.0;
    bool initialised = false;

    juce::AudioBuffer<float> inputBuffer;  // amostras cruas na taxa de entrada
    juce::AudioBuffer<float> resampled;    // amostras ja a 22 050 Hz
    juce::Interpolators::Lagrange resampler;

    juce::dsp::FFT fft;
    juce::Array<float> window;   // hann periodica, fftSize
    juce::Array<float> melMatrix;// melBands x (fftSize/2 + 1), linha-major por banda
    juce::Array<Frame> frames;

    void processBlock (const float* samples, int numSamples);
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BeatThisFeatureExtractor)
};

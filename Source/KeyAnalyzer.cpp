#include "KeyAnalyzer.h"
#include "KeyModelSession.h"

#include <juce_core/juce_core.h>
#include <juce_dsp/juce_dsp.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <memory>
#include <vector>

//==============================================================================
namespace
{
constexpr double pi = 3.14159265358979323846;

// Hann janela periodica (mesma definicao do torchaudio/Hann do Beat This!):
// w[n] = 0.5 - 0.5 * cos (2 * pi * n / N)
void fillHann (juce::Array<float>& window, int n)
{
    window.ensureStorageAllocated (n);
    window.resize (n);
    float* w = window.getRawDataPointer();
    if (n == 1)
    {
        w[0] = 1.0f;
        return;
    }
    const double invN = 1.0 / static_cast<double> (n);
    for (int i = 0; i < n; ++i)
        w[i] = (float) (0.5 - 0.5 * std::cos (2.0 * pi * static_cast<double> (i) * invN));
}

// Interpolacao linear da magnitude do espectro FFT na frequencia fk.
// fftMagnitude contem magnitude dos bins 0..fftSize/2.
// Devolve a magnitude interpolada em fk.
float interpolateMagnitude (const float* fftMagnitude, int fftSize,
                            double sampleRate, double fk)
{
    const double binWidth = sampleRate / static_cast<double> (fftSize);
    const double binF = fk / binWidth; // posicao fraccional do bin
    const int lo = (int) std::floor (binF);
    const int hi = lo + 1;
    const int lastBin = fftSize / 2;
    if (lo < 0) return fftMagnitude[0];
    if (hi > lastBin) return fftMagnitude[lastBin];
    const float mLo = fftMagnitude[(size_t) lo];
    const float mHi = fftMagnitude[(size_t) hi];
    const double frac = binF - static_cast<double> (lo);
    return (float) (mLo + (mHi - mLo) * frac);
}
} // namespace

//==============================================================================
juce::String KeyAnalyzer::classIndexToClassical (int index)
{
    static const char* const table[24] = {
        "G# minor", "D# minor", "A# minor", "F minor", "C minor", "G minor",
        "D minor", "A minor", "E minor", "B minor", "F# minor", "C# minor",
        "B major", "F# major", "C# major", "G# major", "D# major", "A# major",
        "F major", "C major", "G major", "D major", "A major", "E major"
    };
    if (index < 0 || index >= 24)
        return {};
    return juce::String (table[index]);
}

juce::String KeyAnalyzer::classIndexToCamelot (int index)
{
    static const char* const table[24] = {
        "1A", "2A", "3A", "4A", "5A", "6A", "7A", "8A", "9A", "10A", "11A", "12A",
        "1B", "2B", "3B", "4B", "5B", "6B", "7B", "8B", "9B", "10B", "11B", "12B"
    };
    if (index < 0 || index >= 24)
        return {};
    return juce::String (table[index]);
}

//==============================================================================
bool KeyAnalyzer::initialise (double inputSampleRateArg)
{
    inputSampleRate = inputSampleRateArg;
    initialised = inputSampleRate > 0.0;
    reset();
    return initialised;
}

void KeyAnalyzer::reset()
{
    monoBuffer.clear();
    monoBufferSamples = 0;
    windows.clear();
}

KeyAnalysisResult KeyAnalyzer::analyse (const juce::AudioBuffer<float>& mono44100)
{
    KeyAnalyzer tmp;
    tmp.initialise ((double) sampleRate);

    const int numSamples = mono44100.getNumSamples();
    if (numSamples <= 0)
        return tmp.finish();

    const float* const data = mono44100.getReadPointer (0);
    const int windowSize = sampleRate * maxWindowSeconds;   // 60 s
    const int hopStep = static_cast<int> (windowSize * (1.0 - overlap)); // 30 s

    int start = 0;
    while (start < numSamples)
    {
        const int end = std::min (start + windowSize, numSamples);
        const int valid = end - start;

        juce::AudioBuffer<float> window (1, valid);
        window.copyFrom (0, 0, data + start, valid);
        tmp.processWindow (window);

        start += hopStep;
        if (hopStep <= 0)
            break;
    }

    return tmp.finish();
}

//==============================================================================
void KeyAnalyzer::pushSamples (const float* mono, int numSamples)
{
    if (! initialised || numSamples <= 0 || mono == nullptr)
        return;

    const double inRate = inputSampleRate;
    const double outRate = (double) sampleRate;
    const bool needsResample = inRate > 0.0
        && std::fabs (inRate - outRate) > 1.0;

    if (needsResample)
    {
        // Reamostragem simples por interpolacao linear (Lagrange ordem 1).
        // Suficiente para o contrato offline; o caminho principal da pipeline
        // ja entrega mono a 44.1 kHz.
        //
        // ratio = saida/entrada. O numero de samples de saida e
        // numSamples * ratio (NÃO numSamples / ratio: isso invertia a
        // taxa e lia fora do buffer de entrada). A posicao na entrada do
        // sample de saida i e i / ratio.
        const double ratio = outRate / inRate;
        const int outCount = (int) std::floor (static_cast<double> (numSamples) * ratio);
        juce::AudioBuffer<float> work (1, outCount);

        const float* src = mono;
        float* dst = work.getWritePointer (0);
        for (int i = 0; i < outCount; ++i)
        {
            const double pos = static_cast<double> (i) / ratio;
            const int i0 = std::min ((int) std::floor (pos), numSamples - 1);
            const double frac = pos - static_cast<double> (i0);
            const float s0 = src[i0];
            const float s1 = (i0 + 1 < numSamples) ? src[i0 + 1] : s0;
            dst[i] = s0 + (s1 - s0) * (float) frac;
        }
        monoBuffer.insert (monoBuffer.end(), work.getReadPointer (0),
                           work.getReadPointer (0) + outCount);
        monoBufferSamples += outCount;
    }
    else
    {
        monoBuffer.insert (monoBuffer.end(), mono, mono + numSamples);
        monoBufferSamples += numSamples;
    }

    // Processa janelas cheias enquanto houver samples suficientes.
    const int windowSize = sampleRate * maxWindowSeconds;
    const int hopStep = static_cast<int> (windowSize * (1.0 - overlap));

    while (monoBufferSamples >= windowSize)
    {
        juce::AudioBuffer<float> window (1, windowSize);
        window.copyFrom (0, 0, monoBuffer.data(), windowSize);
        processWindow (window);

        // Desloca o buffer pelo passo de salto (mantem a sobreposicao de 50%).
        const int remain = std::max (0, monoBufferSamples - hopStep);
        if (remain > 0)
            std::memmove (monoBuffer.data(), monoBuffer.data() + hopStep,
                          (size_t) remain * sizeof (float));
        monoBufferSamples = remain;
        monoBuffer.resize ((size_t) monoBufferSamples);
        if (hopStep <= 0)
            break;
    }
}

KeyAnalysisResult KeyAnalyzer::finish()
{
    // Processa a cauda restante (janela final curta), se houver.
    if (monoBufferSamples > 0)
    {
        juce::AudioBuffer<float> window (1, monoBufferSamples);
        window.copyFrom (0, 0, monoBuffer.data(), monoBufferSamples);
        processWindow (window);
        monoBufferSamples = 0;
        monoBuffer.clear();
    }

    return aggregate();
}

//==============================================================================
void KeyAnalyzer::processWindow (const juce::AudioBuffer<float>& window)
{
    const int numSamples = window.getNumSamples();
    if (numSamples <= 0)
        return;

    const float* const audio = window.getReadPointer (0);

    // CQT log-magnitude [nBins, nFrames].
    juce::AudioBuffer<float> cqt = computeCqt (audio, numSamples);

    // Inferencia KeyNet -> 24 probabilidades.
    juce::Array<float> probabilities;
    if (! KeyModelSession::get().detect (cqt, probabilities))
    {
        // Modelo nao pronto: ignora esta janela (nao falha a faixa toda).
        return;
    }
    if (probabilities.size() != 24)
        return;

    WindowResult wr;
    wr.probabilities = probabilities;
    wr.validSamples = numSamples;
    windows.add (wr);
}

//==============================================================================
KeyAnalysisResult KeyAnalyzer::aggregate() const
{
    KeyAnalysisResult result;

    if (windows.isEmpty())
        return result; // tudo vazio / indeterminado

    // Media ponderada pelo numero de samples validos de cada janela.
    std::vector<double> acc (24, 0.0);
    int totalWeight = 0;
    for (const auto& w : windows)
    {
        for (int i = 0; i < 24; ++i)
            acc[i] += static_cast<double> (w.probabilities.getUnchecked (i))
                * static_cast<double> (w.validSamples);
        totalWeight += w.validSamples;
    }

    if (totalWeight <= 0)
        return result;

    std::vector<float> probs (24);
    for (int i = 0; i < 24; ++i)
        probs[i] = (float) (acc[i] / static_cast<double> (totalWeight));

    // Argmax.
    int bestIndex = 0;
    float bestProb = probs[0];
    for (int i = 1; i < 24; ++i)
    {
        if (probs[i] > bestProb)
        {
            bestProb = probs[i];
            bestIndex = i;
        }
    }

    // Margem = top1 - top2.
    float top2 = 0.0f;
    for (int i = 0; i < 24; ++i)
        if (i != bestIndex && probs[i] > top2)
            top2 = probs[i];
    const float margin = bestProb - top2;

    result.classical = classIndexToClassical (bestIndex);
    result.camelot = classIndexToCamelot (bestIndex);
    result.confidence = bestProb;
    result.margin = margin;
    result.ambiguous = margin < ambiguousMargin;

    return result;
}

//==============================================================================
void KeyAnalyzer::addWindowForTest (const juce::Array<float>& probabilities,
                                    int validSamples)
{
    WindowResult wr;
    wr.probabilities = probabilities;
    wr.validSamples = validSamples;
    windows.add (wr);
}

//==============================================================================
KeyAnalysisResult KeyAnalyzer::aggregateForTest()
{
    return aggregate();
}

//==============================================================================
juce::AudioBuffer<float> KeyAnalyzer::computeCqt (const float* audio,
                                                  int numSamples) const
{
    // Q do CQT (constante para todos os bins).
    const double q = static_cast<double> (binsPerOctave)
        / (std::pow (2.0, 1.0 / static_cast<double> (binsPerOctave)) - 1.0);

    // Frequencias centrais dos bins.
    std::vector<double> freqs (nBins);
    for (int k = 0; k < nBins; ++k)
        freqs[k] = fmin * std::pow (2.0, static_cast<double> (k)
            / static_cast<double> (binsPerOctave));

    // Tamanho da janela de analise (maximo, para o bin mais grave), em amostras.
    // Cap para manter a inferencia offline viavel; a interpolacao na FFT
    // compensa a resolucao de frequencia.
    constexpr int maxFftOrder = 17;       // 2^17 = 131072 pontos (~3,0 s a 44.1 kHz)
    constexpr int maxFftSize = 1 << maxFftOrder;
    const int fftSize = maxFftSize;
    const double binWidth = (double) sampleRate / (double) fftSize;

    // Numero de frames: desliza com hopLength sobre a janela de analise.
    int nFrames = 1;
    if (numSamples >= fftSize)
        nFrames = (numSamples - fftSize) / hopLength + 1;

    juce::AudioBuffer<float> result (nBins, nFrames);
    result.clear();

    // Plano de Hann e buffer da FFT (2 * fftSize; primeira metade = amostras,
    // segunda = imaginarias nulas). performFrequencyOnlyForwardTransform devolve
    // diretamente as magnitudes nos primeiros fftSize/2 + 1 slots.
    juce::Array<float> hann;
    fillHann (hann, fftSize);
    const float* const hannData = hann.getRawDataPointer();

    std::vector<float> fftData ((size_t) 2 * (size_t) fftSize, 0.0f);
    juce::dsp::FFT fft (maxFftOrder);

    for (int f = 0; f < nFrames; ++f)
    {
        const int start = f * hopLength;
        const int segLen = std::min (fftSize, numSamples - start);

        // Preenche a primeira metade com a janela hann-aplicada, segunda metade com zeros.
        float* fd = fftData.data();
        for (int i = 0; i < segLen; ++i)
            fd[i] = audio[start + i] * hannData[i];
        for (int i = segLen; i < fftSize; ++i)
            fd[i] = 0.0f;
        // imaginarias (segundo bloco de fftSize) ja estao zeradas do construtor

        // Transformada: magnitude direta nos primeiros fftSize/2 + 1 slots.
        fft.performFrequencyOnlyForwardTransform (fd, true);

        // Para cada bin de CQT, interpola a magnitude na frequencia central.
        // Frequencia do bin k da FFT = k * sampleRate / fftSize.
        for (int b = 0; b < nBins; ++b)
        {
            const float mag = interpolateMagnitude (fd, fftSize,
                                                    (double) sampleRate, freqs[b]);
            result.getWritePointer (b)[f] = (float) std::log1p ((double) mag);
        }
    }

    return result;
}

int KeyAnalyzer::nextPowerOfTwo (int value) const noexcept
{
    int p = 1;
    while (p < value)
        p <<= 1;
    return p;
}

#include "KeyAnalyzer.h"
#include "KeyModelSession.h"
#include "MusicalKey.h"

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
// Task 11: as duas tabelas locais foram REMOVIDAS. A ordem das 24 classes e
// contrato do treino e agora vive so em MusicalKey.cpp — a mesma tabela que
// o badge usa. Duplicar essa tabela foi a causa da divergencia de rodas.
juce::String KeyAnalyzer::classIndexToClassical (int index)
{
    return musicalKeyClassicalAt (index);
}

juce::String KeyAnalyzer::classIndexToCamelot (int index)
{
    return musicalKeyCamelotAt (index);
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

    // O estado do reamostrador tambem e' limpo: um reset entre faixas nao pode
    // deixar amostras da faixa anterior na contagem.
    resampler.reset();
    resampleInput.clear();
    resampleInputOffset = 0;
    totalInputsFed = 0;
    totalResampled = 0;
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
    // O salto e' windowSize*(1-overlap) com overlap = 0,5: e' sempre > 0
    // (windowSize > 0). A guarda `if (hopStep <= 0) break;` era codigo morto
    // (C4127) — o salto nunca e' zero.
    const int hopStep = static_cast<int> (windowSize * (1.0 - overlap)); // 30 s
    jassert (hopStep > 0);

    int start = 0;
    while (start < numSamples)
    {
        const int end = std::min (start + windowSize, numSamples);
        const int valid = end - start;

        juce::AudioBuffer<float> window (1, valid);
        window.copyFrom (0, 0, data + start, valid);
        tmp.processWindow (window);

        start += hopStep;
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

    if (! needsResample)
    {
        // A taxa ja e' a do modelo: passa direto. O interpolador de Lagrange
        // NAO e' transparente com speedRatio=1.0, e nao ha nada para
        // reamostrar.
        monoBuffer.insert (monoBuffer.end(), mono, mono + numSamples);
        monoBufferSamples += numSamples;
        totalInputsFed += numSamples;
        totalResampled += numSamples;
    }
    else
    {
        // Reamostragem CONTINUA: o estado do interpolador e a contagem total
        // atravessam os blocos, e o resultado e' identico ao de processar o
        // ficheiro inteiro de uma vez.
        //
        // O defeito anterior (reamostrar cada bloco a partir do zero) punha
        // uma descontinuidade em cada fronteira do bloco.
        resampleInput.insert (resampleInput.end(), mono, mono + numSamples);
        totalInputsFed += numSamples;

        // A meta: totalResampled == floor(totalInputsFed * sampleRate / inputSampleRate),
        // exatamente como no processamento em lote.
        const auto target = (int64_t) std::floor ((double) totalInputsFed * outRate / inRate);
        const auto wanted = (int) (target - totalResampled);
        if (wanted > 0)
            resamplePending (wanted);
    }

    // Processa janelas cheias enquanto houver samples suficientes.
    const int windowSize = sampleRate * maxWindowSeconds;
    // Ver a nota na outra funcao: o salto e' sempre > 0, por isso a guarda
    // `if (hopStep <= 0) break;` era codigo morto (C4127).
    const int hopStep = static_cast<int> (windowSize * (1.0 - overlap));
    jassert (hopStep > 0);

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
//==============================================================================
int KeyAnalyzer::resamplePending (int nOutDesired)
{
    const double speedRatio = inputSampleRate / (double) sampleRate;
    int produced = 0;

    while (produced < nOutDesired)
    {
        const float* const inPtr = resampleInput.data() + resampleInputOffset;
        const int inAvailable = (int) (resampleInput.size() - resampleInputOffset);
        if (inAvailable <= 0)
            break;

        // Quantas saidas se podem produzir com as entradas disponiveis sem
        // ler alem do buffer: o interpolador precisa de speedRatio entradas
        // por saida, e a margem fraccionaria e' tratada pelo estado interno.
        const int maxByInput = (int) std::floor (inAvailable / speedRatio);
        if (maxByInput <= 0)
            break;

        const int nOut = juce::jmin (nOutDesired - produced, maxByInput);
        juce::AudioBuffer<float> outBlock (1, nOut);

        const int nConsumed = resampler.process (speedRatio, inPtr,
                                                 outBlock.getWritePointer (0), nOut);
        if (nConsumed <= 0)
            break;   // o interpolador estagnou: nao ha loop infinito

        monoBuffer.insert (monoBuffer.end(), outBlock.getReadPointer (0),
                           outBlock.getReadPointer (0) + nOut);
        monoBufferSamples += nOut;

        produced += nOut;
        totalResampled += nOut;
        resampleInputOffset += nConsumed;
    }

    // Compacta o buffer de entrada quando o offset de consumo cresce.
    //
    // O `resize` (e nao `setSize`) e' o ponto: preserves o que ficou por
    // consumir. Com `AudioBuffer::setSize` e keepExistingContent=false, a
    // compactacao realocava sem copiar e destruia o resto — o reamostrador
    // passava a ler lixo a partir dai.
    if (resampleInputOffset > 8192)
    {
        const size_t remaining = resampleInput.size() - resampleInputOffset;
        if (remaining > 0)
            std::memmove (resampleInput.data(), resampleInput.data() + resampleInputOffset,
                          remaining * sizeof (float));
        resampleInput.resize (remaining);
        resampleInputOffset = 0;
    }

    return produced;
}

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
    // NOTA: a constante Q do CQT (Q = binsPerOctave / (2^(1/binsPerOctave) - 1))
    // nao e' usada — o CQT e' construido com interpolacao linear na frequencia
    // (ver abaixo). A formula fica aqui como documentacao do modelo.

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

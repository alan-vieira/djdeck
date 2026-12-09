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
// Limiar relativo ao pico de cada wavelet para decidir que banda de rFFT a
// projeccao precisa. 1e-5: o erro relativo que se deixa fora fica abaixo de
// 1e-4, ordens de grandeza abaixo do que o modelo distingue, e corta a
// projeccao para ~3,5% da base completa.
constexpr double cqtBandThreshold = 1.0e-5;
} // namespace

//==============================================================================
bool buildCqtBasis (const CqtParams& params, CqtBasis& basis)
{
    const int nBins = params.nBins;

    if (nBins <= 0 || params.binsPerOctave <= 0 || params.hopLength <= 0
        || ! (params.sampleRate > 0.0) || ! (params.fmin > 0.0))
        return false;

    basis = {};

    basis.freqs.assign ((size_t) nBins, 0.0);
    basis.lengths.assign ((size_t) nBins, 0.0);

    for (int k = 0; k < nBins; ++k)
        basis.freqs[(size_t) k] = params.fmin
            * std::pow (2.0, (double) k / (double) params.binsPerOctave);

    // A grade e' geometrica, por isso o bpo local e' constante e a banda
    // relativa tambem (o `_relative_bandwidth` do librosa devolve o mesmo
    // alpha em todos os bins).
    const double expo = 2.0 / (double) params.binsPerOctave;
    const double alpha = (std::pow (2.0, expo) - 1.0) / (std::pow (2.0, expo) + 1.0);

    if (! (alpha > 0.0))
        return false;

    const double Q = params.filterScale / alpha;
    for (int k = 0; k < nBins; ++k)
        basis.lengths[(size_t) k] = Q * params.sampleRate / basis.freqs[(size_t) k];

    // N: a potencia de 2 seguinte ao comprimento maior; o `vqt` forca no
    // minimo 2^(1+ceil(log2(hop))) para o salto caber na FFT.
    int maxLen = 1;
    for (int k = 0; k < nBins; ++k)
        maxLen = std::max (maxLen, (int) std::ceil (basis.lengths[(size_t) k]));

    int nFft = 1;
    while (nFft < maxLen)
        nFft <<= 1;

    const int hopOrder = (int) std::ceil (std::log2 ((double) params.hopLength));
    const int nFftForHop = 1 << (hopOrder + 1);
    if (nFftForHop > nFft)
        nFft = nFftForHop;

    basis.nBins = nBins;
    basis.nFft  = nFft;

    juce::dsp::FFT fft ((int) std::log2 ((double) nFft));
    const int nRfft = nFft / 2 + 1;

    basis.bandStart.assign ((size_t) nBins, 0);
    basis.bandCount.assign ((size_t) nBins, 0);
    basis.bandOffset.assign ((size_t) nBins, 0);

    std::vector<std::complex<float>> wavelet ((size_t) nFft);
    std::vector<std::complex<float>> spectrum ((size_t) nFft);

    for (int k = 0; k < nBins; ++k)
    {
        const double len  = basis.lengths[(size_t) k];
        const double freq = basis.freqs[(size_t) k];

        // `np.arange(-len//2, len//2)`: em Python o `-len//2` e' o floor da
        // DIVISAO de -len (nao -floor(len/2)), por isso a contagem e'
        // floor(len/2) - floor(-len/2) — que para um comprimento nao inteiro
        // fica 2*floor(len/2) + 1, e para um inteiro 2*floor(len/2).
        const int nLo   = (int) std::floor (-len * 0.5);
        const int nHi   = (int) std::floor (len * 0.5);
        const int count = nHi - nLo;

        wavelet.assign ((size_t) nFft, { 0.0f, 0.0f });

        if (count > 0 && count <= nFft)
        {
            const double invLen = 1.0 / (double) count;
            double norm = 0.0;

            for (int j = 0; j < count; ++j)
            {
                // Hann PERIODICO (scipy.signal.get_window com fftbins=True)
                const double win = 0.5 - 0.5 * std::cos (2.0 * pi * (double) j * invLen);
                // phasor: exp(1j * 2*pi*f * (j - hi) / sr)
                const double n  = (double) (j - nHi);
                const double ph = 2.0 * pi * freq * n / params.sampleRate;

                wavelet[(size_t) j] = std::complex<float> ((float) (std::cos (ph) * win),
                                                            (float) (std::sin (ph) * win));
                norm += (double) std::abs (wavelet[(size_t) j]);
            }

            // Norma L1 (o `normalize` do librosa)
            if (norm > 0.0)
                for (int j = 0; j < count; ++j)
                    wavelet[(size_t) j] /= (float) norm;
        }

        // centre-padding: `pad_center` centra o wavelet no bloco de N.
        //
        // O `memmove` COPIA — nao move: a copia original em [0, count) tem de
        // ser apagada, senao a base fica com o wavelet duas vezes (em [0,count)
        // e em [left, left+count)) e o filtro nao e' o do upstream.
        const int left = (nFft - count) / 2;
        if (left > 0 && count > 0)
        {
            std::memmove (wavelet.data() + left,
                          wavelet.data(),
                          (size_t) count * sizeof (std::complex<float>));
            std::memset (wavelet.data(), 0,
                         (size_t) left * sizeof (std::complex<float>));
        }

        // re-normalizar para a janela da FFT (o upstream faz DEPOIS do pad)
        const double scale = len / (double) nFft;
        for (auto& v : wavelet)
            v *= (float) scale;

        fft.perform (wavelet.data(), spectrum.data(), false);

        double peak = 0.0;
        for (int m = 0; m < nRfft; ++m)
            peak = std::max (peak, (double) std::abs (spectrum[(size_t) m]));

        int lo = nRfft - 1, hi = 0;
        if (peak > 0.0)
        {
            const double limit = peak * cqtBandThreshold;
            for (int m = 0; m < nRfft; ++m)
            {
                if ((double) std::abs (spectrum[(size_t) m]) > limit)
                {
                    lo = std::min (lo, m);
                    hi = std::max (hi, m);
                }
            }
        }

        if (hi < lo) { lo = 0; hi = 0; }

        basis.bandStart[(size_t) k]   = lo;
        basis.bandCount[(size_t) k]   = hi - lo + 1;
        basis.bandOffset[(size_t) k]  = (int) basis.bands.size();

        basis.bands.insert (basis.bands.end(),
                            spectrum.begin() + lo,
                            spectrum.begin() + hi + 1);
    }

    return true;
}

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

    // A base de wavelets do CQT: grande e fixa, por isso constroi-se uma vez
    // por analise (e' limpa entre faixas pelo reset()).
    CqtParams params;
    params.sampleRate = (double) sampleRate;
    cqtBasisValid = buildCqtBasis (params, cqtBasis);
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

//==============================================================================
juce::AudioBuffer<float> KeyAnalyzer::cqtForTest (const float* mono44100, int numSamples)
{
    // A base de wavelets e' construida em reset(), por isso e' preciso de um
    // reset antes de calcular.
    reset();
    return computeCqt (mono44100, numSamples);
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
    // O contrato do upstream (librosa.cqt). Ver o comentario do `CqtBasis`.
    //
    // O enquadramento e' o `stft` do librosa com `center=True`: o sinal e'
    // centrado com N/2 zeros de cada lado, e o frame f e'
    //     y[f*hop - N/2 : f*hop + N/2]
    // com N/2 = 1 (a janela e' rectangular, o Hann ja' esta' dentro dos
    // wavelets). O numero de frames e' 1 + numSamples/hop.
    const int N   = cqtBasis.nFft;
    const int pad = N / 2;
    const int nFrames = N > 0 ? (1 + numSamples / hopLength) : 0;

    juce::AudioBuffer<float> result ((int) cqtBasis.nBins, std::max (1, nFrames));
    result.clear();

    if (nFrames <= 0 || ! cqtBasisValid || N <= 0)
        return result;

    juce::dsp::FFT fft ((int) std::log2 ((double) N));

    std::vector<std::complex<float>> frame ((size_t) N);
    std::vector<std::complex<float>> spectrum ((size_t) N);

    for (int f = 0; f < nFrames; ++f)
    {
        // frame[n] = y[f*hop - pad + n]  (zero a mais nas pontas)
        const int centre = f * hopLength;
        for (int n = 0; n < N; ++n)
        {
            const int src = centre - pad + n;
            frame[(size_t) n] = { (src >= 0 && src < numSamples) ? audio[src] : 0.0f, 0.0f };
        }

        fft.perform (frame.data(), spectrum.data(), false);

        for (int b = 0; b < (int) cqtBasis.nBins; ++b)
        {
            const int s = cqtBasis.bandStart[(size_t) b];
            const int n = cqtBasis.bandCount[(size_t) b];
            const std::complex<float>* w = cqtBasis.bands.data() + cqtBasis.bandOffset[(size_t) b];

            std::complex<float> acc (0.0f, 0.0f);
            for (int i = 0; i < n; ++i)
                acc += w[(size_t) i] * spectrum[(size_t) (s + i)];

            const double length = cqtBasis.lengths[(size_t) b];
            const double mag = std::abs (acc) / std::sqrt (length);

            result.getWritePointer (b)[f] = (float) std::log1p (mag);
        }
    }

    return result;
}

#include "BeatThisFeatureExtractor.h"

#include <cmath>
#include <cstring>

namespace
{

//==============================================================================
// Escala mel Slaney (igual ao torchaudio com mel_scale="slaney").
// Linear abaixo de 1000 Hz, logaritmica acima.
double hzToMelSlaney (double hz) noexcept
{
    const double fSp = 200.0 / 3.0;        // 66.666... Hz por mel na zona linear
    const double minLogHz = 1000.0;
    const double minLogMel = minLogHz / fSp; // 15.0
    const double logStep = std::log (6.4) / 27.0;

    if (hz < minLogHz)
        return hz / fSp;
    return minLogMel + std::log (hz / minLogHz) / logStep;
}

double melToHzSlaney (double mel) noexcept
{
    const double fSp = 200.0 / 3.0;
    const double minLogMel = 1000.0 / fSp; // 15.0
    const double logStep = std::log (6.4) / 27.0;

    if (mel < minLogMel)
        return fSp * mel;
    return 1000.0 * std::exp (logStep * (mel - minLogMel));
}

//==============================================================================
// Janela de Hann periodica (periodic=True do torch.hann_window):
// w[n] = 0.5 - 0.5 * cos(2*pi*n/N), n = 0..N-1 (o ultimo sample nao e zero).
void buildPeriodicHann (juce::Array<float>& window, int size) noexcept
{
    window.clear();
    window.ensureStorageAllocated (size);
    const double invN = 1.0 / size;
    for (int n = 0; n < size; ++n)
        window.add ((float) (0.5 - 0.5 * std::cos (2.0 * juce::MathConstants<double>::pi * n * invN)));
}

// Banco de filtros mel triangulares Slaney (norm=None: sem normalizacao de area).
// Resultado armazenado linha-major por banda: melMatrix[j * numFreqs + k].
void buildSlaneyMelMatrix (juce::Array<float>& mel, int numBands, int numFreqs,
                           double sampleRate, double fMin, double fMax) noexcept
{
    mel.clear();
    mel.ensureStorageAllocated (numBands * numFreqs);

    juce::Array<double> allFreqs;
    allFreqs.ensureStorageAllocated (numFreqs);
    const double nyquist = sampleRate / 2.0;          // torchaudio usa sample_rate // 2
    for (int k = 0; k < numFreqs; ++k)
        allFreqs.add (nyquist * k / (numFreqs - 1));

    const int m = numBands;
    juce::Array<double> fPts;
    fPts.ensureStorageAllocated (m + 2);
    const double mMin = hzToMelSlaney (fMin);
    const double mMax = hzToMelSlaney (fMax);
    for (int j = 0; j < m + 2; ++j)
        fPts.add (melToHzSlaney (mMin + (mMax - mMin) * j / (m + 1)));

    juce::Array<double> fDiff;
    fDiff.ensureStorageAllocated (m + 1);
    for (int j = 0; j < m + 1; ++j)
        fDiff.add (fPts[j + 1] - fPts[j]);

    for (int j = 0; j < m; ++j)
    {
        const double f0 = fPts[j];
        const double f1 = fPts[j + 1];
        const double f2 = fPts[j + 2];
        const double d1 = fDiff[j];
        const double d2 = fDiff[j + 1];
        for (int k = 0; k < numFreqs; ++k)
        {
            const double fk = allFreqs[k];
            const double down = (fk - f0) / d1;
            const double up = (f2 - fk) / d2;
            double value = down < up ? down : up;
            if (value < 0.0)
                value = 0.0;
            mel.add ((float) value);
        }
    }
}

} // namespace

//==============================================================================
BeatThisFeatureExtractor::BeatThisFeatureExtractor() : fft (10)
{
    buildPeriodicHann (window, fftSize);
    buildSlaneyMelMatrix (melMatrix, melBands, fftSize / 2 + 1, sampleRate, 30.0, 11000.0);
}

BeatThisFeatureExtractor::~BeatThisFeatureExtractor() = default;

bool BeatThisFeatureExtractor::initialise (double inputSampleRateArg)
{
    if (!(inputSampleRateArg > 0.0))
        return false;

    inputSampleRate = inputSampleRateArg;
    initialised = true;
    reset();
    return true;
}

void BeatThisFeatureExtractor::reset()
{
    inputBuffer.setSize (1, 0);
    resampled.setSize (1, 0);
    resampler.reset();
    frames.clear();
}

bool BeatThisFeatureExtractor::pushSamples (const float* mono, int numSamples)
{
    if (! initialised)
        return false;
    if (numSamples <= 0)
        return true;
    if (mono == nullptr)
        return false;

    const int old = inputBuffer.getNumSamples();
    inputBuffer.setSize (1, old + numSamples, true, false);
    std::memcpy (inputBuffer.getWritePointer (0) + old, mono,
                 (size_t) numSamples * sizeof (float));
    return true;
}

bool BeatThisFeatureExtractor::finish()
{
    if (! initialised)
        return false;

    const float* inData = inputBuffer.getReadPointer (0);
    const int nIn = inputBuffer.getNumSamples();

    const float* procData = inData;
    int procSamples = nIn;

    if (inputSampleRate != sampleRate)
    {
        // Reamostra Lagrange para 22 050 Hz. speedRatio = amostras de entrada
        // por amostra de saida. Estado do interpolador reiniciado: inicio
        // deterministico de cada faixa.
        const double speedRatio = inputSampleRate / sampleRate;
        const int nOut = (int) std::floor (double (nIn) * sampleRate / inputSampleRate);
        resampled.setSize (1, nOut > 0 ? nOut : 0);
        if (nOut > 0)
        {
            resampler.reset();
            resampler.process (speedRatio, procData, resampled.getWritePointer (0), nOut);
        }
        procData = resampled.getReadPointer (0);
        procSamples = nOut;
    }

    // torchaudio reflect-pad requires pad (= fftSize/2) < numSamples.
    // Match upstream: fail explicitly instead of silently yielding zero frames.
    // Clear frames on the failure path so getFrames() never reports stale
    // data from a previous successful extraction after finish() == false.
    if (procSamples <= fftSize / 2)
    {
        frames.clear();
        return false;
    }

    processBlock (procData, procSamples);
    return true;
}

void BeatThisFeatureExtractor::processBlock (const float* samples, int numSamples)
{
    frames.clear();
    // Defensive guard: the reflect-pad loops below read samples out of bounds
    // for numSamples <= fftSize/2 (512). finish() owns this contract, but the
    // guard is kept here as well in case processBlock gains another caller.
    if (numSamples <= fftSize / 2)
        return;

    juce::AudioBuffer<float> padded (1, numSamples + fftSize);
    float* const p = padded.getWritePointer (0);

    // Reflect (PyTorch): eixo de reflexao na amostra de borda, sem repeti-la.
    const int half = fftSize / 2;
    for (int i = 0; i < half; ++i)
        p[i] = samples[half - i];           // p[0] = x[512], ..., p[511] = x[1]
    std::memcpy (p + half, samples, (size_t) numSamples * sizeof (float));
    for (int i = 0; i < half; ++i)
        p[half + numSamples + i] = samples[numSamples - 2 - i]; // p[N+512] = x[N-2]

    const int numFrames = 1 + numSamples / hopSize;
    const int numFreqs = fftSize / 2 + 1;
    const float norm = (float) std::sqrt (double (fftSize));

    // Properly sized magnitude scratch (fftSize/2 + 1 = 513 bins), not a
    // zero-logical-size Array with storage-only access.
    std::array<float, fftSize / 2 + 1> mag;
    float* const magData = mag.data();
    float fftData[fftSize * 2];

    for (int t = 0; t < numFrames; ++t)
    {
        const float* const src = p + t * hopSize;
        float* const fftReal = fftData;
        for (int n = 0; n < fftSize; ++n)
            fftReal[n] = src[n] * window.getRawDataPointer()[n];
        std::memset (fftReal + fftSize, 0, (size_t) fftSize * sizeof (float));

        fft.performFrequencyOnlyForwardTransform (fftReal, true);
        for (int k = 0; k < numFreqs; ++k)
            magData[k] = fftReal[k] / norm;

        Frame frame;
        const float* const melBase = melMatrix.getRawDataPointer();
        for (int j = 0; j < melBands; ++j)
        {
            const float* const band = melBase + (size_t) j * numFreqs;
            double energy = 0.0;
            for (int k = 0; k < numFreqs; ++k)
                energy += double (band[k]) * double (magData[k]);
            frame[j] = (float) std::log1p (1000.0 * energy);
        }
        frames.add (frame);
    }
}

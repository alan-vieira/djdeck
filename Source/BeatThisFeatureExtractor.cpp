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
    finished_ = false;
    reset();
    return true;
}

void BeatThisFeatureExtractor::reset()
{
    inputBuffer.setSize (1, 0);
    inputConsumedOffset = 0;
    totalInputsFed = 0;

    resampled.setSize (1, 0);
    resampledBase = 0;
    totalResampled = 0;
    nextFrame = 0;

    finished_ = false;
    resampler.reset();
    frames.clear();
}

// Retorna o índice absoluto da primeira amostra ainda necessária em
// `resampled` para produzir o frame `nextFrameIdx` e seguintes. Amostras
// abaixo desse índice já não são necessárias (salvo o reflect-pad inicial,
// que só é usado pelos primeiros frames e fica protegido pelo limite acima).
static int firstStillNeeded (int nextFrameIdx)
{
    // Frame nextFrameIdx precisa de amostras reais a partir de
    // nextFrameIdx * hopSize - fftSize/2 (o padded[j<512] usa o reflect-pad
    // inicial com amostras 1..512, protegidas separadamente).
    const int lo = nextFrameIdx * BeatThisFeatureExtractor::hopSize - BeatThisFeatureExtractor::fftSize / 2;
    return lo > 0 ? lo : 0;
}

bool BeatThisFeatureExtractor::pushSamples (const float* mono, int numSamples)
{
    if (! initialised)
        return false;
    if (numSamples <= 0)
        return true;
    if (mono == nullptr)
        return false;

    // Quando a taxa de entrada já é a taxa alvo, não há resamplagem: as
    // amostras vão diretamente para o buffer de saída do resamplador. Isso
    // é importante porque o interpolador Lagrange com speedRatio=1.0 NÃO é
    // transparente (aplica a janela de Lagrange), enquanto a versão em lote
    // ignora o resamplador quando as taxas coincidem.
    if (inputSampleRate == sampleRate)
    {
        const int old = resampled.getNumSamples();
        resampled.setSize (1, old + numSamples, true, false);
        std::memcpy (resampled.getWritePointer (0) + old, mono,
                     (size_t) numSamples * sizeof (float));
        totalResampled += numSamples;
        totalInputsFed += numSamples;
    }
    else
    {
        // 1. Acumula as novas amostras brutas no buffer de entrada.
        const int old = inputBuffer.getNumSamples();
        inputBuffer.setSize (1, old + numSamples, true, false);
        std::memcpy (inputBuffer.getWritePointer (0) + old, mono,
                     (size_t) numSamples * sizeof (float));
        totalInputsFed += numSamples;

        // 2. Reamostra o suficiente para atingir a meta de saída acumulada.
        //    Meta: totalResampled == floor(totalInputsFed * sampleRate / inputSampleRate),
        //    igual ao processamento em lote (batch). O resamplador mantém estado
        //    entre blocos, portanto o resultado é idêntico ao batch.
        const int targetResampled = (int) std::floor (double (totalInputsFed) * sampleRate / inputSampleRate);
        const int nOutDesired = targetResampled - totalResampled;
        if (nOutDesired > 0)
            resamplePending (nOutDesired);
    }

    // 3. Emite quantos frames STFT forem possíveis sem reflect-pad final.
    produceAvailableFrames();

    // Avanca a fronteira de descarte para firstStillNeeded(nextFrame) e
    // compacta o buffer de saida quando a distancia entre a base e a fronteira
    // cresce demais, mantendo a memoria limitada sem copiar a cada bloco.
    // A base (indice absoluto de resampled[0]) e a fronteira sao quantidades
    // distintas: depois da compactacao, resampled[0] passa a ser a amostra
    // absoluta da fronteira, mantendo o mapeamento absoluto->buffer correto.
    const int frontier = firstStillNeeded (nextFrame);
    const int discard = frontier - resampledBase;
    if (discard > 8192)
    {
        const int restantes = resampled.getNumSamples();
        const int remaining = restantes - discard;
        if (remaining > 0)
            std::memmove (resampled.getWritePointer (0),
                          resampled.getReadPointer (0) + discard,
                          (size_t) remaining * sizeof (float));
        resampled.setSize (1, remaining, true, false);
        resampledBase = frontier;
    }

    // Compacta inputBuffer quando o offset de consumo cresce demais.
    //
    // O `setSize` TEM de preservar o conteudo (keepExistingContent=true): com
    // false, a realocacao nao copia nada e o `memmove` anterior fica
    // destruido — o reamostrador passava a ler lixo a partir da primeira
    // compactacao. O sintoma so aparecia depois do offset passar de 8192, e
    // um teste de determinismo nao o apanha (ver o teste de compactacao em
    // tests/test_beat_this_feature.cpp).
    if (inputConsumedOffset > 8192)
    {
        const int remaining = inputBuffer.getNumSamples() - inputConsumedOffset;
        if (remaining > 0)
            std::memmove (inputBuffer.getWritePointer (0), inputBuffer.getReadPointer (0) + inputConsumedOffset,
                          (size_t) remaining * sizeof (float));
        inputBuffer.setSize (1, remaining, true, false);
        inputConsumedOffset = 0;
    }

    return true;
}

int BeatThisFeatureExtractor::resamplePending (int nOutDesired)
{
    const double speedRatio = inputSampleRate / sampleRate;
    int produced = 0;

    while (produced < nOutDesired)
    {
        const float* const inPtr = inputBuffer.getReadPointer (0) + inputConsumedOffset;
        const int inAvailable = inputBuffer.getNumSamples() - inputConsumedOffset;
        if (inAvailable <= 0)
            break;

        // Quantas saídas podemos produzir com as entradas disponíveis sem
        // ler além do buffer. O interpolador precisa de speedRatio entradas
        // por saída; a margem fracionária é tratada pelo estado interno
        // (subSamplePos) e pelo valor de retorno numUsed.
        const int maxByInput = (int) std::floor (inAvailable / speedRatio);
        if (maxByInput <= 0)
            break;

        const int nOut = juce::jmin (nOutDesired - produced, maxByInput);
        juce::AudioBuffer<float> outBlock (1, nOut);

        // process() devolve o número de amostras de entrada consumidas e
        // produz exatamente nOut saídas.
        const int nConsumed = resampler.process (speedRatio, inPtr,
                                                 outBlock.getWritePointer (0), nOut);

        // Acumula as saídas no buffer resampled.
        const int old = resampled.getNumSamples();
        resampled.setSize (1, old + nOut, true, false);
        std::memcpy (resampled.getWritePointer (0) + old, outBlock.getReadPointer (0),
                     (size_t) nOut * sizeof (float));

        produced += nOut;
        totalResampled += nOut;
        inputConsumedOffset += nConsumed;

        // Se o resamplador não consumiu nenhuma entrada (estagna), evita loop infinito.
        if (nConsumed <= 0)
            break;
    }

    return produced;
}

void BeatThisFeatureExtractor::produceAvailableFrames()
{
    // Enquanto o frame nextFrame estiver totalmente disponível (sem precisar
    // do reflect-pad final), emite-o.
    while (true)
    {
        const int frameStart = nextFrame * hopSize;
        // O frame precisa da última amostra real da janela (antes do pad final):
        // índice frameStart + fftSize/2 - 1.
        const int lastRealNeeded = frameStart + fftSize / 2 - 1;
        if (lastRealNeeded >= totalResampled)
            break; // ainda não há amostras suficientes (precisaria do pad final)

        // O frame 0 e o 1 tocam o reflect-pad inicial (amostras 1..512),
        // que exige totalResampled >= 513.
        if (nextFrame <= 1 && totalResampled < fftSize / 2 + 1)
            break;

        produceFrame (nextFrame);
        ++nextFrame;
    }
}

void BeatThisFeatureExtractor::produceFrame (int frameIndex)
{
    float padded[fftSize];
    gatherPadded (frameIndex, padded, false);
    processFrame (padded);
}

void BeatThisFeatureExtractor::gatherPadded (int frameIndex, float* padded, bool allowRightReflect) const
{
    const int half = fftSize / 2;
    const float* const samples = resampled.getReadPointer (0);
    const int frameStart = frameIndex * hopSize;

    for (int j = 0; j < fftSize; ++j)
    {
        const int paddedIndex = frameStart + j;
        const int sampleIndex = paddedIndex - half; // índice na amostra real (padded = sample + 512)

        if (sampleIndex < 0)
        {
            // Reflect-pad inicial: padded[j] = samples[half - j] (eixo na borda, sem repetir).
            // sampleIndex < 0 => paddedIndex < half => usa samples[half - paddedIndex].
            const int src = half - paddedIndex; // samples[512 - paddedIndex]
            padded[j] = samples[src - resampledBase];
        }
        else if (sampleIndex < totalResampled)
        {
            padded[j] = samples[sampleIndex - resampledBase];
        }
        else if (allowRightReflect)
        {
            // Reflect-pad final (so' em finish(), allowRightReflect == true).
            // padded[j] = samples[totalResampled - 2 - (sampleIndex - (totalResampled - 1))]
            //            = samples[2 * totalResampled - 2 - sampleIndex]
            const int src = 2 * totalResampled - 2 - sampleIndex;
            padded[j] = samples[src - resampledBase];
        }
        else
        {
            // Sem reflect-pad a direita (frames regulares de produceFrame):
            // o zero e' o padding correto — nao e' permitido ler a esquerda do
            // inicio do buffer.
            padded[j] = 0.0f;
        }
    }
}

void BeatThisFeatureExtractor::processFrame (const float* padded)
{
    const int numFreqs = fftSize / 2 + 1;
    const float norm = (float) std::sqrt (double (fftSize));
    float fftData[fftSize * 2];

    float* const fftReal = fftData;
    for (int n = 0; n < fftSize; ++n)
        fftReal[n] = padded[n] * window.getRawDataPointer()[n];
    std::memset (fftReal + fftSize, 0, (size_t) fftSize * sizeof (float));

    fft.performFrequencyOnlyForwardTransform (fftReal, true);

    std::array<float, fftSize / 2 + 1> mag;
    float* const magData = mag.data();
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

bool BeatThisFeatureExtractor::finish()
{
    if (! initialised)
        return false;

    finished_ = true;

    // torchaudio exige pad (512) < numSamples; N <= 512 falha explicitamente.
    // Limpa frames para nunca reportar dados estaleiros após falha.
    if (totalResampled <= fftSize / 2)
    {
        frames.clear();
        return false;
    }

    // Emite os frames restantes que precisam do reflect-pad final.
    const int totalFrames = 1 + totalResampled / hopSize;
    while (nextFrame < totalFrames)
    {
        float padded[fftSize];
        gatherPadded (nextFrame, padded, true);
        processFrame (padded);
        ++nextFrame;
    }

    return true;
}

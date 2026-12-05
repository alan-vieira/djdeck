#include "WaveformEnvelope.h"

#include <cmath>
#include <cstring>

//==============================================================================
namespace
{
    // O cabecalho do formato "jatm" do AudioThumbnail (ver
    // juce_AudioThumbnail.cpp: `write` da cache):
    //
    //   "jatm" (4) | int samplesPerPoint | int64 totalSamples
    //   | int64 numSamplesFinished | int numPoints | int numChannels
    //   | int sampleRate | int64 (0) | int64 (0)
    //
    // Depois vem, por ponto e por canal, o par [min int8, max int8].
    constexpr size_t cabecalhoJatm = 52;

    template <typename T>
    T ler (const juce::MemoryBlock& blob, size_t offset)
    {
        T valor {};
        // `getData()` devolve `const void*`: nao ha aritmetica, por isso o cast.
        std::memcpy (&valor, static_cast<const char*> (blob.getData()) + offset, sizeof (T));
        return valor;
    }
}

//==============================================================================
bool buildEnvelopeFromPeaks (const juce::MemoryBlock& peaksBlob,
                              juce::Array<float>& envelopeOut,
                              double& secondsPerPointOut)
{
    envelopeOut.clear();
    secondsPerPointOut = 0.0;

    if (peaksBlob.getSize() < cabecalhoJatm)
        return false;

    if (std::memcmp (peaksBlob.getData(), "jatm", 4) != 0)
        return false;

    const auto totalSamples   = ler<juce::int64> (peaksBlob, 8);
    const auto samplesFinished = ler<juce::int64> (peaksBlob, 16);
    const auto numPoints      = ler<int> (peaksBlob, 24);
    const auto numChannels    = ler<int> (peaksBlob, 28);
    const auto sampleRate     = ler<int> (peaksBlob, 32);

    if (numPoints <= 0 || numChannels <= 0 || sampleRate <= 0)
        return false;

    // O blob pode vir com o ULTIMO ponto incompleto (a ultima janela parcial
    // da faixa): measured em 1 das 17 faixas da biblioteca.
    const auto bytesPorPonto = static_cast<size_t> (numChannels) * 2;
    const auto bytesDisponiveis = peaksBlob.getSize() - cabecalhoJatm;
    const auto pontosCompletos = static_cast<int> (bytesDisponiveis / bytesPorPonto);
    const auto pontosUsados = juce::jmin (numPoints, pontosCompletos);

    if (pontosUsados <= 0)
        return false;

    envelopeOut.ensureStorageAllocated (pontosUsados);

    size_t offset = cabecalhoJatm;

    for (int i = 0; i < pontosUsados; ++i)
    {
        float magnitude = 0.0f;

        for (int c = 0; c < numChannels; ++c)
        {
            const auto mn = static_cast<float> (ler<signed char> (peaksBlob, offset));
            const auto mx = static_cast<float> (ler<signed char> (peaksBlob, offset + 1));
            offset += 2;

            magnitude = juce::jmax (magnitude, juce::jmax (std::abs (mn), std::abs (mx)) / 128.0f);
        }

        envelopeOut.add (magnitude);
    }

    // O tempo de cada ponto: o que o ficheiro cobre, na taxa do ficheiro.
    const auto samples = samplesFinished > 0 ? samplesFinished : totalSamples;

    if (samples <= 0)
        return false;

    secondsPerPointOut = (static_cast<double> (samples) / static_cast<double> (sampleRate))
                         / static_cast<double> (envelopeOut.size());

    return secondsPerPointOut > 0.0;
}

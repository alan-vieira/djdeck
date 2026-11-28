#include "WaveformPeakBuilder.h"

#include <cmath>
#include <limits>
#include <cstring>

#include <juce_core/juce_core.h>

//==============================================================================
void WaveformPeakBuilder::reset (int samplesPerPointArg,
                                 int numChannelsArg,
                                 int sampleRateArg,
                                 juce::int64 totalSamplesArg)
{
    samplesPerPoint = samplesPerPointArg;
    numChannels = numChannelsArg;
    sampleRate = sampleRateArg;
    totalSamples = totalSamplesArg;

    numThumbnailSamples = (totalSamples <= 0)
        ? 1
        : (int) (1 + static_cast<double> (totalSamples) / static_cast<double> (samplesPerPoint));

    valid = (numChannels > 0 && sampleRate > 0 && samplesPerPoint > 0);

    currentWindowStart = -1;
    currentMin.clear();
    currentMax.clear();

    closedData.clear();
    closedCount = 0;
}

void WaveformPeakBuilder::openWindow (juce::int64 windowStart)
{
    currentWindowStart = windowStart;
    currentMin.clear();
    currentMax.clear();
    currentMin.ensureStorageAllocated (numChannels);
    currentMax.ensureStorageAllocated (numChannels);
    for (int c = 0; c < numChannels; ++c)
    {
        currentMin.add (std::numeric_limits<float>::max());
        currentMax.add (-std::numeric_limits<float>::max());
    }
}

void WaveformPeakBuilder::closeWindow()
{
    for (int c = 0; c < numChannels; ++c)
    {
        const float minVal = currentMin.getUnchecked (c);
        const float maxVal = currentMax.getUnchecked (c);

        // Janela sem amostras: escreve 0/0 (silencio), sem ajuste de min != max.
        if (minVal == std::numeric_limits<float>::max()
            || maxVal == -std::numeric_limits<float>::max())
        {
            closedData.add (static_cast<juce::int8> (0));
            closedData.add (static_cast<juce::int8> (0));
            continue;
        }

        // Quantizacao igual ao JUCE (AudioThumbnail::MinMaxValue::setFloat).
        juce::int8 minQ = static_cast<juce::int8> (
            juce::jlimit (-128, 127, juce::roundToInt (minVal * 127.0f)));
        juce::int8 maxQ = static_cast<juce::int8> (
            juce::jlimit (-128, 127, juce::roundToInt (maxVal * 127.0f)));

        if (minQ == maxQ)
        {
            if (maxQ == 127)
                minQ = static_cast<juce::int8> (minQ - 1);
            else
                maxQ = static_cast<juce::int8> (maxQ + 1);
        }

        closedData.add (minQ);
        closedData.add (maxQ);
    }

    closedCount++;
    currentWindowStart = -1;
}

void WaveformPeakBuilder::flush()
{
    if (currentWindowStart >= 0)
        closeWindow();
}

void WaveformPeakBuilder::addBlock (const juce::AudioBuffer<float>& block,
                                    juce::int64 startSample,
                                    int numSamplesToUse)
{
    jassert (numChannels > 0);
    jassert (block.getNumChannels() == numChannels);

    const int numSamples = numSamplesToUse < 0
                         ? block.getNumSamples()
                         : juce::jmin (numSamplesToUse, block.getNumSamples());
    if (numSamples <= 0)
        return;

    for (int i = 0; i < numSamples; ++i)
    {
        const juce::int64 sampleIndex = startSample + i;
        const juce::int64 windowStart = (sampleIndex / samplesPerPoint) * samplesPerPoint;

        if (currentWindowStart != windowStart)
        {
            if (currentWindowStart >= 0)
                closeWindow();
            openWindow (windowStart);
        }

        for (int c = 0; c < numChannels; ++c)
        {
            const float v = block.getSample (c, i);
            if (v < currentMin.getUnchecked (c))
                currentMin.set (c, v);
            if (v > currentMax.getUnchecked (c))
                currentMax.set (c, v);
        }
    }
}

juce::MemoryBlock WaveformPeakBuilder::buildJatmBlock() const
{
    juce::MemoryBlock block;

    // Fecha a janela parcial em aberto (se houver).
    // Nota: buildJatmBlock e const, entao usamos uma copia local para o fechamento.
    // Como nao podemos mutar estado const, recriamos a logica de fechamento aqui
    // operando sobre os dados ja acumulados em closedData mais a janela atual.
    // Para simplificar e manter const-correcao, o chamador deve garantir que
    // todas as janelas ja foram fechadas (closeWindow chamado no final do fluxo).
    // Aqui apenas construimos o blob a partir do que ja foi acumulado.

    // Cabeçalho jatm (little-endian).
    block.append ("jatm", 4);

    block.append ((const juce::uint8*) &samplesPerPoint, sizeof (samplesPerPoint));
    block.append ((const juce::uint8*) &totalSamples, sizeof (totalSamples));
    block.append ((const juce::uint8*) &totalSamples, sizeof (totalSamples)); // numSamplesFinished == totalSamples
    {
        const juce::int32 nts = numThumbnailSamples;
        block.append ((const juce::uint8*) &nts, sizeof (nts));
    }
    {
        const juce::int32 nc = numChannels;
        block.append ((const juce::uint8*) &nc, sizeof (nc));
    }
    {
        const juce::int32 sr = sampleRate;
        block.append ((const juce::uint8*) &sr, sizeof (sr));
    }
    {
        juce::int64 reserved = 0;
        block.append ((const juce::uint8*) &reserved, sizeof (reserved));
        block.append ((const juce::uint8*) &reserved, sizeof (reserved));
    }

    // Dados dos pontos: [min, max] x numChannels, por ponto, ja acumulados em
    // closedData (os bytes ja estao na ordem correta: ponto 0 canal 0, ponto 0
    // canal 1, ..., ponto 1 canal 0, ...).
    const size_t dataBytes = (size_t) closedData.size();
    block.append (closedData.getRawDataPointer(), dataBytes);

    return block;
}

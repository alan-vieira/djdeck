#pragma once

#include <juce_core/juce_core.h>
#include <juce_audio_basics/juce_audio_basics.h>

#include <cstdint>
#include <vector>

//==============================================================================
// Construtor de picos de waveform no formato JUCE "jatm" (little-endian),
// compatível com juce::AudioThumbnail::loadFrom().
//
// Layout do blob:
//
//   "jatm"                   4 bytes  (magia)
//   samplesPerThumbSample    int32
//   totalSamples             int64
//   numSamplesFinished       int64
//   numThumbnailSamples      int32
//   numChannels              int32
//   sampleRate               int32
//   reservado                2 x int64 (16 bytes)
//   [min int8, max int8] x numChannels, por ponto thumbnail
//
// Regras:
//   - samplesPerPoint = 1024 (unico nível persistido).
//   - numThumbnailSamples = 1 + floor(totalSamples / samplesPerPoint).
//   - Quantizacao igual ao JUCE: roundToInt(range * 127), clamp [-128,127],
//     int8, com o ajuste que garante min != max (igual a
//     AudioThumbnail::MinMaxValue::setFloat).
//   - Pontos gravados em ordem: ponto 0 canal 0, ponto 0 canal 1, ...,
//     ponto 1 canal 0, ...
//   - addBlock aceita blocos que cruzam fronteiras de janela sem perder
//     amostras.
//
// Mantém apenas a janela parcial atual mais os pares min/máx já fechados,
// nunca o PCM integral da faixa.
class WaveformPeakBuilder
{
public:
    WaveformPeakBuilder() = default;
    ~WaveformPeakBuilder() = default;

    void reset (int samplesPerPoint, int numChannels, int sampleRate,
                juce::int64 totalSamples);

    // Acumula min/máx por canal para as janelas cobertas por `block`, cujos
    // samples começam na posição absoluta `startSample` do arquivo.
    // `numSamplesToUse` < 0 usa o bloco inteiro. O pipeline passa a contagem
    // valida do ultimo bloco para nao arrastar samples velhos do buffer
    // reutilizado (Task 12).
    void addBlock (const juce::AudioBuffer<float>& block, juce::int64 startSample,
                   int numSamplesToUse = -1);

    // Fecha a janela parcial em aberto (ultima janela do arquivo). Deve ser
    // chamado antes de buildJatmBlock() para nao perder a ultima janela parcial.
    void flush();

    juce::MemoryBlock buildJatmBlock() const;
    bool isValid() const noexcept { return valid; }

private:
    int samplesPerPoint = 1024;
    int numChannels = 0;
    int sampleRate = 0;
    juce::int64 totalSamples = 0;
    int numThumbnailSamples = 0;
    bool valid = false;

    // Janela parcial em acumulacao.
    juce::int64 currentWindowStart = -1;   // -1 = nenhuma janela aberta
    juce::Array<float> currentMin;         // tamanho numChannels
    juce::Array<float> currentMax;         // tamanho numChannels

    // Janelas fechadas: cada entrada e um par (min, max) por canal,
    // armazenado como [min0, max0, min1, max1, ...] para numChannels canais.
    juce::Array<juce::int8> closedData;    // tamanho numThumbnailSamples * numChannels * 2
    int closedCount = 0;                   // numero de janelas fechadas

    void openWindow (juce::int64 windowStart);
    void closeWindow();
};

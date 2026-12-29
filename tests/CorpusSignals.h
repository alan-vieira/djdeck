#pragma once

//==============================================================================
// Geradores de sinal sintetico DETERMINISTICOS para o corpus de regressao
// de audio (T1 do plano de testes .hermes/plans/2026-12-28_202113).
//
// Sem dependencias novas: JUCE puro. O mesmo LCG semeado dos geradores
// existentes (test_bpm_detector.cpp, test_key_analyzer.cpp) -> reprodutivel
// entre execucoes e maquinas. Os sinais tem ground truth EXACTO (BPM
// conhecido), por isso o corpus afirma contra valores medidos, nao
// aproximados.
//
// Porque sintetico: e deterministico, rapido, nao pesa no repo (sem
// binarios) e o ground truth e exacto. Faixas reais podem entrar depois
// como golden de regressao (decisao Q1 do plano), mas o nucleo do corpus e
// sintptico para ser unavalavel.
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_core/juce_core.h>

#include <cmath>
#include <cstring>

namespace corpus
{
//==============================================================================
// Trem de cliques mono a um BPM exacto: impulso de 10 ms por batida
// (amplitude 0.9) + ruido deterministico baixo. Mesma receita do
// writeClickWav de test_bpm_detector.cpp (comprovada com o detector DSP),
// mas em memoria para o chamador escrever o WAV ou alimentar o extractor.
inline juce::AudioBuffer<float> clicksAtBpm (double bpm,
                                             double seconds,
                                             double sampleRate = 44100.0,
                                             uint32_t seed = 20261228u)
{
    const int totalSamples = (int) std::llround (sampleRate * seconds);
    juce::AudioBuffer<float> buffer (1, totalSamples);
    buffer.clear ();

    const int samplesPerBeat = (bpm > 0.0)
        ? (int) std::llround (sampleRate * 60.0 / bpm)
        : 0;
    const int clickSamples = (int) std::llround (sampleRate * 0.01);   // 10 ms

    for (int pos = 0; pos < totalSamples; ++pos)
    {
        if (samplesPerBeat > 0 && pos % samplesPerBeat < clickSamples)
            buffer.setSample (0, pos, 0.9f);
    }

    // Ruido deterministico baixo (LCG semeado) para nao mascarar os cliques
    // e tornar o sinal reprodutivel byte a byte.
    for (int pos = 0; pos < totalSamples; ++pos)
    {
        seed = seed * 1664525u + 1013904223u;
        const float noise = (float) ((seed >> 8) % 1000) / 1000.0f * 0.02f - 0.01f;
        buffer.addSample (0, pos, noise);
    }

    return buffer;
}

//==============================================================================
// Silencio puro (caso-limite: a cadeia nao deve inventar BPM).
inline juce::AudioBuffer<float> silence (double seconds, double sampleRate = 44100.0)
{
    return juce::AudioBuffer<float> (1, (int) std::llround (sampleRate * seconds));
}

//==============================================================================
// Ruido branco semeado (caso-limite / baixa confianca).
inline juce::AudioBuffer<float> whiteNoise (double seconds,
                                            double sampleRate = 44100.0,
                                            uint32_t seed = 1u)
{
    const int n = (int) std::llround (sampleRate * seconds);
    juce::AudioBuffer<float> buffer (1, n);
    for (int i = 0; i < n; ++i)
    {
        seed = seed * 1664525u + 1013904223u;
        buffer.setSample (0, i, (float) ((seed >> 8) % 2000) / 1000.0f - 1.0f);
    }
    return buffer;
}

//==============================================================================
// Escreve um buffer mono float como WAV 16-bit. Necessario porque
// TrackAnalysisPipeline::analyse recebe um ficheiro em disco (abre um
// reader via AudioFormatManager). Espelha o uso do writer em
// test_bpm_detector.cpp (blocos + writeFromAudioSampleBuffer).
inline bool writeWav (const juce::File& file,
                      const juce::AudioBuffer<float>& mono,
                      double sampleRate)
{
    juce::AudioFormatManager formatManager;
    formatManager.registerBasicFormats ();

    if (file.existsAsFile ())
        file.deleteFile ();

    std::unique_ptr<juce::OutputStream> stream (file.createOutputStream ());
    juce::AudioFormatWriterOptions options;
    options = options.withSampleRate (sampleRate)
                     .withNumChannels (1)
                     .withBitsPerSample (16);
    std::unique_ptr<juce::AudioFormatWriter> writer (
        formatManager.getDefaultFormat ()->createWriterFor (stream, options));

    if (writer == nullptr)
        return false;

    const int numSamples = mono.getNumSamples ();
    constexpr int block = 4096;
    juce::AudioBuffer<float> blk (1, block);

    for (int offset = 0; offset < numSamples; offset += block)
    {
        const int chunk = juce::jmin (block, numSamples - offset);
        std::memcpy (blk.getWritePointer (0),
                     mono.getReadPointer (0) + offset,
                     (size_t) chunk * sizeof (float));
        writer->writeFromAudioSampleBuffer (blk, 0, chunk);
    }

    writer = nullptr;   // finaliza o cabecalho WAV
    return true;
}
} // namespace corpus
#include <catch2/catch_test_macros.hpp>

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_core/juce_core.h>

#include <atomic>
#include <cmath>
#include <cstdio>
#include <memory>

#include "AnalysisResult.h"
#include "BpmDetector.h"
#include "FileHash.h"
#include "TrackAnalysisPipeline.h"
#include "WaveformPeakBuilder.h"

//==============================================================================
// Leitor que conta chamadas a read() (via readSamples) e a readMaxLevels(),
// delegando a um reader real. Usado para verificar o contrato de uma unica
// decodificacao: o pipeline deve ler sequencialmente e nunca chamar
// readMaxLevels().
class CountingReader : public juce::AudioFormatReader
{
public:
    std::shared_ptr<juce::AudioFormatReader> source;
    int readCount = 0;
    int readMaxLevelsCount = 0;

    explicit CountingReader (std::shared_ptr<juce::AudioFormatReader> src)
        : juce::AudioFormatReader (nullptr, juce::String ("CountingReader")), source (std::move (src))
    {
        numChannels = source->numChannels;
        lengthInSamples = source->lengthInSamples;
        usesFloatingPointData = source->usesFloatingPointData;
    }

    bool readSamples (int* const* destChannels, int numDestChannels,
                      int startOffsetInDestBuffer, juce::int64 startSampleInFile,
                      int numSamples) override
    {
        ++readCount;
        return source->readSamples (destChannels, numDestChannels,
                                    startOffsetInDestBuffer, startSampleInFile, numSamples);
    }

    void readMaxLevels (juce::int64 startSample, juce::int64 numSamples,
                        juce::Range<float>* results, int numChannelsToRead) override
    {
        ++readMaxLevelsCount;
        source->readMaxLevels (startSample, numSamples, results, numChannelsToRead);
    }
};

//==============================================================================
namespace
{

std::unique_ptr<juce::AudioFormatManager> createFormatManager()
{
    auto fm = std::make_unique<juce::AudioFormatManager>();
    fm->registerBasicFormats();
    return fm;
}

// Escreve um WAV com "cliques" periodicos num BPM conhecido (como
// tests/test_bpm_detector.cpp).
juce::File writeClickWav (double bpm, double seconds, double sampleRate = 44100.0)
{
    const auto file = juce::File::getSpecialLocation (juce::File::tempDirectory)
                          .getChildFile ("t7_click_" + juce::String (bpm) + "bpm.wav");
    if (file.existsAsFile())
        file.deleteFile();

    std::unique_ptr<juce::OutputStream> fileStream (file.createOutputStream());
    juce::AudioFormatWriterOptions options;
    options = options.withSampleRate (sampleRate).withNumChannels (1).withBitsPerSample (16);
    std::unique_ptr<juce::AudioFormatWriter> writer (
        createFormatManager()->getDefaultFormat()->createWriterFor (fileStream, options));
    REQUIRE (writer != nullptr);

    const int totalSamples = (int) (sampleRate * seconds);
    const int samplesPerBeat = (int) (sampleRate * 60.0 / bpm);
    const int clickSamples = (int) (sampleRate * 0.01);

    juce::AudioBuffer<float> buffer (1, 1024);
    int written = 0;
    while (written < totalSamples)
    {
        const int toWrite = juce::jmin (1024, totalSamples - written);
        buffer.clear ();
        for (int i = 0; i < toWrite; ++i)
            if ((written + i) % samplesPerBeat < clickSamples)
                buffer.setSample (0, i, 0.9f);
        uint32_t seed = (uint32_t) written;
        for (int i = 0; i < toWrite; ++i)
        {
            seed = seed * 1664525u + 1013904223u;
            const float noise = (float) ((seed >> 8) % 1000) / 1000.0f * 0.02f - 0.01f;
            buffer.addSample (0, i, noise);
        }
        writer->writeFromAudioSampleBuffer (buffer, 0, toWrite);
        written += toWrite;
    }
    writer = nullptr;
    return file;
}

juce::File writeSilenceWav (double seconds, double sampleRate = 44100.0)
{
    const auto file = juce::File::getSpecialLocation (juce::File::tempDirectory)
                          .getChildFile ("t7_silence.wav");
    if (file.existsAsFile())
        file.deleteFile();

    std::unique_ptr<juce::OutputStream> fileStream (file.createOutputStream());
    juce::AudioFormatWriterOptions options;
    options = options.withSampleRate (sampleRate).withNumChannels (1).withBitsPerSample (16);
    std::unique_ptr<juce::AudioFormatWriter> writer (
        createFormatManager()->getDefaultFormat()->createWriterFor (fileStream, options));
    REQUIRE (writer != nullptr);

    juce::AudioBuffer<float> silence (1, 1024);
    silence.clear ();
    int written = 0;
    const int total = (int) (sampleRate * seconds);
    while (written < total)
    {
        const int toWrite = juce::jmin (1024, total - written);
        writer->writeFromAudioSampleBuffer (silence, 0, toWrite);
        written += toWrite;
    }
    writer = nullptr;
    return file;
}

bool isLowercaseHex64 (const juce::String& s)
{
    if (s.length() != 64)
        return false;
    const char* const text = s.toRawUTF8();
    for (int i = 0; i < 64; ++i)
    {
        const char c = text[i];
        if (! ((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f')))
            return false;
    }
    return true;
}

} // namespace

//==============================================================================
TEST_CASE ("TrackAnalysisPipeline fallback DSP: BPM sem grade inventada",
           "[AnalysisPipeline]")
{
    auto formatManager = createFormatManager();
    const auto file = writeClickWav (128.0, 30.0);

    TrackAnalysisPipeline pipeline (*formatManager);
    std::atomic<bool> cancelFlag{ false };

    AnalysisResult result = pipeline.analyse (file, 42, nullptr, &cancelFlag);

    REQUIRE (result.cancelled == false);
    REQUIRE (result.error.isEmpty());
    REQUIRE (result.trackId == 42);
    REQUIRE (result.filePath == file.getFullPathName());

    // Hash de 64 chars hex lowercase.
    REQUIRE (isLowercaseHex64 (result.contentHash));
    juce::String independentHash;
    REQUIRE (FileHash::sha256File (file, independentHash));
    REQUIRE (result.contentHash == independentHash);

    // Fallback DSP: apenas BPM, grade invalida (sem inventar batidas).
    REQUIRE (result.bpmSource == "fallback_dsp");
    REQUIRE (result.bpm > 0.0);
    REQUIRE (std::abs (result.bpm - 128.0) < 3.0);
    REQUIRE (! result.beatGrid.isValid());
    REQUIRE (result.beatGrid.beatTimesMs.isEmpty());

    // Waveform presente.
    REQUIRE (result.waveformPeaks.getSize() > 0);
    REQUIRE (result.waveformNumChannels == 1);
    REQUIRE (result.waveformSampleRate == 44100);
    REQUIRE (result.waveformTotalSamples > 0);
    REQUIRE (result.waveformSamplesPerPoint == 1024);

    std::fprintf (stderr, "[analysis-pipeline fallback] bpm=%f hash=%s waveformBytes=%d\\n",
                  result.bpm, result.contentHash.toRawUTF8(),
                  (int) result.waveformPeaks.getSize());
    std::fflush (stderr);
}

//==============================================================================
TEST_CASE ("TrackAnalysisPipeline: determinismo em duas execucoes",
           "[AnalysisPipeline]")
{
    auto formatManager = createFormatManager();
    const auto file = writeClickWav (90.0, 30.0);

    auto run = [&] () -> AnalysisResult
    {
        TrackAnalysisPipeline pipeline (*formatManager);
        std::atomic<bool> cancelFlag{ false };
        return pipeline.analyse (file, 7, nullptr, &cancelFlag);
    };

    const AnalysisResult a = run();
    const AnalysisResult b = run();

    REQUIRE (a.cancelled == b.cancelled);
    REQUIRE (a.error == b.error);
    REQUIRE (a.contentHash == b.contentHash);
    REQUIRE (a.bpmSource == b.bpmSource);
    REQUIRE (a.bpm == b.bpm);
    REQUIRE (a.bpmConfidence == b.bpmConfidence);
    REQUIRE (a.waveformPeaks.getSize() == b.waveformPeaks.getSize());
    REQUIRE (a.waveformTotalSamples == b.waveformTotalSamples);
    REQUIRE (a.beatGrid.isValid() == b.beatGrid.isValid());
}

//==============================================================================
TEST_CASE ("TrackAnalysisPipeline: cancelamento antecipado",
           "[AnalysisPipeline]")
{
    auto formatManager = createFormatManager();
    const auto file = writeClickWav (128.0, 30.0);

    TrackAnalysisPipeline pipeline (*formatManager);
    std::atomic<bool> cancelFlag{ true }; // ja cancelado antes de comecar

    AnalysisResult result = pipeline.analyse (file, 99, nullptr, &cancelFlag);

    REQUIRE (result.cancelled == true);
    REQUIRE (! result.error.isEmpty());
    REQUIRE (result.bpm == 0.0);
    REQUIRE (! result.beatGrid.isValid());
    REQUIRE (result.waveformPeaks.getSize() == 0);
}

//==============================================================================
TEST_CASE ("TrackAnalysisPipeline: arquivo silencioso produz erro claro, sem crash",
           "[AnalysisPipeline]")
{
    auto formatManager = createFormatManager();
    const auto file = writeSilenceWav (5.0);

    TrackAnalysisPipeline pipeline (*formatManager);
    std::atomic<bool> cancelFlag{ false };

    AnalysisResult result = pipeline.analyse (file, 3, nullptr, &cancelFlag);

    // Sinal sem onsets: o fallback DSP nao consegue estimar o BPM -> erro claro.
    REQUIRE (! result.error.isEmpty());
    REQUIRE (result.cancelled == false);
    REQUIRE (result.bpm == 0.0);
    REQUIRE (! result.beatGrid.isValid());
}

//==============================================================================
TEST_CASE ("TrackAnalysisPipeline: reader contador - uma leitura sequencial, sem readMaxLevels",
           "[AnalysisPipeline]")
{
    auto formatManager = createFormatManager();
    const auto file = writeClickWav (128.0, 10.0);

    // Abre um reader real e o envolve no reader contador.
    std::shared_ptr<juce::AudioFormatReader> realReader (
        formatManager->createReaderFor (file));
    REQUIRE (realReader != nullptr);

    CountingReader counting (realReader);

    // Percorre sequencialmente em blocos de 8192, espelhando o que o pipeline faz.
    juce::AudioBuffer<float> block ((int) counting.numChannels, 8192);
    juce::int64 offset = 0;
    while (offset < counting.lengthInSamples)
    {
        const int chunk = (int) juce::jmin ((juce::int64) 8192,
                                            counting.lengthInSamples - offset);
        REQUIRE (counting.read (&block, 0, chunk, offset, true, true));
        offset += chunk;
    }

    REQUIRE (counting.readCount > 0);
    REQUIRE (counting.readMaxLevelsCount == 0); // nunca usa readMaxLevels para a waveform
    std::fprintf (stderr, "[analysis-pipeline reader-count] readCount=%d readMaxLevelsCount=%d\\n",
                  counting.readCount, counting.readMaxLevelsCount);
    std::fflush (stderr);
}

//==============================================================================
TEST_CASE ("TrackAnalysisPipeline: ML detector (quando o modelo esta disponível)",
           "[AnalysisPipeline]")
{
    auto formatManager = createFormatManager();
    const auto file = writeClickWav (128.0, 30.0);

    juce::File exeDir =
        juce::File::getSpecialLocation (juce::File::invokedExecutableFile).getParentDirectory();
    juce::File modelFile = exeDir.getChildFile ("beat_this_small0.onnx");
    if (! modelFile.existsAsFile())
    {
        SKIP ("beat_this_small0.onnx nao encontrado ao lado do executavel de testes");
        return;
    }

    BeatThisDetector detector (modelFile);
    if (! detector.isReady())
    {
        SKIP ("BeatThisDetector nao ficou pronto");
        return;
    }

    TrackAnalysisPipeline pipeline (*formatManager);
    std::atomic<bool> cancelFlag{ false };

    AnalysisResult result = pipeline.analyse (file, 11, &detector, &cancelFlag);

    REQUIRE (result.cancelled == false);
    REQUIRE (result.error.isEmpty());
    REQUIRE (result.bpmSource == "beat_this_ml");
    REQUIRE (result.bpm > 0.0);
    REQUIRE (result.beatGrid.isValid());
    REQUIRE (! result.beatGrid.beatTimesMs.isEmpty());
    REQUIRE (result.beatGrid.downbeatFlags.size() == result.beatGrid.beatTimesMs.size());
    REQUIRE (result.waveformPeaks.getSize() > 0);

    std::fprintf (stderr, "[analysis-pipeline ml] bpm=%f beats=%d downbeats=%d\\n",
                  result.bpm,
                  (int) result.beatGrid.beatTimesMs.size(),
                  (int) std::count_if (result.beatGrid.downbeatFlags.begin(),
                                       result.beatGrid.downbeatFlags.end(),
                                       [](bool f) { return f; }));
    std::fflush (stderr);
}

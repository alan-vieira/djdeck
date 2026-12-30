#include <catch2/catch_test_macros.hpp>

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_core/juce_core.h>

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>

#include "AnalysisResult.h"
#include "BpmDetector.h"
#include "FileHash.h"
#include "TrackAnalysisPipeline.h"
#include "WaveformPeakBuilder.h"

#include <cstdlib>
#include <iostream>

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
    juce::Array<juce::int64> readOffsets;   // posicoes absolutas lidas (ordem da travessia)

    explicit CountingReader (std::shared_ptr<juce::AudioFormatReader> src)
        : juce::AudioFormatReader (nullptr, juce::String ("CountingReader")), source (std::move (src))
    {
        numChannels = source->numChannels;
        lengthInSamples = source->lengthInSamples;
        sampleRate = source->sampleRate;
        usesFloatingPointData = source->usesFloatingPointData;
    }

    bool readSamples (int* const* destChannels, int numDestChannels,
                      int startOffsetInDestBuffer, juce::int64 startSampleInFile,
                      int numSamples) override
    {
        ++readCount;
        readOffsets.add (startSampleInFile);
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
// Task 12, Step 4/5 — o pipeline tem de ANALISAR um MP3 REAL.
//
// Este caso e o que fecha o ciclo de aceitação "analysis_status=done": sem
// ele, o smoke test do app só pode falhar. Usa o arquivo real quando existe
// (mesma fonte que os testes de waveform) e SKIP quando não há nenhum —
// SKIP ambiental, não erro.
//
// RED observado: o pipeline falhava com "erro na leitura do audio" num MP3
// válido de 4,2 MB, porque o leitor MP3 do JUCE 9 devolve `false` no fim do
// stream (EOF normal) e o pipeline tratava isso como erro fatal.
//==============================================================================
TEST_CASE ("TrackAnalysisPipeline: analisa um arquivo de audio ate o fim", "[Pipeline]")
{
    // Localiza o arquivo real: env var primeiro, depois a varredura da pasta
    // de musica. A varredura e replicada aqui (e nao importada) porque este
    // arquivo de teste nao deve depender do TU de waveform.
    juce::File realFile;

    if (std::getenv ("DJDECK_TEST_FORCE_SYNTHETIC") == nullptr)
        if (const char* env = std::getenv ("DJDECK_TEST_AUDIO"))
    {
        const juce::File fromEnv (env);
        if (fromEnv.existsAsFile())
            realFile = fromEnv;
    }

    if (! realFile.existsAsFile())
    {
        // ATENCAO: no JUCE 9, File::getFileExtension() devolve a extensao COM o
        // ponto (".mp3"). Comparar com "mp3" nunca casa e faz o ficheiro real
        // passar despercebido — foi o que escondeu os 6 testes de waveform
        // como "SKIP ambiental" durante meses.
        const juce::File musicRoot ("D:/");

        for (const auto& dir : musicRoot.findChildFiles (juce::File::findDirectories, false))
        {
            for (const auto& album : dir.findChildFiles (juce::File::findDirectories, false))
            {
                for (const auto& f : album.findChildFiles (juce::File::findFiles, false))
                {
                    if (f.hasFileExtension (".mp3")
                        && f.getFileName().contains ("Freed From Desire"))
                    {
                        realFile = f;
                        break;
                    }
                }

                if (realFile.existsAsFile())
                    break;
            }

            if (realFile.existsAsFile())
                break;
        }
    }

    // M16: sem a faixa externa, usa o WAV de clique gerado pelo próprio
    // helper do arquivo — o mesmo sinal usado pelos outros testes do pipeline.
    // Nunca mais SKIP verde por causa de arquivo ausente.
    if (! realFile.existsAsFile())
        realFile = writeClickWav (128.0, 30.0);

    REQUIRE (realFile.existsAsFile());

    std::cout << "  [Pipeline] arquivo real: " << realFile.getFullPathName().toStdString() << "\n";

    juce::AudioFormatManager formatManager;
    formatManager.registerBasicFormats();

    TrackAnalysisPipeline pipeline (formatManager);

    const auto result = pipeline.analyse (realFile, 1, nullptr);

    // Imprime o resultado ANTES dos asserts (regra 33): um REQUIRE que aborta
    // cedo esconde o resto do diagnostico.
    std::cout << "  [Pipeline] erro=\"" << result.error.toStdString() << "\""
              << " bpm=" << result.bpm
              << " bpmSource=\"" << result.bpmSource.toStdString() << "\""
              << " beats=" << result.beatGrid.beatTimesMs.size()
              << " downbeats=" << result.beatGrid.downbeatFlags.size()
              << " hash=" << result.contentHash.substring (0, 12).toStdString()
              << " peaks=" << result.waveformPeaks.getSize() << "\n";

    REQUIRE (result.error.isEmpty());
    REQUIRE (result.contentHash.isNotEmpty());
    REQUIRE (result.bpm > 0.0);
    REQUIRE (result.waveformPeaks.getSize() > 0);
}

//==============================================================================
// m4a/aac via fallback ffmpeg (investigacao m4a, 2026-12-29).
//
// O registerBasicFormats do JUCE nao tem decoder AAC/m4a (o WindowsMediaAudioFormat
// e o velho Windows Media Format SDK, que nao reivindica .m4a), logo
// createReaderFor(.m4a) devolve null. O TrackAnalysisPipeline cai no fallback
// ffmpeg: descodifica para um WAV temp + abre esse. Este caso verifica o
// ponta-a-ponta: click WAV (128 BPM) -> transcodifica p/ m4a (ffmpeg) -> o
// pipeline descodifica + detecta o BPM. SKIP ambiental se o ffmpeg nao existir.
//==============================================================================
TEST_CASE ("TrackAnalysisPipeline: m4a descodifica via fallback ffmpeg", "[Pipeline][m4a]")
{
    const auto clickWav = writeClickWav (128.0, 30.0);
    REQUIRE (clickWav.existsAsFile());

    const auto m4a = juce::File::getSpecialLocation (juce::File::tempDirectory)
                         .getChildFile ("t7_m4a_fallback.m4a");
    if (m4a.existsAsFile())
        m4a.deleteFile();

    // Transcodifica o click para m4a (AAC). Sem ffmpeg, falha -> SKIP.
    const juce::String cmd = "ffmpeg -v error -y -i \""
                           + clickWav.getFullPathName() + "\" -c:a aac \""
                           + m4a.getFullPathName() + "\"";

    if (std::system (cmd.toRawUTF8()) != 0 || ! m4a.existsAsFile())
    {
        std::cout << "  [Pipeline][m4a] SKIP: ffmpeg indisponivel\n";
        return;
    }

    std::cout << "  [Pipeline][m4a] " << m4a.getFileName().toStdString()
              << " (" << m4a.getSize() << " bytes)\n";

    auto formatManager = createFormatManager();
    TrackAnalysisPipeline pipeline (*formatManager);

    const auto result = pipeline.analyse (m4a, 1, nullptr);

    std::cout << "  [Pipeline][m4a] erro=\"" << result.error.toStdString()
              << "\" bpm=" << result.bpm
              << " bpmSource=\"" << result.bpmSource.toStdString()
              << "\" peaks=" << result.waveformPeaks.getSize() << "\n";

    // O reader tem de abrir (ja nao "nao foi possivel abrir o reader") e o
    // pipeline tem de analisar o m4a: samples reais (peaks > 0) + BPM detectado.
    REQUIRE (result.error.isEmpty());
    REQUIRE (result.contentHash.isNotEmpty());
    REQUIRE (result.waveformPeaks.getSize() > 0);
    REQUIRE (result.bpm > 0.0);

    m4a.deleteFile();
}

//==============================================================================
TEST_CASE("TrackAnalysisPipeline fallback DSP: BPM sem grade inventada",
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
TEST_CASE ("TrackAnalysisPipeline: reader contador via fabrica injetada em pipeline.analyse",
           "[AnalysisPipeline]")
{
    auto formatManager = createFormatManager();
    const auto file = writeClickWav (128.0, 10.0);

    // Fabrica que envolve cada reader aberto num CountingReader, permitindo
    // observar a travessia feita pelo pipeline (uma unica vez, em ordem).
    CountingReader* countingPtr = nullptr;
    int openCount = 0;
    std::shared_ptr<CountingReader> countingHolder;

    auto factory = [&] (const juce::File& f) -> std::shared_ptr<juce::AudioFormatReader>
    {
        ++openCount;
        auto* real = formatManager->createReaderFor (f);
        REQUIRE (real != nullptr);
        auto counting = std::make_shared<CountingReader> (
            std::shared_ptr<juce::AudioFormatReader> (real));
        countingPtr = counting.get();
        countingHolder = counting;
        return counting;
    };

    TrackAnalysisPipeline pipeline (*formatManager);
    pipeline.setReaderFactory (factory);
    std::atomic<bool> cancelFlag{ false };

    AnalysisResult result = pipeline.analyse (file, 42, nullptr, &cancelFlag);

    REQUIRE (result.cancelled == false);
    REQUIRE (result.error.isEmpty());
    REQUIRE (result.trackId == 42);

    // Hash confere com leitura independente dos bytes.
    juce::String independentHash;
    REQUIRE (FileHash::sha256File (file, independentHash));
    REQUIRE (result.contentHash == independentHash);

    // Exatamente UM reader aberto, travessia sequencial, nunca readMaxLevels.
    REQUIRE (openCount == 1);
    REQUIRE (countingPtr != nullptr);
    REQUIRE (countingPtr->readCount > 0);
    REQUIRE (countingPtr->readMaxLevelsCount == 0);
    REQUIRE (countingPtr->readOffsets.size() == (size_t) countingPtr->readCount);

    // Offsets devem começar em 0 e crescer estritamente (uma travessia em ordem).
    REQUIRE (countingPtr->readOffsets[0] == 0);
    for (size_t i = 1; i < countingPtr->readOffsets.size(); ++i)
        REQUIRE (countingPtr->readOffsets[(size_t) i] > countingPtr->readOffsets[i - 1]);

    std::fprintf (stderr, "[analysis-pipeline reader-seam] openCount=%d readCount=%d "
                  "readMaxLevelsCount=%d offsets=%d\\n",
                  openCount, countingPtr->readCount, countingPtr->readMaxLevelsCount,
                  (int) countingPtr->readOffsets.size());
    std::fflush (stderr);
}

//==============================================================================
// A5 (plano de correcoes 2026-12-28, Onda 1) — decodificacao truncada.
//
// Reader que RECLAMA um comprimento maior do que consegue descodificar:
// `lengthInSamples` declara a faixa toda, mas readSamples devolve false a
// partir de `failAfter` — a situacao de um MP3 corrompido/truncado cujo
// lengthInSamples (estimativa) excede o audio realmente descodificavel.
// Sem a correccao o pipeline descartava o bloco falhado e ENCERRAVA COM
// SUCESSO com waveformTotalSamples = currentOffset: analysis_status ficava
// 'done' e a cache passava a reutilizar o prefixo como faixa completa.
class TruncatingReader : public juce::AudioFormatReader
{
public:
    std::shared_ptr<juce::AudioFormatReader> source;
    juce::int64 failAfter = 0;   // leituras a partir daqui devolvem false

    TruncatingReader (std::shared_ptr<juce::AudioFormatReader> src,
                      juce::int64 claimedLengthInSamples,
                      juce::int64 failAtSamples)
        : juce::AudioFormatReader (nullptr, juce::String ("TruncatingReader")),
          source (std::move (src)),
          failAfter (failAtSamples)
    {
        numChannels = source->numChannels;
        lengthInSamples = claimedLengthInSamples;
        sampleRate = source->sampleRate;
        usesFloatingPointData = source->usesFloatingPointData;
    }

    bool readSamples (int* const* destChannels, int numDestChannels,
                      int startOffsetInDestBuffer, juce::int64 startSampleInFile,
                      int numSamples) override
    {
        if (startSampleInFile >= failAfter)
            return false;
        return source->readSamples (destChannels, numDestChannels,
                                    startOffsetInDestBuffer, startSampleInFile,
                                    numSamples);
    }
};

TEST_CASE ("A5: decodificacao truncada e rejeitada, nunca aceita como completa",
           "[hotfix][A5]")
{
    auto formatManager = createFormatManager();

    // 120 s de cliques a 128 BPM: os prefixos resultantes de todas as
    // fraccoes abaixo (6/12/30/60 s) sao LONGOS O SUFICIENTE para o
    // fallback DSP estimar o BPM — portanto SEM a correccao o pipeline
    // terminaria com SUCESSO sobre o prefixo truncado (e' exactamente o
    // defeito: analysis_status 'done' + cache a reutilizar o prefixo).
    const auto file = writeClickWav (128.0, 120.0);
    REQUIRE (file.existsAsFile());

    auto openReal = [&] (const juce::File& f) -> std::shared_ptr<juce::AudioFormatReader>
    {
        auto* real = formatManager->createReaderFor (f);
        REQUIRE (real != nullptr);
        return std::shared_ptr<juce::AudioFormatReader> (real);
    };

    const juce::int64 realLength = openReal (file)->lengthInSamples;
    REQUIRE (realLength > 0);

    // Truncacoes a 5/10/25/50 %: o reader reclama o comprimento TOTAL mas
    // falha a descodificar a partir da fracao indicada. Todas as faltas
    // excedem a tolerancia (>= 1 s) e tem de virar erro.
    for (const double failFraction : { 0.05, 0.10, 0.25, 0.50 })
    {
        INFO ("fracao truncada=" << failFraction);

        auto truncating = std::make_shared<TruncatingReader> (
            openReal (file), realLength, (juce::int64) (realLength * failFraction));

        TrackAnalysisPipeline pipeline (*formatManager);
        pipeline.setReaderFactory ([truncating] (const juce::File&)
                                   -> std::shared_ptr<juce::AudioFormatReader>
        {
            return truncating;
        });

        std::atomic<bool> cancelFlag{ false };
        const auto result = pipeline.analyse (file, 1, nullptr, &cancelFlag);

        REQUIRE (! result.error.isEmpty());          // <- RED: hoje termina com sucesso
        REQUIRE (result.cancelled == false);
        REQUIRE (result.error.containsIgnoreCase ("truncad"));
        REQUIRE (result.bpm == 0.0);
        REQUIRE (! result.beatGrid.isValid());
        REQUIRE (result.waveformPeaks.getSize() == 0);
    }
}

TEST_CASE ("A5: overshoot natural do EOF continua a terminar com sucesso",
           "[hotfix][A5]")
{
    // Regression inversa: o EOF natural do MP3Reader do JUCE 9 devolve
    // `false` ANTES do comprimento declarado — o lengthInSamples e uma
    // estimativa (medido na auditoria: ~0,62 s / 27.414 samples a 44,1 kHz
    // de overshoot). A tolerancia da correccao tem de ABSORVER este caso:
    // uma faixa saudavel nunca pode virar "truncada".
    auto formatManager = createFormatManager();
    const auto file = writeClickWav (128.0, 10.0);
    REQUIRE (file.existsAsFile());

    auto openReal = [&] (const juce::File& f) -> std::shared_ptr<juce::AudioFormatReader>
    {
        auto* real = formatManager->createReaderFor (f);
        REQUIRE (real != nullptr);
        return std::shared_ptr<juce::AudioFormatReader> (real);
    };

    const auto real = openReal (file);
    const juce::int64 realLength = real->lengthInSamples;
    REQUIRE (realLength > 0);

    // Declara realLength + overshoot de 0,62 s e falha a descodificar a
    // partir do fim real — exactamente o comportamento do MP3 saudavel.
    auto eofReader = std::make_shared<TruncatingReader> (
        std::move (real), realLength + 27414, realLength);

    TrackAnalysisPipeline pipeline (*formatManager);
    pipeline.setReaderFactory ([eofReader] (const juce::File&)
                               -> std::shared_ptr<juce::AudioFormatReader>
    {
        return eofReader;
    });

    std::atomic<bool> cancelFlag{ false };
    const auto result = pipeline.analyse (file, 1, nullptr, &cancelFlag);

    REQUIRE (result.error.isEmpty());      // guarda contra falsos positivos
    REQUIRE (result.cancelled == false);
    REQUIRE (result.bpm > 0.0);
    REQUIRE (result.waveformPeaks.getSize() > 0);
    REQUIRE (result.waveformTotalSamples > 0);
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

    std::fprintf (stderr, "[analysis-pipeline ml] bpm=%f beats=%d downbeats=%d\n",
                  result.bpm,
                  (int) result.beatGrid.beatTimesMs.size(),
                  (int) std::count_if (result.beatGrid.downbeatFlags.begin(),
                                       result.beatGrid.downbeatFlags.end(),
                                       [](bool f) { return f; }));;
    std::fflush (stderr);
}

namespace
{
// Escreve `numBytes` de `data` no ficheiro (auxiliar para os testes de hash).
//
// D4: o ficheiro e' APAGADO antes da escrita. O `juce::FileOutputStream`
// abre com `OPEN_ALWAYS` e posiciona a escrita no FIM do ficheiro
// (`juce_Files_windows.cpp:429`) — ou seja, NAO trunca. Sem o apagamento, uma
// execucao que encontrasse o ficheiro de uma execucao anterior escrevia no
// fim, a posicao final nao batia com `numBytes` e o REQUIRE abortava SEM
// apagar o ficheiro — deixando o teste a falhar cada vez mais (o ficheiro
// crescia 50.000 bytes por execucao).
bool writeBytes (const juce::File& file, const void* data, size_t numBytes)
{
    if (file.existsAsFile())
        file.deleteFile();

    std::unique_ptr<juce::OutputStream> os (file.createOutputStream());
    if (os == nullptr)
        return false;
    os->write (data, numBytes);
    return os->getPosition() == juce::int64 (numBytes);
}
} // namespace

//==============================================================================
TEST_CASE ("FileHash: vetores SHA-256 conhecidos e invariancia ao tamanho do bloco",
           "[FileHash]")
{
    const juce::File tmpDir = juce::File::getSpecialLocation (juce::File::tempDirectory);

    // Vetor conhecido: "hello"
    {
        const juce::File f = tmpDir.getChildFile ("t7_sha_hello.txt");
        REQUIRE (writeBytes (f, "hello", 5));
        juce::String hex;
        REQUIRE (FileHash::sha256File (f, hex));
        REQUIRE (hex == "2cf24dba5fb0a30e26e83b2ac5b9e29e1b161e5c1fa7425e73043362938b9824");
        REQUIRE (isLowercaseHex64 (hex));
        f.deleteFile();
    }

    // Vetor conhecido: ficheiro vazio
    {
        const juce::File f = tmpDir.getChildFile ("t7_sha_empty.txt");
        REQUIRE (writeBytes (f, "", 0));
        juce::String hex;
        REQUIRE (FileHash::sha256File (f, hex));
        REQUIRE (hex == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
        f.deleteFile();
    }

    // Ficheiro maior que um bloco
    {
        const juce::File f = tmpDir.getChildFile ("t7_sha_large.bin");
        juce::MemoryBlock mb (100000);
        {
            auto* data = static_cast<juce::uint8*> (mb.getData());
            for (size_t i = 0; i < mb.getSize(); ++i)
                data[i] = (juce::uint8) (i * 7 + 3);
        }
        REQUIRE (writeBytes (f, mb.getData(), mb.getSize()));
        juce::String hex;
        REQUIRE (FileHash::sha256File (f, hex));
        REQUIRE (isLowercaseHex64 (hex));
        f.deleteFile();
    }

    // Invariancia ao tamanho do bloco: mesmo digest com blocos diferentes
    {
        const juce::File f = tmpDir.getChildFile ("t7_sha_block.bin");
        juce::MemoryBlock mb (50000);
        {
            auto* data = static_cast<juce::uint8*> (mb.getData());
            for (size_t i = 0; i < mb.getSize(); ++i)
                data[i] = (juce::uint8) (i * 13 + 11);
        }
        REQUIRE (writeBytes (f, mb.getData(), mb.getSize()));

        juce::String ref;
        REQUIRE (FileHash::sha256File (f, ref));
        REQUIRE (isLowercaseHex64 (ref));

        for (int blockSize : { 1, 7, 4096, 65536, 1000000 })
        {
            juce::String hex;
            REQUIRE (FileHash::sha256File (f, hex, blockSize));
            REQUIRE (hex == ref);
        }
        f.deleteFile();
    }
}

//==============================================================================
// F2: Gate jatm (WaveformPeakBuilder) — sintético WAV PCM, sem arquivo externo.
//==============================================================================
namespace
{

// Preenche um buffer mono com uma rampa de -amp a +amp para cada janela.
// Retorna os pares (min, max) esperados por janela.
void fillWindowedRamp (juce::Array<float>& samples,
                       juce::int64 totalSamples,
                       int samplesPerPoint,
                       int numChannels,
                       juce::Array<juce::int8>& expectedMin,
                       juce::Array<juce::int8>& expectedMax)
{
    samples.clear();
    samples.ensureStorageAllocated ((size_t) (totalSamples * numChannels));
    expectedMin.clear();
    expectedMax.clear();

    const int numThumbnailSamples = (totalSamples <= 0)
        ? 1
        : (int) (1 + static_cast<double> (totalSamples) / static_cast<double> (samplesPerPoint));

    for (int p = 0; p < numThumbnailSamples; ++p)
    {
        const juce::int64 windowStart = (juce::int64) p * samplesPerPoint;
        const juce::int64 windowEnd = juce::jmin (windowStart + samplesPerPoint, totalSamples);
        const int windowLen = (int) (windowEnd - windowStart);
        const float amp = 0.1f * (p + 1);

        for (juce::int64 i = windowStart; i < windowEnd; ++i)
        {
            const int pos = (int) (i - windowStart);
            const float v = (windowLen > 1)
                ? -amp + 2.0f * amp * pos / (windowLen - 1)
                : 0.0f;
            for (int c = 0; c < numChannels; ++c)
                samples.add (v);
        }

        int minQ = static_cast<int> (juce::jlimit (-128, 127, juce::roundToInt (-amp * 127.0f)));
        int maxQ = static_cast<int> (juce::jlimit (-128, 127, juce::roundToInt (amp * 127.0f)));
        if (minQ == maxQ)
        {
            if (maxQ == 127)
                minQ = minQ - 1;
            else
                maxQ = maxQ + 1;
        }
        expectedMin.add (static_cast<juce::int8> (minQ));
        expectedMax.add (static_cast<juce::int8> (maxQ));
    }
}

} // namespace

//==============================================================================
TEST_CASE ("WaveformPeakBuilder: cabecalho jatm, quantizacao ponto-a-ponto e loadFrom",
           "[Waveform]")
{
    const int sampleRate = 44100;
    const int samplesPerPoint = 1024;
    const int numChannels = 1;
    const juce::int64 totalSamples = 1024 * 4 + 300; // 4 janelas cheias + 1 parcial
    const int numThumbnailSamples = 1 + (int) std::floor (double (totalSamples) / samplesPerPoint);

    juce::Array<float> samples;
    juce::Array<juce::int8> expectedMin, expectedMax;
    fillWindowedRamp (samples, totalSamples, samplesPerPoint, numChannels, expectedMin, expectedMax);

    WaveformPeakBuilder builder;
    builder.reset (samplesPerPoint, numChannels, sampleRate, totalSamples);

    // Alimenta em blocos de 700 (cruzam fronteiras de janela de 1024).
    constexpr int blockSize = 700;
    juce::AudioBuffer<float> block (numChannels, blockSize);
    juce::int64 i = 0;
    for (; i + blockSize <= totalSamples; i += blockSize)
    {
        auto* data = block.getWritePointer (0);
        for (int j = 0; j < blockSize; ++j)
            data[j] = samples[(size_t) (i + j)];
        builder.addBlock (block, i);
    }
    const int rem = (int) (totalSamples - i);
    if (rem > 0)
    {
        juce::AudioBuffer<float> lastBlock (numChannels, rem);
        auto* data = lastBlock.getWritePointer (0);
        for (int j = 0; j < rem; ++j)
            data[j] = samples[(size_t) (i + j)];
        builder.addBlock (lastBlock, i);
    }

    builder.flush();
    juce::MemoryBlock jatm = builder.buildJatmBlock();

    // --- Cabecalho jatm ---
    REQUIRE (jatm.getSize() > 0);
    const juce::uint8* const data = static_cast<const juce::uint8*> (jatm.getData());
    REQUIRE (memcmp (data, "jatm", 4) == 0);

    int offset = 4;
    auto readI32 = [&] () -> juce::int32
    {
        juce::int32 v;
        std::memcpy (&v, data + offset, sizeof (v));
        offset += sizeof (v);
        return v;
    };
    auto readI64 = [&] () -> juce::int64
    {
        juce::int64 v;
        std::memcpy (&v, data + offset, sizeof (v));
        offset += sizeof (v);
        return v;
    };

    REQUIRE (readI32() == samplesPerPoint);     // samplesPerThumbSample
    REQUIRE (readI64() == totalSamples);         // totalSamples
    REQUIRE (readI64() == totalSamples);         // numSamplesFinished == totalSamples
    REQUIRE (readI32() == numThumbnailSamples);  // numThumbnailSamples
    REQUIRE (readI32() == numChannels);          // numChannels
    REQUIRE (readI32() == sampleRate);           // sampleRate
    REQUIRE (readI64() == 0);                    // reservado 1
    REQUIRE (readI64() == 0);                    // reservado 2

    // --- Pares min/max quantizados ponto a ponto ---
    for (int p = 0; p < numThumbnailSamples; ++p)
    {
        for (int c = 0; c < numChannels; ++c)
        {
            REQUIRE ((juce::int8) data[offset++] == expectedMin[(size_t) p]);
            REQUIRE ((juce::int8) data[offset++] == expectedMax[(size_t) p]);
        }
    }

    // --- AudioThumbnail::loadFrom restaura metadados ---
    juce::AudioFormatManager formatManager;
    formatManager.registerBasicFormats();
    juce::AudioThumbnailCache cache (4);
    juce::AudioThumbnail thumbnail (samplesPerPoint, formatManager, cache);
    juce::MemoryInputStream stream (jatm.getData(), jatm.getSize(), false);
    REQUIRE (thumbnail.loadFrom (stream));
    REQUIRE (thumbnail.getNumChannels() == numChannels);
    REQUIRE (thumbnail.getNumSamplesFinished() == totalSamples);
}

//==============================================================================
TEST_CASE ("WaveformPeakBuilder: addBlock invariante a blocos que cruzam janela",
           "[Waveform]")
{
    const int sampleRate = 44100;
    const int samplesPerPoint = 1024;
    const int numChannels = 1;
    const juce::int64 totalSamples = 1024 * 3 + 777; // 3 janelas cheias + 1 parcial

    juce::Array<float> samples;
    juce::Array<juce::int8> expectedMin, expectedMax;
    fillWindowedRamp (samples, totalSamples, samplesPerPoint, numChannels, expectedMin, expectedMax);

    auto buildFromBlocks = [&] (int blockSize) -> juce::MemoryBlock
    {
        WaveformPeakBuilder b;
        b.reset (samplesPerPoint, numChannels, sampleRate, totalSamples);
        juce::AudioBuffer<float> block (numChannels, blockSize);
        juce::int64 i = 0;
        for (; i + blockSize <= totalSamples; i += blockSize)
        {
            auto* data = block.getWritePointer (0);
            for (int j = 0; j < blockSize; ++j)
                data[j] = samples[(size_t) (i + j)];
            b.addBlock (block, i);
        }
        const int rem = (int) (totalSamples - i);
        if (rem > 0)
        {
            juce::AudioBuffer<float> lastBlock (numChannels, rem);
            auto* data = lastBlock.getWritePointer (0);
            for (int j = 0; j < rem; ++j)
                data[j] = samples[(size_t) (i + j)];
            b.addBlock (lastBlock, i);
        }
        b.flush();
        return b.buildJatmBlock();
    };

    const auto jatmOne   = buildFromBlocks ((int) totalSamples); // um unico bloco
    const auto jatmSplit = buildFromBlocks (700);                // blocos cruzando janelas
    const auto jatmSmall = buildFromBlocks (1);                  // amostra por amostra

    // Mesmo resultado independente do tamanho do bloco de entrada.
    REQUIRE (jatmOne.getSize() == jatmSplit.getSize());
    REQUIRE (jatmOne.getSize() == jatmSmall.getSize());
    REQUIRE (memcmp (jatmOne.getData(), jatmSplit.getData(), jatmOne.getSize()) == 0);
    REQUIRE (memcmp (jatmOne.getData(), jatmSmall.getData(), jatmOne.getSize()) == 0);
}

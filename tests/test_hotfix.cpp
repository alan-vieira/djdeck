//==============================================================================
// Testes de regressao dos hotfixes A1 e A2 da auditoria 2026-11-30.
// Escritos ANTES do codigo de producao (RED -> GREEN).
//==============================================================================
#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include "AnalysisVersion.h"
#include "LibraryDatabase.h"
#include "Song.h"
#include "DeckPlayer.h"
#include "CrossfaderComponent.h"
#include "AnalysisService.h"
#include "FileHash.h"

#include <juce_audio_formats/juce_audio_formats.h>
#include <cmath>

using Catch::Approx;

namespace
{
juce::File tempFile (const juce::String& name)
{
    auto f = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile (name);
    if (f.existsAsFile())
        f.deleteFile();
    return f;
}

juce::int64 countTracks (LibraryDatabase& db)
{
    Statement s;
    if (! db.prepare ("SELECT COUNT(*) FROM tracks", s))
        return -1;

    juce::int64 n = -1;
    if (s.step())
        n = s.columnInt64 (0);

    s.reset();
    return n;
}

void addThreeTracks (LibraryDatabase& db)
{
    for (int i = 1; i <= 3; ++i)
    {
        Song song { juce::File ("C:/musicas/hotfix/faixa" + juce::String (i) + ".mp3") };
        song.title = "Faixa " + juce::String (i);
        REQUIRE (db.upsertTrack (song) > 0);
    }
}

// Cria um WAV ESTEREO com sinal IDENTICO nos dois canais.
juce::File writeIdenticalStereoWav()
{
    const double rate = 44100.0;
    const int n = 44100;

    juce::AudioBuffer<float> buffer (2, n);
    for (int i = 0; i < n; ++i)
    {
        const float v = 0.5f * std::sin (2.0 * juce::MathConstants<double>::pi * 440.0 * i / rate);
        buffer.setSample (0, i, v);
        buffer.setSample (1, i, v);
    }

    // `u8` + `fromUTF8`: com o literal cru, o MSVC entregava o nome na
    // codepage do sistema e o ficheiro em disco nascia em mojibake
    // ("djdeck_hotfix_a2_estÃ©reo.wav"). Era inofensivo — mas era um bug
    // real a espreitar, e a guarda de UTF-8 agora apanha-o.
    auto file = tempFile (juce::String::fromUTF8 (u8"djdeck_hotfix_a2_estéreo.wav"));

    juce::WavAudioFormat wav;
    juce::AudioFormatWriterOptions options;
    options = options.withSampleRate (rate).withNumChannels (2).withBitsPerSample (16);

    std::unique_ptr<juce::OutputStream> stream { file.createOutputStream().release() };
    REQUIRE (stream != nullptr);

    auto writer = wav.createWriterFor (stream, options);
    REQUIRE (writer != nullptr);
    REQUIRE (writer->writeFromAudioSampleBuffer (buffer, 0, n));
    writer.reset();

    return file;
}

juce::AudioFormatManager& formatManager()
{
    static juce::AudioFormatManager fm;
    static bool registered = false;
    if (! registered)
    {
        fm.registerBasicFormats();
        registered = true;
    }
    return fm;
}
}

//==============================================================================
// A1 — protecao contra apagar a biblioteca quando a leitura falhou
//==============================================================================
TEST_CASE ("A1: persistencia segura com lista vazia NAO apaga faixas do banco",
           "[hotfix][A1]")
{
    auto file = tempFile ("djdeck_hotfix_a1.sqlite");
    LibraryDatabase db;
    REQUIRE (db.open (file));
    addThreeTracks (db);
    REQUIRE (countTracks (db) == juce::int64 (3));

    // Isto e o que acontece quando loadTracks() falha e `songs` fica vazio.
    // A chamada segura (allowRemovals=false) deve UPSERT o que ha e NAO deletar.
    const juce::Array<Song> listaVazia;
    REQUIRE (db.replaceTracks (listaVazia, false));

    REQUIRE (countTracks (db) == juce::int64 (3));
}

TEST_CASE ("A1: remocao explicita continua funcionando quando permitida",
           "[hotfix][A1]")
{
    auto file = tempFile ("djdeck_hotfix_a1_remocao.sqlite");
    LibraryDatabase db;
    REQUIRE (db.open (file));
    addThreeTracks (db);

    const juce::Array<Song> listaVazia;
    REQUIRE (db.replaceTracks (listaVazia, true));
    REQUIRE (countTracks (db) == juce::int64 (0));
}

TEST_CASE ("A1: loadTracks informa falha quando a conexao nao esta aberta",
           "[hotfix][A1]")
{
    LibraryDatabase db;   // deliberadamente NAO aberta

    juce::Array<Song> out;
    REQUIRE_FALSE (db.loadTracks (out));
    REQUIRE (out.isEmpty());
}

//==============================================================================
// A2 — isolamento estereo do EQ
//==============================================================================
TEST_CASE ("A2: EQ com sinal identico em L e R mantem os canais iguais",
           "[hotfix][A2]")
{
    const double rate = 44100.0;
    const int block = 512;

    const auto wav = writeIdenticalStereoWav();
    REQUIRE (wav.existsAsFile());

    DeckPlayer player { formatManager() };
    player.prepareToPlay (block, rate);
    player.setEqLowDb (-6.0);
    player.setEqMidDb (0.0);
    player.setEqHighDb (0.0);

    player.loadURL (juce::URL (wav));
    player.start();

    // Descarta os primeiros blocos (estabilizacao do transporte/reader).
    juce::AudioBuffer<float> descarta (2, block);
    for (int b = 0; b < 4; ++b)
    {
        descarta.clear();
        juce::AudioSourceChannelInfo infoDescarta { &descarta, 0, block };
        player.getNextAudioBlock (infoDescarta);
    }

    juce::AudioBuffer<float> buffer (2, block);
    buffer.clear();

    juce::AudioSourceChannelInfo info { &buffer, 0, block };
    player.getNextAudioBlock (info);

    float maxDiff = 0.0f;
    for (int i = 0; i < block; ++i)
        maxDiff = juce::jmax (maxDiff, std::abs (buffer.getSample (0, i) - buffer.getSample (1, i)));

    // Com a mesma instancia de IIRFilter nos dois canais este valor era ~0.357.
    REQUIRE (maxDiff < 1.0e-5f);

    player.stop();
    wav.deleteFile();
}


//==============================================================================
// A5 — cache de analise: chave por conteudo e consulta antes de reanalisar
//==============================================================================
namespace
{
AnalysisResult cachedResult (juce::int64 trackId, const juce::String& hash)
{
    AnalysisResult r;
    r.trackId = trackId;
    r.filePath = "C:/musicas/hotfix/a5.wav";
    r.contentHash = hash;
    r.bpm = 128.0;
    r.bpmConfidence = 0.9;
    r.bpmSource = "beat_this_ml";
    r.keyClassical = "C major";
    r.keyCamelot = "8B";
    r.keyConfidence = 0.8;
    r.beatGrid.mode = BeatGridMode::dynamic;
    r.beatGrid.source = BeatGridSource::detected;
    r.beatGrid.bpm = 128.0;
    r.beatGrid.confidence = 0.9;
    r.beatGrid.beatTimesMs.addArray ({ 0, 469, 938 });
    r.beatGrid.downbeatFlags.addArray ({ true, false, false });
    r.waveformSamplesPerPoint = 1024;
    r.waveformNumChannels = 2;
    r.waveformSampleRate = 44100;
    r.waveformTotalSamples = 4096;
    r.waveformPeaks.append ("jatm", 4);
    for (int i = 0; i < 16; ++i)
        r.waveformPeaks.append (&i, sizeof (i));
    return r;
}
}

TEST_CASE ("A5: cache so e reutilizado quando o content_hash bate", "[hotfix][A5]")
{
    auto file = tempFile ("djdeck_hotfix_a5_key.sqlite");
    LibraryDatabase db;
    REQUIRE (db.open (file));

    Song song { juce::File ("C:/musicas/hotfix/a5.wav") };
    const auto trackId = db.upsertTrack (song);
    REQUIRE (trackId > 0);

    AnalysisCacheKey key;
    key.fileSize = 1024;
    key.fileMtimeMs = 1000;
    key.analyzerVersion = currentAnalysisVersion;
    key.modelId = "beat_this_small0";
    key.modelVersion = "1";
    key.contentHash = "abc123";

    REQUIRE (db.persistAnalysisResult (trackId, cachedResult (trackId, "abc123"), key));
    REQUIRE (db.hasReusableAnalysis (trackId, key));

    // Mesmo tamanho e mtime, conteudo diferente: NAO e reaproveitavel.
    AnalysisCacheKey alterada = key;
    alterada.contentHash = "def456";
    REQUIRE_FALSE (db.hasReusableAnalysis (trackId, alterada));
}

TEST_CASE ("A5: AnalysisService consulta o cache e nao reanalisa", "[hotfix][A5]")
{
    const auto wav = writeIdenticalStereoWav();
    REQUIRE (wav.existsAsFile());

    auto dbFile = tempFile ("djdeck_hotfix_a5_service.sqlite");
    juce::int64 trackId = -1;
    {
        LibraryDatabase db;
        REQUIRE (db.open (dbFile));

        Song song { wav };
        trackId = db.upsertTrack (song);
        REQUIRE (trackId > 0);

        AnalysisCacheKey key;
        key.fileSize = wav.getSize();
        key.fileMtimeMs = wav.getLastModificationTime().toMilliseconds();
        key.analyzerVersion = currentAnalysisVersion;
        key.modelId = "beat_this_small0";
        key.modelVersion = "1";
        REQUIRE (FileHash::sha256File (wav, key.contentHash));

        REQUIRE (db.persistAnalysisResult (trackId, cachedResult (trackId, key.contentHash), key));
    }

    AnalysisService service { dbFile };

    std::atomic<int> pipelineCalls { 0 };
    service.setPipelineForTest ([&] (juce::int64 id, juce::File, juce::String,
                                     const std::atomic<bool>&) -> AnalysisResult
    {
        pipelineCalls.fetch_add (1);
        AnalysisResult r;
        r.trackId = id;
        return r;
    });

    REQUIRE (service.submit (trackId, wav, wav.getFullPathName()));

    for (int i = 0; i < 20 && service.getPendingJobCount() > 0; ++i)
        juce::Thread::sleep (50);

    REQUIRE (pipelineCalls.load() == 0);   // <- cache hit: o pipeline NAO corre
    wav.deleteFile();
}


//==============================================================================
// A4 — cancelamento precisa chegar ao pipeline ENQUANTO ele roda
//==============================================================================
TEST_CASE ("A4: cancel() de uma analise em curso e visto pelo pipeline",
           "[hotfix][A4]")
{
    auto file = tempFile ("djdeck_hotfix_a4.sqlite");
    {
        LibraryDatabase db;
        REQUIRE (db.open (file));
    }

    AnalysisService service { file };

    std::atomic<bool> viuCancel { false };
    std::atomic<bool> terminar { false };
    std::atomic<int> polls { 0 };

    service.setPipelineForTest (
        [&] (juce::int64 trackId, juce::File, juce::String, const std::atomic<bool>& shouldCancel) -> AnalysisResult
        {
            while (! terminar.load())
            {
                polls.fetch_add (1);
                if (shouldCancel.load())
                {
                    viuCancel.store (true);
                    break;
                }
                juce::Thread::sleep (5);
            }

            AnalysisResult r;
            r.trackId = trackId;
            r.cancelled = shouldCancel.load();
            return r;
        });

    REQUIRE (service.submit (1, juce::File ("C:/musicas/hotfix/x.mp3"), "C:/musicas/hotfix/x.mp3"));
    juce::Thread::sleep (200);   // deixa o job comecar e capturar a flag

    const auto pollsAntes = polls.load();
    service.cancel (1);
    juce::Thread::sleep (300);

    const auto pollsDepois = polls.load();
    terminar.store (true);
    juce::Thread::sleep (300);

    REQUIRE (pollsDepois > pollsAntes);
    REQUIRE (viuCancel.load());   // <- fallback: hoje a flag e copiada UMA vez
}

//==============================================================================
// M12 — ganhos constant-power devem valer na partida
//==============================================================================
TEST_CASE ("M12: registrar o callback publica os ganhos iniciais nos decks",
           "[hotfix][M12]")
{
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();

    DeckPlayer deckA { fm };
    DeckPlayer deckB { fm };
    CrossfaderComponent crossfader;

    // Isto e o que o MixerComponent faz no construtor — so que atraves do
    // setter, que tambem publica o estado atual (posicao 0.0 / -3 dB).
    crossfader.setGainsCallback ([&] (float gainA, float gainB)
    {
        deckA.setCrossfadeGain (gainA);
        deckB.setCrossfadeGain (gainB);
    });

    REQUIRE (deckA.getCrossfadeGain() == Approx (0.7071f).margin (1.0e-4));
    REQUIRE (deckB.getCrossfadeGain() == Approx (0.7071f).margin (1.0e-4));

    // E o callback continua a disparar quando o fader se move.
    crossfader.setPosition (1.0);
    REQUIRE (deckA.getCrossfadeGain() == Approx (0.0f).margin (1.0e-4));
    REQUIRE (deckB.getCrossfadeGain() == Approx (1.0f).margin (1.0e-4));
}


//==============================================================================
// M5 — a biblioteca tinha de mostrar o resultado da analise, nao so as tags
//==============================================================================
TEST_CASE ("M5: loadTracks prefere a tonalidade e o BPM analisados", "[hotfix][M5]")
{
    auto file = tempFile ("djdeck_hotfix_m5.sqlite");
    LibraryDatabase db;
    REQUIRE (db.open (file));

    Song song { juce::File ("C:/musicas/m5.wav") };
    song.title = "Faixa M5";
    song.key = "C#m";          // tag do ficheiro
    song.bpm = 100.0;          // tag do ficheiro
    const auto trackId = db.upsertTrack (song);
    REQUIRE (trackId > 0);

    AnalysisCacheKey key;
    key.fileSize = 1024;
    key.fileMtimeMs = 1000;
    key.analyzerVersion = currentAnalysisVersion;
    key.modelId = "beat_this_small0";
    key.modelVersion = "1";
    key.contentHash = "m5hash";

    REQUIRE (db.persistAnalysisResult (trackId, cachedResult (trackId, "m5hash"), key));

    juce::Array<Song> loaded;
    REQUIRE (db.loadTracks (loaded));
    REQUIRE (loaded.size() == 1);

    const auto& s = loaded.getReference (0);

    // O que o utilizador ve na tabela tem de ser o resultado da analise,
    // como ja acontecia em memoria (callback de conclusao) — tambem depois
    // de reabrir a aplicacao.
    REQUIRE (s.keyCamelot == "8B");     // <- RED: hoje vem ""
    REQUIRE (s.key == "C major");      // <- RED: hoje vem "C#m" (a tag)
    REQUIRE (s.bpm == 128.0);          // <- RED: hoje vem 100 (a tag)
}


TEST_CASE ("M5: o BPM analisado nao vira a tag do ficheiro", "[hotfix][M5]")
{
    auto file = tempFile ("djdeck_hotfix_m5_tag.sqlite");
    LibraryDatabase db;
    REQUIRE (db.open (file));

    Song song { juce::File ("C:/musicas/m5b.wav") };
    song.title = "Faixa M5b";
    song.key = "C#m";          // tag do ficheiro
    song.bpm = 100.0;          // tag do ficheiro
    const auto trackId = db.upsertTrack (song);
    REQUIRE (trackId > 0);

    // Estado depois de uma analise: o `song` em memoria traz o valor
    // detetado (e o que o callback de conclusao faz) e a biblioteca e
    // gravada de novo.
    juce::Array<Song> loaded;
    REQUIRE (db.loadTracks (loaded));
    REQUIRE (loaded.size() == 1);

    auto analysed = loaded.getReference (0);
    analysed.bpm = 128.0;
    analysed.key = "D#m";

    juce::Array<Song> toSave;
    toSave.add (analysed);
    REQUIRE (db.replaceTracks (toSave, true));

    // A tag do ficheiro tem de continuar a original: o resultado da analise
    // vive em `analysis_results`, nao em `tagged_bpm`/`tagged_key`.
    juce::Array<Song> after;
    REQUIRE (db.loadTracks (after));
    REQUIRE (after.size() == 1);
    REQUIRE (after.getReference (0).bpm == Approx (100.0));
    REQUIRE (after.getReference (0).key == "C#m");
}


//==============================================================================
// M3 — o AnalysisService ignorava a falha de abertura do banco
//==============================================================================
TEST_CASE ("M3: AnalysisService recusa submissoes quando o banco nao abre",
           "[hotfix][M3]")
{
    // Diretorio inexistente: o SQLite nao consegue criar o ficheiro.
    const auto parent = juce::File::getSpecialLocation (juce::File::tempDirectory)
                            .getChildFile ("djdeck_m3_sem_dir");
    parent.deleteRecursively();

    const auto badDb = parent.getChildFile ("biblioteca.sqlite");

    AnalysisService service { badDb };

    // Sem banco, nenhum job pode ser persistido: submeter seria aceitar um
    // trabalho que vai falhar em silencio.
    REQUIRE_FALSE (service.submit (1, juce::File ("C:/musicas/m3.wav"),
                                   "C:/musicas/m3.wav"));   // <- RED: hoje devolve true
}

//==============================================================================
// M13 — o ganho era escrito no transporte a partir da thread da GUI
//==============================================================================
TEST_CASE ("M13: o ganho do deck e aplicado ao audio", "[hotfix][M13]")
{
    const auto wav = writeIdenticalStereoWav();
    REQUIRE (wav.existsAsFile());

    DeckPlayer player { formatManager() };
    player.prepareToPlay (512, 44100.0);
    player.loadURL (juce::URL (wav));
    player.start();

    auto peakWithGain = [&] (float gain)
    {
        player.setGain (gain);

        juce::AudioBuffer<float> buffer (2, 512);
        juce::AudioSourceChannelInfo info { &buffer, 0, 512 };

        // O transporte aplica o ganho com RAMPA ao longo do bloco. Medimos
        // depois de alguns blocos, com a rampa ja assentada.
        for (int b = 0; b < 3; ++b)
        {
            buffer.clear();
            player.getNextAudioBlock (info);
        }

        return buffer.getMagnitude (0, 512);
    };

    const float peakFull = peakWithGain (1.0f);
    const float peakHalf = peakWithGain (0.5f);

    REQUIRE (peakFull > 0.001f);
    REQUIRE (peakHalf == Approx (peakFull * 0.5f).margin (peakFull * 0.05f));
}


//==============================================================================
// M7 — o fallback DSP nao pode deixar linha indecodificavel em beat_grids
//==============================================================================
namespace
{
juce::int64 countBeatGridRows (LibraryDatabase& db, juce::int64 trackId)
{
    Statement s;
    if (! db.prepare ("SELECT COUNT(*) FROM beat_grids WHERE track_id = ?", s))
        return -1;
    if (! s.bindInt64 (1, trackId))
    {
        s.reset();
        return -1;
    }

    juce::int64 n = -1;
    if (s.step())
        n = s.columnInt64 (0);

    s.reset();
    return n;
}

// Resultado do fallback DSP: tem waveform (obrigatoria para persistir) mas
// NAO tem grade — foi exactamente isso que gravava blobs vazios no banco.
AnalysisResult fallbackResult (juce::int64 trackId, const juce::String& hash)
{
    AnalysisResult r;
    r.trackId = trackId;
    r.filePath = "C:/musicas/hotfix/m7.wav";
    r.contentHash = hash;
    r.bpm = 0.0;
    r.bpmSource = "dsp_fallback";
    // `beatGrid` fica invalida: sem beats nao ha grade detectada.
    r.waveformSamplesPerPoint = 1024;
    r.waveformNumChannels = 2;
    r.waveformSampleRate = 44100;
    r.waveformTotalSamples = 4096;
    r.waveformPeaks.append ("jatm", 4);
    for (int i = 0; i < 16; ++i)
        r.waveformPeaks.append (&i, sizeof (i));
    return r;
}

AnalysisCacheKey m7Key (const juce::String& hash)
{
    AnalysisCacheKey key;
    key.fileSize = 1024;
    key.fileMtimeMs = 1000;
    key.analyzerVersion = currentAnalysisVersion;
    key.modelId = "beat_this_small0";
    key.modelVersion = "1";
    key.contentHash = hash;
    return key;
}

BeatGrid m7Detected()
{
    BeatGrid g;
    g.mode = BeatGridMode::dynamic;
    g.source = BeatGridSource::detected;
    g.bpm = 128.0;
    g.confidence = 0.9;
    g.beatTimesMs.addArray ({ 0, 469, 938 });
    g.downbeatFlags.addArray ({ true, false, false });
    return g;
}

BeatGrid m7ActiveUserEdited()
{
    BeatGrid g = m7Detected();
    g.source = BeatGridSource::userEdited;
    g.firstDownbeatMs = 469;   // o utilizador mexeu: downbeat no 2.o beat
    return g;
}
}

TEST_CASE ("M7: analise sem grade nao cria linha indecodificavel em beat_grids",
           "[hotfix][M7]")
{
    auto file = tempFile ("djdeck_hotfix_m7_sem_grade.sqlite");
    LibraryDatabase db;
    REQUIRE (db.open (file));

    Song song { juce::File ("C:/musicas/hotfix/m7.wav") };
    song.title = "Faixa M7";
    const auto trackId = db.upsertTrack (song);
    REQUIRE (trackId > 0);

    // A analise sem grade tem de ser persistida (BPM/tom/waveform): antes
    // ela falhava inteira porque o blobo vazio ligava NULL em coluna NOT NULL.
    REQUIRE (db.persistAnalysisResult (trackId,
                                       fallbackResult (trackId, "m7hash"),
                                       m7Key ("m7hash")));

    // RED: hoje o UPSERT gravava dois MemoryBlocks de tamanho zero — a linha
    // existe no banco mas nao decodifica, e loadBeatGrids falha nela.
    REQUIRE (countBeatGridRows (db, trackId) == juce::int64 (0));

    BeatGrid detected{}, active{};
    REQUIRE_FALSE (db.loadBeatGrids (trackId, detected, active));
    REQUIRE_FALSE (detected.isValid());
    REQUIRE_FALSE (active.isValid());
}

TEST_CASE ("M7: reanalise sem grade preserva a linha de grades existente",
           "[hotfix][M7]")
{
    auto file = tempFile ("djdeck_hotfix_m7_reativada.sqlite");
    LibraryDatabase db;
    REQUIRE (db.open (file));

    Song song { juce::File ("C:/musicas/hotfix/m7b.wav") };
    song.title = "Faixa M7b";
    const auto trackId = db.upsertTrack (song);
    REQUIRE (trackId > 0);

    // Estado anterior: grade detectada + grade ativa editada pelo utilizador.
    REQUIRE (db.saveBeatGrids (trackId, m7Detected(), m7ActiveUserEdited()));

    // Reanalise em que o detector nao encontrou beats (fallback DSP).
    // A analise tem de ser persistida — e a linha de grades tem de
    // sobreviver intacta: nada aqui da para escrever em colunas NOT NULL.
    REQUIRE (db.persistAnalysisResult (trackId,
                                       fallbackResult (trackId, "m7hash2"),
                                       m7Key ("m7hash2")));

    BeatGrid detected{}, active{};
    REQUIRE (db.loadBeatGrids (trackId, detected, active));

    // A detectada anterior continua la: sem beats novos nao ha o que gravar.
    REQUIRE (detected.isValid());
    REQUIRE (detected.bpm == Approx (128.0));

    // A ativa manual foi preservada byte a byte.
    REQUIRE (active.isValid());
    REQUIRE (active.source == BeatGridSource::userEdited);
    REQUIRE (active.firstDownbeatMs == 469);
}

//==============================================================================
// Task 4 do P0: versao do analisador e backfill idempotente das grades.
//
// O estimador antigo (centro de bin de histograma log2) gravou BPM errado
// junto de grades Dynamic CORRETAS. Como a analise e cacheada por versao do
// analisador, a biblioteca do utilizador precisa de:
//   1. uma versao nova do analisador (invalida o cache velho);
//   2. um backfill em LibraryDatabase::open() que rederive o BPM dos
//      timestamps detectados, sem re-correr o ML, preservando a edicao manual.
//
// Aqui o banco e montado COM o formato antigo (linhas gravadas por SQL cru),
// fechado e reaberto: e o caminho que a app real percorre.
#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include "AnalysisVersion.h"
#include "BeatGrid.h"
#include "LibraryDatabase.h"
#include "Song.h"

#include <juce_core/juce_core.h>

namespace
{
juce::File tempDbFile (const juce::String& name)
{
    auto file = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile (name);
    file.deleteFile();
    return file;
}

juce::String blobToHex (const juce::MemoryBlock& block)
{
    juce::String hex;
    const auto* data = static_cast<const juce::uint8*> (block.getData());
    for (size_t i = 0; i < block.getSize(); ++i)
        hex += juce::String::formatted ("%02X", data[i]);
    return hex;
}

juce::int64 insertTrack (LibraryDatabase& db, const juce::String& path)
{
    Song song { juce::File (path) };
    song.title = "Faixa de backfill";
    song.contentHash = "hash-de-teste";
    const auto id = db.upsertTrack (song);
    REQUIRE (id > 0);
    return id;
}

//==============================================================================
// Grade detectada Dynamic com timestamps CORRETOS a 480 ms (125 BPM) e um BPM
// errado de proposito — o valor que o estimador antigo gravou.
BeatGrid brokenDynamicGrid (double wrongBpm)
{
    BeatGrid grid;
    grid.mode = BeatGridMode::dynamic;
    grid.source = BeatGridSource::detected;
    grid.bpm = wrongBpm;
    grid.confidence = 0.9;
    grid.firstDownbeatMs = 0;

    for (int i = 0; i < 62; ++i)
    {
        grid.beatTimesMs.add (i * 480);
        grid.downbeatFlags.add (i % 4 == 0);
    }

    return grid;
}

// Grade ativa AUTOMATICA no formato antigo: Linear, derivada da detetada.
BeatGrid legacyLinearActive (double bpm)
{
    BeatGrid grid;
    grid.mode = BeatGridMode::linear;
    grid.source = BeatGridSource::detected;
    grid.bpm = bpm;
    grid.confidence = 0.9;
    grid.firstDownbeatMs = 0;

    for (int i = 0; i < 62; ++i)
    {
        grid.beatTimesMs.add (i * 480);
        grid.downbeatFlags.add (i % 4 == 0);
    }

    return grid;
}

void insertGridRow (LibraryDatabase& db, juce::int64 trackId,
                    const juce::MemoryBlock& detected,
                    const juce::MemoryBlock& active)
{
    REQUIRE (db.execute ("INSERT INTO beat_grids (track_id, detected_grid, active_grid, updated_at) "
                         "VALUES (" + juce::String (trackId)
                         + ", X'" + blobToHex (detected)
                         + "', X'" + blobToHex (active) + "', 1)"));
}

void insertGridRowHex (LibraryDatabase& db, juce::int64 trackId,
                       const juce::String& detectedHex,
                       const juce::String& activeHex)
{
    REQUIRE (db.execute ("INSERT INTO beat_grids (track_id, detected_grid, active_grid, updated_at) "
                         "VALUES (" + juce::String (trackId)
                         + ", X'" + detectedHex + "', X'" + activeHex + "', 1)"));
}

// Linha de analise no formato antigo: versao 1 do analisador.
void insertOldAnalysis (LibraryDatabase& db, juce::int64 trackId, double bpm, int analyzerVersion)
{
    REQUIRE (db.execute (
        "INSERT INTO analysis_results (track_id, analyzer_version, bpm, bpm_confidence, bpm_source, "
        "key_classical, key_camelot, key_confidence, model_id, model_version, "
        "file_size, file_mtime_ms, completed_at) VALUES ("
        + juce::String (trackId) + ", " + juce::String (analyzerVersion) + ", "
        + juce::String::formatted ("%.6f", bpm) + ", 0.9, 'beat_this_ml', 'C major', '8B', 0.8, "
        + "'beat_this_small0', '1', 1024, 1000, 1)"));
}

bool readGridBlob (LibraryDatabase& db, juce::int64 trackId, int column, juce::MemoryBlock& out)
{
    Statement s;
    if (! db.prepare ("SELECT detected_grid, active_grid FROM beat_grids WHERE track_id = ?", s))
        return false;
    if (! s.bindInt64 (1, trackId))
    {
        s.reset();
        return false;
    }
    if (! s.step())
    {
        s.reset();
        return false;
    }

    out = s.columnBlob (column);
    s.reset();
    return true;
}
} // namespace

//==============================================================================
const double wrongBpm = 126.4033;   // valor do antigo estimador de histograma

//------------------------------------------------------------------------------
TEST_CASE ("Backfill: reabrir o banco reescreve o BPM detectado a partir dos timestamps",
           "[Backfill]")
{
    auto file = tempDbFile ("djdeck_backfill_bpm.sqlite");
    LibraryDatabase db;
    REQUIRE (db.open (file));

    const auto trackId = insertTrack (db, "A/pump.mp3");
    const auto brokenDetected = brokenDynamicGrid (wrongBpm);
    const auto legacyActive = legacyLinearActive (wrongBpm);
    insertGridRow (db, trackId, encodeBeatGrid (brokenDetected), encodeBeatGrid (legacyActive));
    insertOldAnalysis (db, trackId, wrongBpm, 1);

    db.close();

    // Reabrir e o que dispara o backfill.
    REQUIRE (db.open (file));

    BeatGrid detected{}, active{};
    REQUIRE (db.loadBeatGrids (trackId, detected, active));

    // O BPM vem dos timestamps (480 ms), nao do valor antigo errado.
    REQUIRE (detected.bpm == Catch::Approx (125.0).margin (0.05));
    REQUIRE (detected.mode == BeatGridMode::dynamic);
    REQUIRE (detected.beatTimesMs.size() == 62);
    for (int i = 0; i < 62; ++i)
        REQUIRE (detected.beatTimesMs[i] == i * 480);

    // A activa automatica passa a Dynamic e acompanha os timestamps detectados.
    REQUIRE (active.mode == BeatGridMode::dynamic);
    REQUIRE (active.source == BeatGridSource::detected);
    REQUIRE (active.bpm == Catch::Approx (125.0).margin (0.05));
    REQUIRE (active.beatTimesMs == detected.beatTimesMs);

    // O registo da analise reflecte a derivacao nova.
    AnalysisResult persisted;
    REQUIRE (db.loadAnalysisResult (trackId, persisted));
    REQUIRE (persisted.bpm == Catch::Approx (125.0).margin (0.05));

    db.close();
    file.deleteFile();
}

//------------------------------------------------------------------------------
TEST_CASE ("Backfill: grade ativa manual e preservada byte a byte", "[Backfill]")
{
    auto file = tempDbFile ("djdeck_backfill_manual.sqlite");
    LibraryDatabase db;
    REQUIRE (db.open (file));

    const auto trackId = insertTrack (db, "A/manual.mp3");

    auto manual = brokenDynamicGrid (wrongBpm);
    manual.source = BeatGridSource::userEdited;
    manual.firstDownbeatMs = 940;

    // Reescreve o blob cru com um byte reservado diferente: o decoder ignora
    // este byte, mas ele continua a fazer parte do que foi persistido.
    auto manualBlob = encodeBeatGrid (manual);
    auto* raw = static_cast<juce::uint8*> (manualBlob.getData());
    raw[7] = 0x7f;

    insertGridRow (db, trackId,
                   encodeBeatGrid (brokenDynamicGrid (wrongBpm)),
                   manualBlob);

    juce::MemoryBlock activeBefore;
    REQUIRE (readGridBlob (db, trackId, 1, activeBefore));

    db.close();
    REQUIRE (db.open (file));

    juce::MemoryBlock activeAfter;
    REQUIRE (readGridBlob (db, trackId, 1, activeAfter));
    REQUIRE (activeAfter == activeBefore);
    REQUIRE (activeAfter.getSize() == activeBefore.getSize());

    BeatGrid detected{}, active{};
    REQUIRE (db.loadBeatGrids (trackId, detected, active));
    REQUIRE (detected.bpm == Catch::Approx (125.0).margin (0.05));
    REQUIRE (active.source == BeatGridSource::userEdited);
    REQUIRE (active.firstDownbeatMs == 940);

    db.close();
    file.deleteFile();
}

//------------------------------------------------------------------------------
TEST_CASE ("Backfill: linha corrompida e ignorada sem fechar o banco", "[Backfill]")
{
    auto file = tempDbFile ("djdeck_backfill_corrupt.sqlite");
    LibraryDatabase db;
    REQUIRE (db.open (file));

    const auto goodTrack = insertTrack (db, "A/boa.mp3");
    const auto badTrack = insertTrack (db, "B/corrompida.mp3");

    insertGridRow (db, goodTrack,
                   encodeBeatGrid (brokenDynamicGrid (wrongBpm)),
                   encodeBeatGrid (legacyLinearActive (wrongBpm)));
    // Blob sem magia DJBG: o decoder rejeita.
    insertGridRowHex (db, badTrack, "00010203040506", "00010203040506");

    juce::MemoryBlock badBefore;
    REQUIRE (readGridBlob (db, badTrack, 0, badBefore));

    db.close();
    REQUIRE (db.open (file));

    // A linha corrompida fica EXATAMENTE como estava.
    juce::MemoryBlock badAfter;
    REQUIRE (readGridBlob (db, badTrack, 0, badAfter));
    REQUIRE (badAfter == badBefore);
    REQUIRE (badAfter.getSize() == badBefore.getSize());

    // A linha boa foi reparada na mesma abertura.
    BeatGrid detected{}, active{};
    REQUIRE (db.loadBeatGrids (goodTrack, detected, active));
    REQUIRE (detected.bpm == Catch::Approx (125.0).margin (0.05));
    REQUIRE (active.mode == BeatGridMode::dynamic);

    db.close();
    file.deleteFile();
}

//------------------------------------------------------------------------------
TEST_CASE ("Backfill: reabrir de novo produz blobs identicos (idempotente)", "[Backfill]")
{
    auto file = tempDbFile ("djdeck_backfill_idempotent.sqlite");
    LibraryDatabase db;
    REQUIRE (db.open (file));

    const auto trackId = insertTrack (db, "A/idem.mp3");
    insertGridRow (db, trackId,
                   encodeBeatGrid (brokenDynamicGrid (wrongBpm)),
                   encodeBeatGrid (legacyLinearActive (wrongBpm)));

    db.close();
    REQUIRE (db.open (file));

    juce::MemoryBlock detectedFirst, activeFirst;
    REQUIRE (readGridBlob (db, trackId, 0, detectedFirst));
    REQUIRE (readGridBlob (db, trackId, 1, activeFirst));

    db.close();
    REQUIRE (db.open (file));

    juce::MemoryBlock detectedSecond, activeSecond;
    REQUIRE (readGridBlob (db, trackId, 0, detectedSecond));
    REQUIRE (readGridBlob (db, trackId, 1, activeSecond));
    REQUIRE (detectedSecond == detectedFirst);
    REQUIRE (activeSecond == activeFirst);

    db.close();
    file.deleteFile();
}

//------------------------------------------------------------------------------
TEST_CASE ("Backfill: falha na escrita faz rollback e o banco abre na mesma", "[Backfill]")
{
    auto file = tempDbFile ("djdeck_backfill_rollback.sqlite");
    LibraryDatabase db;
    REQUIRE (db.open (file));

    const auto trackId = insertTrack (db, "A/rollback.mp3");
    insertGridRow (db, trackId,
                   encodeBeatGrid (brokenDynamicGrid (wrongBpm)),
                   encodeBeatGrid (legacyLinearActive (wrongBpm)));

    // Gatilho PERSISTIDO (sem TEMP): aborta qualquer UPDATE em beat_grids,
    // inclusive o do backfill, na proxima abertura.
    REQUIRE (db.execute ("CREATE TRIGGER abort_backfill_test BEFORE UPDATE ON beat_grids "
                         "BEGIN SELECT RAISE (ABORT, 'test abort backfill'); END;"));

    juce::MemoryBlock detectedBefore, activeBefore;
    REQUIRE (readGridBlob (db, trackId, 0, detectedBefore));
    REQUIRE (readGridBlob (db, trackId, 1, activeBefore));

    db.close();
    REQUIRE (db.open (file));

    // Rollback completo: nada muda, e a abertura nao falha por causa disso.
    juce::MemoryBlock detectedAfter, activeAfter;
    REQUIRE (readGridBlob (db, trackId, 0, detectedAfter));
    REQUIRE (readGridBlob (db, trackId, 1, activeAfter));
    REQUIRE (detectedAfter == detectedBefore);
    REQUIRE (activeAfter == activeBefore);

    db.close();
    file.deleteFile();
}

//------------------------------------------------------------------------------
TEST_CASE ("AnalysisVersion: versao atual invalida analise feita com a versao anterior", "[Backfill]")
{
    auto file = tempDbFile ("djdeck_analysis_version.sqlite");
    LibraryDatabase db;
    REQUIRE (db.open (file));

    const auto oldTrack = insertTrack (db, "A/versao1.mp3");
    const auto newTrack = insertTrack (db, "B/versao2.mp3");

    // As duas linhas sao escritas em funcao da versao ACTUAL do analisador,
    // nao de numeros fixos: quando o versionador subir outra vez, este teste
    // continua valido sem ser editado.
    insertOldAnalysis (db, oldTrack, 126.4033, currentAnalysisVersion - 1);
    insertOldAnalysis (db, newTrack, 126.4033, currentAnalysisVersion);

    db.close();
    REQUIRE (db.open (file));

    REQUIRE (currentAnalysisVersion >= 3);

    AnalysisCacheKey key;
    key.fileSize = 1024;
    key.fileMtimeMs = 1000;
    key.analyzerVersion = currentAnalysisVersion;
    key.modelId = "beat_this_small0";
    key.modelVersion = "1";
    key.contentHash = "hash-de-teste";

    // Controle positivo: a linha da versao atual e reutilizada.
    REQUIRE (db.hasReusableAnalysis (newTrack, key));

    // A versao anterior deixa de ser reaproveitada — a faixa volta a ser
    // analisada com o estimador novo.
    REQUIRE_FALSE (db.hasReusableAnalysis (oldTrack, key));

    db.close();
    file.deleteFile();
}
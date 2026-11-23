#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include "BeatGrid.h"
#include "LibraryDatabase.h"

#include <juce_core/juce_core.h>

#include <cmath>
#include <limits>

namespace
{
//==============================================================================
// Cria (ou recria) um arquivo de banco vazio no diretorio temporario.
juce::File tempDbFile (const juce::String& name)
{
    auto file = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile (name);
    file.deleteFile();
    return file;
}

// Executa `sql` (sem vinculacao) e devolve a primeira coluna da primeira linha em `out`.
// Retorna false se a consulta falhar ou nao produzir linha.
bool readInt64 (LibraryDatabase& db, const juce::String& sql, juce::int64& out)
{
    Statement s;
    if (! db.prepare (sql, s))
        return false;
    if (! s.step())
    {
        s.reset();
        return false;
    }
    out = s.columnInt64 (0);
    s.reset();
    return true;
}

// Mesmo que readInt64, vinculando um texto no parametro 1.
bool readInt64Bound (LibraryDatabase& db, const juce::String& sql, const juce::String& bind, juce::int64& out)
{
    Statement s;
    if (! db.prepare (sql, s))
        return false;
    if (! s.bindText (1, bind))
        return false;
    if (! s.step())
    {
        s.reset();
        return false;
    }
    out = s.columnInt64 (0);
    s.reset();
    return true;
}

// Mesmo que readInt64, vinculando texto no parametro 1 e int64 no parametro 2.
bool readInt64Bound2 (LibraryDatabase& db, const juce::String& sql, const juce::String& bind1, juce::int64 bind2, juce::int64& out)
{
    Statement s;
    if (! db.prepare (sql, s))
        return false;
    if (! s.bindText (1, bind1))
        return false;
    if (! s.bindInt64 (2, bind2))
        return false;
    if (! s.step())
    {
        s.reset();
        return false;
    }
    out = s.columnInt64 (0);
    s.reset();
    return true;
}

// Executa um statement DML (INSERT/UPDATE/DELETE) preparado e vinculado.
// step() corre o statement ate SQLITE_DONE (sem linhas); sucesso = sem erro no wrapper.
bool runDml (Statement& s, LibraryDatabase& db)
{
    (void) s.step();
    s.reset();
    return db.getLastError().isEmpty();
}

// Converte um bloco em literal hexadecimal X'...' do SQLite (apenas uso de teste).
juce::String blobToHex (const juce::MemoryBlock& block)
{
    juce::String hex;
    const auto* data = static_cast<const juce::uint8*> (block.getData());
    for (size_t i = 0; i < block.getSize(); ++i)
        hex += juce::String::formatted ("%02X", data[i]);
    return hex;
}

BeatGrid referenceGrid()
{
    BeatGrid grid;
    grid.mode = BeatGridMode::linear;
    grid.source = BeatGridSource::detected;
    grid.bpm = 128.5;
    grid.confidence = 0.93;
    grid.firstDownbeatMs = 0;
    grid.gridOffsetMs = 37;
    grid.downbeatShiftBeats = 2;
    grid.beatTimesMs.addArray ({ 0, 469, 938, 1406 });
    grid.downbeatFlags.addArray ({ true, false, false, false });
    return grid;
}
} // namespace

//==============================================================================
TEST_CASE ("LibraryDatabase abre e_version", "[Database]")
{
    const auto file = juce::File::getSpecialLocation (juce::File::tempDirectory)
                      .getChildFile ("djdeck_db_test.sqlite");
    file.deleteFile();

    LibraryDatabase db;
    REQUIRE (db.open (file));
    REQUIRE (db.getUserVersion() == 1);

    db.close();
    file.deleteFile();
}

//==============================================================================
TEST_CASE ("Schema v1: inicializa tabelas, indices, foreign_keys e user_version", "[Database]")
{
    auto file = tempDbFile ("djdeck_schema_test.sqlite");

    LibraryDatabase db;
    REQUIRE (db.open (file));
    REQUIRE (db.getUserVersion() == 1);

    // Chaves estrangeiras habilitadas para toda a vida da conexao.
    juce::int64 foreignKeys = 0;
    REQUIRE (readInt64 (db, "PRAGMA foreign_keys", foreignKeys));
    REQUIRE (foreignKeys == 1);

    static const char* tables[] = { "tracks", "analysis_results", "beat_grids", "waveform_levels" };
    for (const auto* table : tables)
    {
        juce::int64 n = 0;
        REQUIRE (readInt64Bound (db, "SELECT COUNT(*) FROM sqlite_master WHERE type = 'table' AND name = ?", table, n));
        REQUIRE (n == 1);
    }

    static const char* indexes[] = { "tracks_bpm_idx", "tracks_key_idx", "tracks_content_hash_idx" };
    for (const auto* index : indexes)
    {
        juce::int64 n = 0;
        REQUIRE (readInt64Bound (db, "SELECT COUNT(*) FROM sqlite_master WHERE type = 'index' AND name = ?", index, n));
        REQUIRE (n == 1);
    }

    // Insere uma faixa, fecha e reabre: v1 preserva as linhas e nao falha.
    {
        Statement s;
        REQUIRE (db.prepare (
            "INSERT INTO tracks (path, content_hash, file_size, file_mtime_ms, title, created_at, updated_at) "
            "VALUES (?, ?, ?, ?, ?, ?, ?)", s));
        REQUIRE (s.bindText (1, "A/track.mp3"));
        REQUIRE (s.bindText (2, "hash-abc"));
        REQUIRE (s.bindInt64 (3, 1000));
        REQUIRE (s.bindInt64 (4, 123));
        REQUIRE (s.bindText (5, "T\u00edtulo"));
        REQUIRE (s.bindInt64 (6, 123));
        REQUIRE (s.bindInt64 (7, 123));
        REQUIRE (runDml (s, db));
    }

    juce::int64 tracksBefore = 0;
    REQUIRE (readInt64 (db, "SELECT COUNT(*) FROM tracks", tracksBefore));
    REQUIRE (tracksBefore == 1);

    db.close();

    LibraryDatabase db2;
    REQUIRE (db2.open (file));
    REQUIRE (db2.getUserVersion() == 1);

    juce::int64 tracksAfter = 0;
    REQUIRE (readInt64 (db2, "SELECT COUNT(*) FROM tracks", tracksAfter));
    REQUIRE (tracksAfter == 1);

    db2.close();
    file.deleteFile();
}

//==============================================================================
TEST_CASE ("Schema v1: versao futura nao suportada falha sem mutar o banco", "[Database]")
{
    auto file = tempDbFile ("djdeck_future_schema_test.sqlite");

    {
        LibraryDatabase db;
        REQUIRE (db.open (file));
        REQUIRE (db.getUserVersion() == 1);

        // Simula um banco de uma versao futura do djdeck.
        REQUIRE (db.execute ("PRAGMA user_version = 2;"));
        REQUIRE (db.getUserVersion() == 2);
        db.close();
    }

    // Reabrir um banco de versao futura deve falhar em seguranca.
    LibraryDatabase db;
    REQUIRE (! db.open (file));
    REQUIRE (! db.isOpen());

    file.deleteFile();
}

//==============================================================================
TEST_CASE ("Upsert: reprocessar a mesma faixa nao duplica tracks nem beat_grids", "[Database]")
{
    auto file = tempDbFile ("djdeck_upsert_test.sqlite");
    LibraryDatabase db;
    REQUIRE (db.open (file));

    const juce::String path ("A/track.mp3");
    const juce::String hash ("hash-abcd-1234");
    const juce::int64 now = juce::Time::getCurrentTime().toMilliseconds();

    auto insertTrack = [&] () {
        Statement s;
        REQUIRE (db.prepare (
            "INSERT INTO tracks (path, content_hash, file_size, file_mtime_ms, title, created_at, updated_at) "
            "VALUES (?, ?, ?, ?, ?, ?, ?) "
            "ON CONFLICT(path) DO UPDATE SET "
            "content_hash = excluded.content_hash, "
            "file_size = excluded.file_size, "
            "updated_at = excluded.updated_at", s));
        REQUIRE (s.bindText (1, path));
        REQUIRE (s.bindText (2, hash));
        REQUIRE (s.bindInt64 (3, 123456));
        REQUIRE (s.bindInt64 (4, now));
        REQUIRE (s.bindText (5, "T\u00edtulo"));
        REQUIRE (s.bindInt64 (6, now));
        REQUIRE (s.bindInt64 (7, now));
        return runDml (s, db);
    };

    REQUIRE (insertTrack()); // primeira vez
    REQUIRE (insertTrack()); // reprocessar o mesmo path: atualiza, nao duplica

    juce::int64 trackCount = 0;
    REQUIRE (readInt64 (db, "SELECT COUNT(*) FROM tracks", trackCount));
    REQUIRE (trackCount == 1);

    juce::int64 trackId = 0;
    REQUIRE (readInt64Bound (db, "SELECT id FROM tracks WHERE path = ?", path, trackId));
    REQUIRE (trackId > 0);

    // Insere a grade detectada e ativa, depois reprocessa: upsert por track_id.
    const auto gridBlob = encodeBeatGrid (referenceGrid());
    const auto hex = blobToHex (gridBlob);

    auto insertGrid = [&] () {
        return db.execute ("INSERT INTO beat_grids (track_id, detected_grid, active_grid, updated_at) "
                           "VALUES (" + juce::String (trackId) + ", X'" + hex + "', X'" + hex + "', " + juce::String (now) + ") "
                           "ON CONFLICT(track_id) DO UPDATE SET "
                           "detected_grid = excluded.detected_grid, "
                           "active_grid = excluded.active_grid, "
                           "updated_at = excluded.updated_at")
               && db.getLastError().isEmpty();
    };

    REQUIRE (insertGrid());
    REQUIRE (insertGrid());

    juce::int64 gridCount = 0;
    REQUIRE (readInt64Bound (db, "SELECT COUNT(*) FROM beat_grids WHERE track_id = ?", juce::String (trackId), gridCount));
    REQUIRE (gridCount == 1);

    juce::int64 totalGrids = 0;
    REQUIRE (readInt64 (db, "SELECT COUNT(*) FROM beat_grids", totalGrids));
    REQUIRE (totalGrids == 1);

    db.close();
    file.deleteFile();
}

//==============================================================================
TEST_CASE ("Rollback: um statement falho desfaz track e blobs da transacao", "[Database]")
{
    auto file = tempDbFile ("djdeck_rollback_test.sqlite");
    LibraryDatabase db;
    REQUIRE (db.open (file));

    REQUIRE (db.execute ("BEGIN"));

    {
        Statement s;
        REQUIRE (db.prepare (
            "INSERT INTO tracks (path, content_hash, file_size, file_mtime_ms, title, created_at, updated_at) "
            "VALUES (?, ?, ?, ?, ?, ?, ?)", s));
        REQUIRE (s.bindText (1, "A/track.mp3"));
        REQUIRE (s.bindText (2, "hash-x"));
        REQUIRE (s.bindInt64 (3, 1000));
        REQUIRE (s.bindInt64 (4, 123));
        REQUIRE (s.bindText (5, "T"));
        REQUIRE (s.bindInt64 (6, 123));
        REQUIRE (s.bindInt64 (7, 123));
        REQUIRE (runDml (s, db));
    }

    // Viola a chave estrangeira: track_id 99999 nao existe em tracks.
    REQUIRE (! db.execute ("INSERT INTO beat_grids (track_id, detected_grid, active_grid, updated_at) "
                           "VALUES (99999, X'00', X'00', 123)"));
    REQUIRE (! db.getLastError().isEmpty());

    REQUIRE (db.execute ("ROLLBACK"));

    juce::int64 n = 0;
    REQUIRE (readInt64 (db, "SELECT COUNT(*) FROM tracks", n));
    REQUIRE (n == 0);
    REQUIRE (readInt64 (db, "SELECT COUNT(*) FROM beat_grids", n));
    REQUIRE (n == 0);
    REQUIRE (readInt64 (db, "SELECT COUNT(*) FROM analysis_results", n));
    REQUIRE (n == 0);

    db.close();
    file.deleteFile();
}

//==============================================================================
TEST_CASE ("Identidade estável: renomear o path preserva track_id e analise", "[Database]")
{
    auto file = tempDbFile ("djdeck_identity_test.sqlite");
    LibraryDatabase db;
    REQUIRE (db.open (file));

    const juce::int64 now = juce::Time::getCurrentTime().toMilliseconds();

    REQUIRE (db.execute (
        "INSERT INTO tracks (path, content_hash, file_size, file_mtime_ms, title, analysis_status, created_at, updated_at) "
        "VALUES ('A/track.mp3', 'hash-estavel', 1000, 123, 'Titulo', 'analyzed', " + juce::String (now) + ", " + juce::String (now) + ")"));
    REQUIRE (db.getLastError().isEmpty());

    juce::int64 trackId = 0;
    REQUIRE (readInt64Bound (db, "SELECT id FROM tracks WHERE path = ?", "A/track.mp3", trackId));
    REQUIRE (trackId > 0);

    REQUIRE (db.execute (
        "INSERT INTO analysis_results (track_id, analyzer_version, bpm, bpm_confidence, bpm_source, key_classical, key_camelot, key_confidence, model_id, model_version, completed_at) "
        "VALUES (" + juce::String (trackId) + ", 3, 128.5, 0.9, 'beat_this', 'C major', '8B', 0.95, 'beat_this_small0', '1.0', " + juce::String (now) + ")"));
    REQUIRE (db.getLastError().isEmpty());

    // Mover o arquivo de pasta: mesmo track_id, apenas o path muda.
    REQUIRE (db.execute ("UPDATE tracks SET path = 'B/renamed.mp3' WHERE id = " + juce::String (trackId)));
    REQUIRE (db.getLastError().isEmpty());

    juce::int64 n = 0;
    REQUIRE (readInt64 (db, "SELECT COUNT(*) FROM tracks", n));
    REQUIRE (n == 1);
    REQUIRE (readInt64 (db, "SELECT COUNT(*) FROM analysis_results", n));
    REQUIRE (n == 1);

    juce::int64 idAfter = 0;
    REQUIRE (readInt64Bound (db, "SELECT id FROM tracks WHERE path = ?", "B/renamed.mp3", idAfter));
    REQUIRE (idAfter == trackId);

    juce::int64 pathCount = 0;
    REQUIRE (readInt64Bound (db, "SELECT COUNT(*) FROM tracks WHERE path = ?", "A/track.mp3", pathCount));
    REQUIRE (pathCount == 0);

    // A analise continua anexada ao mesmo track.
    double bpm = 0.0;
    {
        Statement s;
        REQUIRE (db.prepare ("SELECT bpm FROM analysis_results WHERE track_id = ?", s));
        REQUIRE (s.bindInt64 (1, trackId));
        REQUIRE (s.step());
        bpm = s.columnDouble (0);
        s.reset();
    }
    REQUIRE (bpm == Catch::Approx (128.5));

    // Chave de cache da analise: (content_hash, analyzer_version), nao o path.
    juce::int64 foundId = 0;
    REQUIRE (readInt64Bound2 (db,
        "SELECT t.id FROM tracks t "
        "JOIN analysis_results ar ON ar.track_id = t.id "
        "WHERE t.content_hash = ? AND ar.analyzer_version = ?",
        "hash-estavel", 3, foundId));
    REQUIRE (foundId == trackId);

    db.close();
    file.deleteFile();
}

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include "BeatGrid.h"
#include "LibraryDatabase.h"
#include "LibraryStore.h"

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
    REQUIRE (db.getUserVersion() == LibraryDatabase::schemaVersion);

    db.close();
    file.deleteFile();
}

//==============================================================================
TEST_CASE ("Schema v1: inicializa tabelas, indices, foreign_keys e user_version", "[Database]")
{
    auto file = tempDbFile ("djdeck_schema_test.sqlite");

    LibraryDatabase db;
    REQUIRE (db.open (file));
    REQUIRE (db.getUserVersion() == LibraryDatabase::schemaVersion);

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
    REQUIRE (db2.getUserVersion() == LibraryDatabase::schemaVersion);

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
        REQUIRE (db.getUserVersion() == LibraryDatabase::schemaVersion);

        // Simula um banco de uma versao futura do djdeck.
        REQUIRE (db.execute ("PRAGMA user_version = 99;"));
        REQUIRE (db.getUserVersion() == 99);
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


//==============================================================================
namespace
{
// Helpers para os testes de migracao/biblioteca. Todos os caminhos ficam em
// pastas temporarias — nenhum teste toca no %APPDATA%/djdeck real.

// Cria uma pasta temporaria unica para o teste.
juce::File tempDirForTest (const juce::String& prefix)
{
    juce::Random r;
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory)
                   .getChildFile (prefix + "_" + juce::String (juce::Time::getCurrentTime().toMilliseconds())
                                  + "_" + juce::String (r.nextInt (100000)));
    dir.createDirectory();
    return dir;
}

// Cria um arquivo de áudio placeholder de verdade (vazio). LibraryStore::load()
// mantem apenas entradas cujo arquivo existe no disco, entao os placeholders
// precisam existir para passarem pelo filtro do importador legado.
juce::File placeholderAudioFile (const juce::File& dir, int index)
{
    auto file = dir.getChildFile ("track" + juce::String (index) + ".mp3");
    file.create();
    return file;
}

// Monta 3 faixas com metadados preenchidos e seus arquivos placeholders.
juce::Array<Song> threeSongs (const juce::File& dir)
{
    juce::Array<Song> songs;
    for (int i = 0; i < 3; ++i)
    {
        Song song (placeholderAudioFile (dir, i + 1));
        song.title = "Titulo " + juce::String (i + 1);
        song.artist = "Artista " + juce::String (i + 1);
        song.album = "Album " + juce::String (i + 1);
        song.genre = "Genero " + juce::String (i + 1);
        song.key = juce::String ("C#m") + (i == 0 ? juce::String() : juce::String (i));
        song.year = juce::String (2000 + i);
        song.trackNumber = juce::String (i + 1);
        song.bpm = 120.0 + i;
        song.rating = i + 1;
        song.lengthInSeconds = 100.0 + i;
        songs.add (song);
    }
    return songs;
}

} // namespace

//==============================================================================
TEST_CASE ("Migracao: XML legado com 3 faixas, migrate duas vezes sem duplicar e status not_analyzed", "[Migration][Database]")
{
    const auto dir = tempDirForTest ("djdeck_migration");
    const auto xmlFile = dir.getChildFile ("library.xml");

    const auto songs = threeSongs (dir);
    REQUIRE (LibraryStore::save (songs, xmlFile));

    // O importador legado mantem so entradas cujo arquivo existe no disco.
    const auto loaded = LibraryStore::load (xmlFile);
    REQUIRE (loaded.size() == 3);

    const auto dbFile = tempDbFile ("djdeck_migration_test.sqlite");
    LibraryDatabase db;
    REQUIRE (db.open (dbFile));

    const int imported = db.migrateFromXml (loaded);
    REQUIRE (imported == 3);

    const auto tracks = db.loadTracks();
    REQUIRE (tracks.size() == 3);
    for (const auto& track : tracks)
    {
        REQUIRE (track.trackId > 0);
        REQUIRE (track.contentHash.isEmpty()); // content_hash so vem no pipeline de hash (Task 7)
        REQUIRE (track.analysisStatus == "not_analyzed");
        REQUIRE (track.analysisError.isEmpty());
    }

    // Idempotente: rodar novamente nao duplica e nao reimporta o XML.
    REQUIRE (db.migrateFromXml (loaded) == 0);
    REQUIRE (db.loadTracks().size() == 3);

    db.close();
    dbFile.deleteFile();
}

//==============================================================================
TEST_CASE ("Migracao: falha no meio da transacao faz rollback e zero faixas ficam", "[Migration][Database]")
{
    const auto dir = tempDirForTest ("djdeck_rollback");
    const auto xmlFile = dir.getChildFile ("library.xml");

    const auto songs = threeSongs (dir);
    REQUIRE (LibraryStore::save (songs, xmlFile));
    const auto loaded = LibraryStore::load (xmlFile);
    REQUIRE (loaded.size() == 3);

    const auto dbFile = tempDbFile ("djdeck_rollback_test.sqlite");
    LibraryDatabase db;
    REQUIRE (db.open (dbFile));

    // Gatilho de teste que aborta a insercao da segunda faixa em diante, de
    // forma determinista dentro da transacao de migracao.
    REQUIRE (db.execute (
        "CREATE TEMP TRIGGER abort_migration_test BEFORE INSERT ON tracks "
        "WHEN (SELECT COUNT(*) FROM tracks) > 0 "
        "BEGIN SELECT RAISE (ABORT, 'test abort migration'); END;"));

    const int imported = db.migrateFromXml (loaded);
    REQUIRE (imported == 0);

    // Rollback completo: nem a primeira faixa (ja inserida antes do aborto) permanece.
    REQUIRE (db.loadTracks().isEmpty());

    db.close();
    dbFile.deleteFile();
}

//==============================================================================
TEST_CASE ("Migracao: banco ja contido faixas nao reimporta o XML", "[Migration][Database]")
{
    const auto dir = tempDirForTest ("djdeck_no_reimport");
    const auto xmlFile = dir.getChildFile ("library.xml");

    const auto songs = threeSongs (dir);
    REQUIRE (LibraryStore::save (songs, xmlFile));
    const auto loaded = LibraryStore::load (xmlFile);
    REQUIRE (loaded.size() == 3);

    const auto dbFile = tempDbFile ("djdeck_no_reimport_test.sqlite");
    LibraryDatabase db;
    REQUIRE (db.open (dbFile));

    // Semente: uma faixa ja autoritativa no banco.
    const juce::int64 now = juce::Time::getCurrentTime().toMilliseconds();
    {
        Statement s;
        REQUIRE (db.prepare ("INSERT INTO tracks (path, title, file_size, file_mtime_ms, created_at, updated_at) VALUES (?, ?, ?, ?, ?, ?)", s));
        REQUIRE (s.bindText (1, "PREEXISTING.mp3"));
        REQUIRE (s.bindText (2, "Preexistente"));
        REQUIRE (s.bindInt64 (3, 1234));
        REQUIRE (s.bindInt64 (4, now));
        REQUIRE (s.bindInt64 (5, now));
        REQUIRE (s.bindInt64 (6, now));
        REQUIRE (runDml (s, db));
    }

    REQUIRE (db.migrateFromXml (loaded) == 0);

    const auto tracks = db.loadTracks();
    REQUIRE (tracks.size() == 1);
    REQUIRE (tracks.getReference (0).file.getFileName() == "PREEXISTING.mp3");
    REQUIRE (tracks.getReference (0).title == "Preexistente");

    db.close();
    dbFile.deleteFile();
}

//==============================================================================
TEST_CASE ("Legado: XML corrompido nao trava e devolve biblioteca vazia", "[Database]")
{
    const auto dir = tempDirForTest ("djdeck_corrupt");
    const auto xmlFile = dir.getChildFile ("library.xml");
    xmlFile.replaceWithText ("\x00\x01\x02 lixo de XML <<< invalido @@@ sem fechar tag");

    const auto songs = LibraryStore::load (xmlFile);
    REQUIRE (songs.isEmpty());

    // O arquivo corrompido nao e apagado nem renomeado; o usuario pode reimportar depois.
    REQUIRE (xmlFile.existsAsFile());
}

//==============================================================================
TEST_CASE ("Legado: backup nao destrutivo e sem sobrescrever backup existente", "[Migration][Database]")
{
    const auto dir = tempDirForTest ("djdeck_backup");
    const auto xmlFile = dir.getChildFile ("library.xml");
    xmlFile.replaceWithText ("<djdeckLibrary version=\"1\"></djdeckLibrary>");

    // Primeiro backup: biblioteca.xml.migrated (sem colisao).
    REQUIRE (LibraryStore::backupXmlFile (xmlFile));
    REQUIRE (! xmlFile.existsAsFile());          // fonte movida, conteudo preservado no backup
    const auto firstBackup = dir.getChildFile ("library.xml.migrated");
    REQUIRE (firstBackup.existsAsFile());
    REQUIRE (firstBackup.loadFileAsString().contains ("djdeckLibrary"));

    // Mesmo XML recriado: colide com o backup existente -> library.xml.migrated.1
    xmlFile.replaceWithText ("<djdeckLibrary version=\"1\"></djdeckLibrary>");
    REQUIRE (LibraryStore::getBackupPath (xmlFile).getFileName() == "library.xml.migrated.1");
    REQUIRE (LibraryStore::backupXmlFile (xmlFile));
    REQUIRE (! xmlFile.existsAsFile());
    const auto secondBackup = dir.getChildFile ("library.xml.migrated.1");
    REQUIRE (secondBackup.existsAsFile());
    REQUIRE (firstBackup.existsAsFile());        // backup anterior preservado, nao sobrescrito
    REQUIRE (secondBackup.loadFileAsString().contains ("djdeckLibrary"));

    // Terceira: usa library.xml.migrated.2.
    xmlFile.replaceWithText ("<djdeckLibrary version=\"1\"></djdeckLibrary>");
    REQUIRE (LibraryStore::getBackupPath (xmlFile).getFileName() == "library.xml.migrated.2");
    REQUIRE (LibraryStore::backupXmlFile (xmlFile));
    REQUIRE (dir.getChildFile ("library.xml.migrated.2").existsAsFile());
}

//==============================================================================
TEST_CASE ("Migracao: metadados sobrevivem (title/artist/album/genre/year/track/BPM/key/rating/duracao)", "[Migration][Database]")
{
    const auto dir = tempDirForTest ("djdeck_metadata");
    const auto xmlFile = dir.getChildFile ("library.xml");

    const auto songs = threeSongs (dir);
    REQUIRE (LibraryStore::save (songs, xmlFile));
    const auto loaded = LibraryStore::load (xmlFile);
    REQUIRE (loaded.size() == 3);

    const auto dbFile = tempDbFile ("djdeck_metadata_test.sqlite");
    LibraryDatabase db;
    REQUIRE (db.open (dbFile));
    REQUIRE (db.migrateFromXml (loaded) == 3);

    const auto tracks = db.loadTracks();
    REQUIRE (tracks.size() == 3);

    for (int i = 0; i < 3; ++i)
    {
        const auto& expected = songs.getReference (i);
        const auto& actual = tracks.getReference (i);
        REQUIRE (actual.trackId > 0);
        REQUIRE (actual.file.getFullPathName() == expected.file.getFullPathName());
        REQUIRE (actual.title == expected.title);
        REQUIRE (actual.artist == expected.artist);
        REQUIRE (actual.album == expected.album);
        REQUIRE (actual.genre == expected.genre);
        REQUIRE (actual.year == expected.year);
        REQUIRE (actual.trackNumber == expected.trackNumber);
        REQUIRE (actual.bpm == Catch::Approx (expected.bpm));
        REQUIRE (actual.key == expected.key);
        REQUIRE (actual.rating == expected.rating);
        REQUIRE (actual.lengthInSeconds == Catch::Approx (expected.lengthInSeconds));
        REQUIRE (actual.analysisStatus == "not_analyzed");
        REQUIRE (actual.analysisError.isEmpty());
    }

    db.close();
    dbFile.deleteFile();
}

//==============================================================================
TEST_CASE ("Banco: gravar, reabrir, atualizar metadata e status; analise/grade preservadas", "[Database]")
{
    const auto dbFile = tempDbFile ("djdeck_rw_test.sqlite");
    juce::int64 trackId = -1;

    {
        LibraryDatabase db;
        REQUIRE (db.open (dbFile));

        Song s (juce::File ("A/musica.mp3"));
        s.title = "Titulo original";
        s.artist = "Artista original";
        s.album = "Album";
        s.genre = "Genero";
        s.key = "C";
        s.year = "2020";
        s.trackNumber = "1";
        s.bpm = 128.0;
        s.rating = 4;
        s.lengthInSeconds = 245.5;

        trackId = db.upsertTrack (s);
        REQUIRE (trackId > 0);
        s.trackId = trackId;

        // Um novo track importado inicia como not_analyzed, nunca queued.
        {
            auto t = db.loadTracks();
            REQUIRE (t.size() == 1);
            REQUIRE (t.getReference (0).analysisStatus == "not_analyzed");
        }

        REQUIRE (db.updateAnalysisStatus (trackId, "queued", ""));
    }

    {
        LibraryDatabase db;
        REQUIRE (db.open (dbFile));

        auto t = db.loadTracks();
        REQUIRE (t.size() == 1);
        REQUIRE (t.getReference (0).trackId == trackId);
        REQUIRE (t.getReference (0).title == "Titulo original");
        REQUIRE (t.getReference (0).analysisStatus == "queued");

        // Linhas de analise e grade (como a Task 8 escreveria) existem para o track.
        const juce::int64 now = juce::Time::getCurrentTime().toMilliseconds();
        {
            Statement s;
            REQUIRE (db.prepare (
                "INSERT INTO analysis_results (track_id, analyzer_version, bpm, bpm_confidence, bpm_source, "
                "key_classical, key_camelot, key_confidence, model_id, model_version, completed_at) "
                "VALUES (?, 3, 128.5, 0.9, 'beat_this', 'C major', '8B', 0.95, 'beat_this_small0', '1.0', ?)", s));
            REQUIRE (s.bindInt64 (1, trackId));
            REQUIRE (s.bindInt64 (2, now));
            REQUIRE (runDml (s, db));
        }
        {
            Statement s;
            REQUIRE (db.prepare (
                "INSERT INTO beat_grids (track_id, detected_grid, active_grid, updated_at) VALUES (?, X'0011', X'0011', ?)", s));
            REQUIRE (s.bindInt64 (1, trackId));
            REQUIRE (s.bindInt64 (2, now));
            REQUIRE (runDml (s, db));
        }

        // Atualizacao de metadata nao deve apagar analise nem grade.
        t.getReference (0).title = "Titulo alterado";
        t.getReference (0).genre = "Rock";
        REQUIRE (db.updateTrackMetadata (t.getReference (0)));
        REQUIRE (db.updateAnalysisStatus (trackId, "done", ""));

        auto t2 = db.loadTracks();
        REQUIRE (t2.size() == 1);
        REQUIRE (t2.getReference (0).trackId == trackId);
        REQUIRE (t2.getReference (0).title == "Titulo alterado");
        REQUIRE (t2.getReference (0).artist == "Artista original"); // inalterado
        REQUIRE (t2.getReference (0).genre == "Rock");
        REQUIRE (t2.getReference (0).analysisStatus == "done");
        REQUIRE (t2.getReference (0).analysisError.isEmpty());

        juce::int64 n = 0;
        REQUIRE (readInt64Bound (db, "SELECT COUNT(*) FROM analysis_results WHERE track_id = ?", juce::String (trackId), n));
        REQUIRE (n == 1);
        REQUIRE (readInt64Bound (db, "SELECT COUNT(*) FROM beat_grids WHERE track_id = ?", juce::String (trackId), n));
        REQUIRE (n == 1);

        db.close();
        dbFile.deleteFile();
    }
}

//==============================================================================
TEST_CASE ("Banco: import e reabertura nao submetem faixa a analise automaticamente", "[Database]")
{
    const auto dbFile = tempDbFile ("djdeck_no_analysis_test.sqlite");

    LibraryDatabase db;
    REQUIRE (db.open (dbFile));

    Song s (juce::File ("A/nova.mp3"));
    s.title = "Nova";

    const auto id = db.upsertTrack (s);
    REQUIRE (id > 0);

    auto tracks = db.loadTracks();
    REQUIRE (tracks.size() == 1);
    REQUIRE (tracks.getReference (0).trackId == id);
    REQUIRE (tracks.getReference (0).analysisStatus == "not_analyzed");
    REQUIRE (tracks.getReference (0).analysisError.isEmpty());

    // Reabrir: cache preservado, status nao muda so por reabrir o banco.
    db.close();
    LibraryDatabase db2;
    REQUIRE (db2.open (dbFile));

    tracks = db2.loadTracks();
    REQUIRE (tracks.size() == 1);
    REQUIRE (tracks.getReference (0).analysisStatus == "not_analyzed");

    // Atualizacao de metadata nao altera o status de analise.
    tracks.getReference (0).title = "Renomeada";
    REQUIRE (db2.updateTrackMetadata (tracks.getReference (0)));

    tracks = db2.loadTracks();
    REQUIRE (tracks.getReference (0).analysisStatus == "not_analyzed");
    REQUIRE (tracks.getReference (0).title == "Renomeada");

    db2.close();
    dbFile.deleteFile();
}

//==============================================================================
// Le uma coluna de texto vinculando um texto no parametro 1 (apenas testes).
bool readTextBound (LibraryDatabase& db, const juce::String& sql, const juce::String& bind, juce::String& out)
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
    out = s.columnText (0);
    s.reset();
    return true;
}

//==============================================================================
TEST_CASE ("Upsert: stable track id on conflict after another insert", "[Database]")
{
    auto file = tempDbFile ("djdeck_upsert_stable_id_test.sqlite");
    LibraryDatabase db;
    REQUIRE (db.open (file));

    const juce::String pathA = juce::File ("A/musica.mp3").getFullPathName();

    Song a (juce::File ("A/musica.mp3"));
    a.title = "Faixa A";
    const auto idA = db.upsertTrack (a);
    REQUIRE (idA > 0);

    Song b (juce::File ("B/musica.mp3"));
    b.title = "Faixa B";
    const auto idB = db.upsertTrack (b);
    REQUIRE (idB > 0);
    REQUIRE (idB != idA);

    // Insere outra faixa entre dois upserts de A: last_insert_rowid() nao
    // pode ser usado para resolver o id de uma linha ja existente.
    Song c (juce::File ("C/musica.mp3"));
    c.title = "Faixa C";
    const auto idC = db.upsertTrack (c);
    REQUIRE (idC > 0);
    REQUIRE (idC != idA);
    REQUIRE (idC != idB);

    // Reupsert A (conflito de path): deve retornar o mesmo id estavel.
    const auto idA2 = db.upsertTrack (a);
    REQUIRE (idA2 == idA);

    // Confere contra o banco de verdade.
    juce::int64 realId = 0;
    REQUIRE (readInt64Bound (db, "SELECT id FROM tracks WHERE path = ?", pathA, realId));
    REQUIRE (realId == idA);
    REQUIRE (realId == idA2);

    db.close();
    file.deleteFile();
}

//==============================================================================
TEST_CASE ("Upsert: content hash preserved when empty, writable when non-empty", "[Database]")
{
    auto file = tempDbFile ("djdeck_upsert_hash_test.sqlite");
    LibraryDatabase db;
    REQUIRE (db.open (file));

    const juce::String pathA = juce::File ("A/musica.mp3").getFullPathName();
    Song s (juce::File ("A/musica.mp3"));
    s.title = "Faixa";
    s.contentHash = "hash-real-123";
    const auto id = db.upsertTrack (s);
    REQUIRE (id > 0);

    juce::String stored;
    REQUIRE (readTextBound (db, "SELECT content_hash FROM tracks WHERE path = ?", pathA, stored));
    REQUIRE (stored == "hash-real-123");

    // Upsert com hash vazio na memoria: nao deve apagar o hash armazenado.
    Song s2 (juce::File ("A/musica.mp3"));
    s2.title = "Faixa alterada";
    s2.contentHash = "";
    REQUIRE (db.upsertTrack (s2) == id);
    REQUIRE (readTextBound (db, "SELECT content_hash FROM tracks WHERE path = ?", pathA, stored));
    REQUIRE (stored == "hash-real-123");

    // Upsert com hash novo nao vazio: deve sobrescrever.
    Song s3 (juce::File ("A/musica.mp3"));
    s3.contentHash = "hash-novo-456";
    REQUIRE (db.upsertTrack (s3) == id);
    REQUIRE (readTextBound (db, "SELECT content_hash FROM tracks WHERE path = ?", pathA, stored));
    REQUIRE (stored == "hash-novo-456");

    // updateTrackMetadata com hash vazio tambem preserva o armazenado.
    Song s4 (juce::File ("A/musica.mp3"));
    s4.trackId = id;
    s4.contentHash = "";
    REQUIRE (db.updateTrackMetadata (s4));
    REQUIRE (readTextBound (db, "SELECT content_hash FROM tracks WHERE path = ?", pathA, stored));
    REQUIRE (stored == "hash-novo-456");

    db.close();
    file.deleteFile();
}

//==============================================================================
TEST_CASE ("replaceTracks: transaction failure rolls back, no partial tracks survive", "[Database]")
{
    auto file = tempDbFile ("djdeck_replace_rollback_test.sqlite");
    LibraryDatabase db;
    REQUIRE (db.open (file));

    // Gatilho que aborta a segunda insercao, de forma deterministica.
    REQUIRE (db.execute (
        "CREATE TEMP TRIGGER abort_replace_test BEFORE INSERT ON tracks "
        "WHEN (SELECT COUNT(*) FROM tracks) > 0 "
        "BEGIN SELECT RAISE (ABORT, 'test abort replace'); END;"));

    Song a (juce::File ("A/musica.mp3"));
    a.title = "Faixa A";
    Song b (juce::File ("B/musica.mp3"));
    b.title = "Faixa B";

    juce::Array<Song> songs;
    songs.add (a);
    songs.add (b);

    REQUIRE (! db.replaceTracks (songs));

    // Rollback completo: nada sobrevive.
    juce::int64 n = 0;
    REQUIRE (readInt64 (db, "SELECT COUNT(*) FROM tracks", n));
    REQUIRE (n == 0);

    db.close();
    file.deleteFile();
}

//==============================================================================
TEST_CASE ("replaceTracks: happy path replaces the whole playlist", "[Database]")
{
    auto file = tempDbFile ("djdeck_replace_ok_test.sqlite");
    LibraryDatabase db;
    REQUIRE (db.open (file));

    // Semente: faixa ja existente que deve ser removida (nao esta na nova lista).
    {
        Statement s;
        REQUIRE (db.prepare ("INSERT INTO tracks (path, title, file_size, file_mtime_ms, created_at, updated_at) VALUES (?, ?, ?, ?, ?, ?)", s));
        REQUIRE (s.bindText (1, "OLD/musica.mp3"));
        REQUIRE (s.bindText (2, "Antiga"));
        REQUIRE (s.bindInt64 (3, 100));
        REQUIRE (s.bindInt64 (4, 1));
        REQUIRE (s.bindInt64 (5, 1));
        REQUIRE (s.bindInt64 (6, 1));
        REQUIRE (runDml (s, db));
    }

    Song a (juce::File ("A/musica.mp3"));
    a.title = "Faixa A";
    Song b (juce::File ("B/musica.mp3"));
    b.title = "Faixa B";

    juce::Array<Song> songs;
    songs.add (a);
    songs.add (b);

    REQUIRE (db.replaceTracks (songs));

    juce::int64 n = 0;
    REQUIRE (readInt64 (db, "SELECT COUNT(*) FROM tracks", n));
    REQUIRE (n == 2);

    juce::int64 oldCount = 0;
    REQUIRE (readInt64Bound (db, "SELECT COUNT(*) FROM tracks WHERE path = ?", "OLD/musica.mp3", oldCount));
    REQUIRE (oldCount == 0);

    db.close();
    file.deleteFile();
}

//==============================================================================
// ============ Task 6: persisticao de grades de batida (RED-GREEN) ============

namespace
{
// Helpers locais para grades de teste (separados de tests/test_beat_grid.cpp).
BeatGrid gridDetected()
{
    BeatGrid grid;
    grid.mode = BeatGridMode::linear;
    grid.source = BeatGridSource::detected;
    grid.bpm = 120.0;
    grid.confidence = 0.9;
    grid.firstDownbeatMs = 0;
    grid.gridOffsetMs = 0;
    grid.downbeatShiftBeats = 0;
    grid.beatTimesMs.addArray ({ 0, 500, 1000, 1500, 2000 });
    grid.downbeatFlags.addArray ({ true, false, false, false, false });
    return grid;
}

BeatGrid gridActiveUserEdited()
{
    auto g = gridDetected();
    g.source = BeatGridSource::userEdited;
    g.firstDownbeatMs = 500;
    g.downbeatFlags.set (1, true);
    g.downbeatFlags.set (0, false);
    return g;
}

void requireSameGrid (const BeatGrid& expected, const BeatGrid& actual)
{
    REQUIRE (actual.mode == expected.mode);
    REQUIRE (actual.source == expected.source);
    REQUIRE (actual.bpm == Catch::Approx (expected.bpm));
    REQUIRE (actual.confidence == Catch::Approx (expected.confidence));
    REQUIRE (actual.firstDownbeatMs == expected.firstDownbeatMs);
    REQUIRE (actual.gridOffsetMs == expected.gridOffsetMs);
    REQUIRE (actual.downbeatShiftBeats == expected.downbeatShiftBeats);
    REQUIRE (actual.beatTimesMs.size() == expected.beatTimesMs.size());
    for (int i = 0; i < expected.beatTimesMs.size(); ++i)
        REQUIRE (actual.beatTimesMs[i] == expected.beatTimesMs[i]);
    REQUIRE (actual.downbeatFlags.size() == expected.downbeatFlags.size());
    for (int i = 0; i < expected.downbeatFlags.size(); ++i)
        REQUIRE (actual.downbeatFlags[i] == expected.downbeatFlags[i]);
}

juce::int64 insertTrack (LibraryDatabase& db, const juce::String& path)
{
    Song s { juce::File (path) };
    s.title = "Faixa";
    const auto id = db.upsertTrack (s);
    REQUIRE (id > 0);
    return id;
}

bool readBeatGridBlob (LibraryDatabase& db, juce::int64 trackId,
                       int column, juce::MemoryBlock& out)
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

TEST_CASE ("Statement::bindBlob grava e le um blob com columnBlob", "[Database]")
{
    auto file = tempDbFile ("djdeck_bindblob_test.sqlite");
    LibraryDatabase db;
    REQUIRE (db.open (file));

    Statement s;
    REQUIRE (db.prepare ("SELECT ? AS b", s));

    juce::MemoryBlock blob;
    blob.append ("binario", 7);
    REQUIRE (s.bindBlob (1, blob));
    REQUIRE (s.step());
    auto back = s.columnBlob (0);
    REQUIRE (back.getSize() == 7);
    REQUIRE (std::memcmp (back.getData(), blob.getData(), 7) == 0);
    s.reset();

    db.close();
    file.deleteFile();
}

TEST_CASE ("loadBeatGrids falha quando nao existe linha para o track", "[Database]")
{
    auto file = tempDbFile ("djdeck_loadgrid_test.sqlite");
    LibraryDatabase db;
    REQUIRE (db.open (file));

    const auto trackId = insertTrack (db, "A/track.mp3");

    BeatGrid d{}, a{};
    d.bpm = 42.0; // sentinor: nao deve ser sobrescrito quando nao ha linha
    REQUIRE (! db.loadBeatGrids (trackId, d, a));
    REQUIRE (d.bpm == Catch::Approx (42.0)); // saida inalterada

    db.close();
    file.deleteFile();
}

TEST_CASE ("saveBeatGrids e loadBeatGrids leem e escrevem detected e active separadamente", "[Database]")
{
    auto file = tempDbFile ("djdeck_savegrid_test.sqlite");
    LibraryDatabase db;
    REQUIRE (db.open (file));

    const auto trackId = insertTrack (db, "A/track.mp3");

    const auto detected = gridDetected();
    const auto active = gridActiveUserEdited();

    REQUIRE (db.saveBeatGrids (trackId, detected, active));

    BeatGrid d2{}, a2{};
    REQUIRE (db.loadBeatGrids (trackId, d2, a2));
    REQUIRE (d2.isValid());
    REQUIRE (a2.isValid());
    requireSameGrid (detected, d2);
    requireSameGrid (active, a2);

    // detected e active sao registros separados: editar active nao altera detected.
    auto activeModified = active;
    activeModified.firstDownbeatMs = 999;
    REQUIRE (db.saveActiveBeatGrid (trackId, activeModified));

    BeatGrid d3{}, a3{};
    REQUIRE (db.loadBeatGrids (trackId, d3, a3));
    requireSameGrid (detected, d3); // detected preservado
    REQUIRE (a3.firstDownbeatMs == 999); // active alterado

    db.close();
    file.deleteFile();
}

TEST_CASE ("saveActiveBeatGrid nao modifica detected_grid e falha em linha inexistente", "[Database]")
{
    auto file = tempDbFile ("djdeck_saveactive_test.sqlite");
    LibraryDatabase db;
    REQUIRE (db.open (file));

    const auto trackId = insertTrack (db, "A/track.mp3");
    const auto detected = gridDetected();
    const auto active = gridActiveUserEdited();
    REQUIRE (db.saveBeatGrids (trackId, detected, active));

    // Atualiza so o active.
    auto activeNew = active;
    activeNew.firstDownbeatMs = 777;
    REQUIRE (db.saveActiveBeatGrid (trackId, activeNew));

    BeatGrid d2{}, a2{};
    REQUIRE (db.loadBeatGrids (trackId, d2, a2));
    requireSameGrid (detected, d2);       // detected intacto
    REQUIRE (a2.firstDownbeatMs == 777); // active atualizado

    // Linha inexistente: saveActiveBeatGrid reporta falha (nenhuma linha atualizada).
    REQUIRE (! db.saveActiveBeatGrid (99999, activeNew));

    db.close();
    file.deleteFile();
}

TEST_CASE ("replaceDetectedBeatGrid preserva active userEdited na reanalise", "[Database]")
{
    auto file = tempDbFile ("djdeck_replacedetected_test.sqlite");
    LibraryDatabase db;
    REQUIRE (db.open (file));

    const auto trackId = insertTrack (db, "A/track.mp3");
    const auto detected = gridDetected();
    const auto activeUserEdited = gridActiveUserEdited();
    REQUIRE (db.saveBeatGrids (trackId, detected, activeUserEdited));

    // Nova detecao (reanalise).
    auto newlyDetected = gridDetected();
    newlyDetected.bpm = 140.0;
    newlyDetected.confidence = 0.8;
    newlyDetected.beatTimesMs.clear();
    newlyDetected.beatTimesMs.addArray ({ 0, 428, 857, 1285 });
    newlyDetected.downbeatFlags.clear();
    newlyDetected.downbeatFlags.addArray ({ true, false, false, false });
    newlyDetected.firstDownbeatMs = 0;

    REQUIRE (db.replaceDetectedBeatGrid (trackId, newlyDetected));

    // detected substituto; active userEdited preservado byte a byte.
    BeatGrid d2{}, a2{};
    REQUIRE (db.loadBeatGrids (trackId, d2, a2));
    requireSameGrid (newlyDetected, d2);
    requireSameGrid (activeUserEdited, a2); // active manual nao foi apagado

    db.close();
    file.deleteFile();
}

TEST_CASE ("replaceDetectedBeatGrid deriva active Linear quando nao ha active userEdited", "[Database]")
{
    auto file = tempDbFile ("djdeck_replacedetected2_test.sqlite");
    LibraryDatabase db;
    REQUIRE (db.open (file));

    const auto trackId = insertTrack (db, "A/track.mp3");
    const auto detected = gridDetected();
    // active nao e userEdited (source = detected): deve ser substituida na reanalise.
    auto activeDetected = gridDetected();
    activeDetected.source = BeatGridSource::detected;
    REQUIRE (db.saveBeatGrids (trackId, detected, activeDetected));

    auto newlyDetected = gridDetected();
    newlyDetected.bpm = 140.0;
    newlyDetected.beatTimesMs.clear();
    newlyDetected.beatTimesMs.addArray ({ 0, 428, 857, 1285 });
    newlyDetected.downbeatFlags.clear();
    newlyDetected.downbeatFlags.addArray ({ true, false, false, false });
    newlyDetected.firstDownbeatMs = 0;

    REQUIRE (db.replaceDetectedBeatGrid (trackId, newlyDetected));

    BeatGrid d2{}, a2{};
    REQUIRE (db.loadBeatGrids (trackId, d2, a2));
    requireSameGrid (newlyDetected, d2);
    // active derivada Linear do novo detected, com source = detected.
    REQUIRE (a2.isValid());
    REQUIRE (a2.mode == BeatGridMode::linear);
    REQUIRE (a2.source == BeatGridSource::detected);
    REQUIRE (a2.bpm == Catch::Approx (140.0));

    db.close();
    file.deleteFile();
}

TEST_CASE ("replaceDetectedBeatGrid sem linha existente cria active Linear a partir do detected", "[Database]")
{
    auto file = tempDbFile ("djdeck_replacedetected3_test.sqlite");
    LibraryDatabase db;
    REQUIRE (db.open (file));

    const auto trackId = insertTrack (db, "A/track.mp3");
    // Nenhuma linha em beat_grids ainda.

    auto newlyDetected = gridDetected();
    newlyDetected.bpm = 140.0;
    newlyDetected.beatTimesMs.clear();
    newlyDetected.beatTimesMs.addArray ({ 0, 428, 857, 1285 });
    newlyDetected.downbeatFlags.clear();
    newlyDetected.downbeatFlags.addArray ({ true, false, false, false });
    newlyDetected.firstDownbeatMs = 0;

    REQUIRE (db.replaceDetectedBeatGrid (trackId, newlyDetected));

    BeatGrid d2{}, a2{};
    REQUIRE (db.loadBeatGrids (trackId, d2, a2));
    requireSameGrid (newlyDetected, d2);
    REQUIRE (a2.isValid());
    REQUIRE (a2.mode == BeatGridMode::linear);
    REQUIRE (a2.source == BeatGridSource::detected);
    REQUIRE (a2.bpm == Catch::Approx (140.0));

    db.close();
    file.deleteFile();
}

TEST_CASE ("replaceDetectedBeatGrid e transacional: falha na escrita nao deixa saida parcial", "[Database]")
{
    auto file = tempDbFile ("djdeck_replacedetected_tx_test.sqlite");
    LibraryDatabase db;
    REQUIRE (db.open (file));

    const auto trackId = insertTrack (db, "A/track.mp3");
    const auto detected = gridDetected();
    const auto activeUserEdited = gridActiveUserEdited();
    REQUIRE (db.saveBeatGrids (trackId, detected, activeUserEdited));

    // Gatilho que faz o UPSERT de beat_grids falhar.
    REQUIRE (db.execute (
        "CREATE TEMP TRIGGER abort_replace_detected BEFORE INSERT ON beat_grids "
        "WHEN (SELECT COUNT(*) FROM beat_grids) > 0 "
        "BEGIN SELECT RAISE (ABORT, 'test abort replace detected'); END;"));

    auto newlyDetected = gridDetected();
    newlyDetected.bpm = 140.0;

    REQUIRE (! db.replaceDetectedBeatGrid (trackId, newlyDetected));

    // Rollback: linha anterior inalterada.
    BeatGrid d2{}, a2{};
    REQUIRE (db.loadBeatGrids (trackId, d2, a2));
    requireSameGrid (detected, d2);
    requireSameGrid (activeUserEdited, a2);

    db.close();
    file.deleteFile();
}

//==============================================================================
// ============ Task 9, Step 4: persistencia dos picos de waveform ============
//
// O blob "jatm" gravado pela analise tem de voltar do banco IDENTICO: e ele
// que o AudioThumbnail::loadFrom() consome para desenhar a waveform sem
// decodificar o arquivo. Um blob corrompido na transacao so apareceria como
// "waveform vazia" em runtime — e o gate que evita isso.

namespace
{
// Resultado de analise sintetico, com uma waveform (blob "jatm") e uma grade
// valida: e o minimo que persistAnalysisResult exige.
AnalysisResult syntheticAnalysisResult (juce::int64 trackId, const juce::String& path)
{
    AnalysisResult result;
    result.trackId = trackId;
    result.filePath = path;
    result.contentHash = "hash-de-teste";
    result.bpm = 128.0;
    result.bpmConfidence = 0.9;
    result.bpmSource = "beat_this_ml";
    result.keyClassical = "C major";
    result.keyCamelot = "8B";
    result.keyConfidence = 0.8;

    result.beatGrid.mode = BeatGridMode::dynamic;
    result.beatGrid.source = BeatGridSource::detected;
    result.beatGrid.bpm = 128.0;
    result.beatGrid.confidence = 0.9;
    result.beatGrid.beatTimesMs.addArray ({ 0, 469, 938, 1406 });
    result.beatGrid.downbeatFlags.addArray ({ true, false, false, false });

    result.waveformSamplesPerPoint = 1024;
    result.waveformNumChannels = 2;
    result.waveformSampleRate = 44100;
    result.waveformTotalSamples = 4096;

    // Blob "jatm" sintetico: cabecalho magico + alguns bytes de dados.
    juce::MemoryBlock peaks;
    peaks.append ("jatm", 4);
    for (int i = 0; i < 64; ++i)
        peaks.append (&i, sizeof (i));
    result.waveformPeaks = peaks;

    return result;
}
} // namespace

TEST_CASE ("persistAnalysisResult grava a waveform e loadWaveformLevels devolve o blob byte a byte",
           "[Database][Waveform]")
{
    auto file = tempDbFile ("djdeck_waveform_levels_test.sqlite");
    LibraryDatabase db;
    REQUIRE (db.open (file));

    const auto trackId = insertTrack (db, "A/track.mp3");
    const auto result = syntheticAnalysisResult (trackId, "A/track.mp3");

    AnalysisCacheKey cacheKey;
    cacheKey.fileSize = 1024;
    cacheKey.fileMtimeMs = 1000;
    cacheKey.analyzerVersion = 1;
    cacheKey.modelId = "beat_this_small0";
    cacheKey.modelVersion = "1";

    REQUIRE (db.persistAnalysisResult (trackId, result, cacheKey));

    // O blob volta IDENTICO: e o contrato que o AudioThumbnail consome.
    juce::MemoryBlock loaded;
    REQUIRE (db.loadWaveformLevels (trackId, 1024, loaded));
    REQUIRE (loaded.getSize() == result.waveformPeaks.getSize());
    REQUIRE (loaded == result.waveformPeaks);

    // Um nivel que nao foi gravado nao devolve nada (a resolucao decide).
    juce::MemoryBlock otherLevel;
    REQUIRE (! db.loadWaveformLevels (trackId, 2048, otherLevel));
    REQUIRE (otherLevel.getSize() == 0);

    // Uma faixa sem analise nao tem waveform.
    const auto otherTrackId = insertTrack (db, "B/outra.mp3");
    juce::MemoryBlock missing;
    REQUIRE (! db.loadWaveformLevels (otherTrackId, 1024, missing));

    db.close();
    file.deleteFile();
}

TEST_CASE ("persistAnalysisResult sem waveform nao persiste nada (transacao abortada)",
           "[Database][Waveform]")
{
    auto file = tempDbFile ("djdeck_waveform_levels_tx_test.sqlite");
    LibraryDatabase db;
    REQUIRE (db.open (file));

    const auto trackId = insertTrack (db, "A/track.mp3");
    auto result = syntheticAnalysisResult (trackId, "A/track.mp3");
    result.waveformPeaks = juce::MemoryBlock(); // sem waveform: invalido

    AnalysisCacheKey cacheKey;
    REQUIRE (! db.persistAnalysisResult (trackId, result, cacheKey));

    // Nada foi gravado: nem a waveform, nem o resultado da analise.
    juce::MemoryBlock loaded;
    REQUIRE (! db.loadWaveformLevels (trackId, 1024, loaded));

    AnalysisResult persisted;
    REQUIRE (! db.loadAnalysisResult (trackId, persisted));

    db.close();
    file.deleteFile();
}

//==============================================================================
// ============ Task 3 (P0): a grade Dynamic detectada e a ativa por omissao ===

namespace
{
// Chave de cache sintetica para os testes de persistencia da analise.
AnalysisCacheKey syntheticCacheKey()
{
    AnalysisCacheKey cacheKey;
    cacheKey.fileSize = 1024;
    cacheKey.fileMtimeMs = 1000;
    cacheKey.analyzerVersion = 1;
    cacheKey.modelId = "beat_this_small0";
    cacheKey.modelVersion = "1";
    return cacheKey;
}
} // namespace

//------------------------------------------------------------------------------
TEST_CASE ("replaceDetectedBeatGrid usa active Dynamic detectada quando nao ha active userEdited",
           "[Database][BeatGridPersistence]")
{
    auto file = tempDbFile ("djdeck_replacedetected2_test.sqlite");
    LibraryDatabase db;
    REQUIRE (db.open (file));

    const auto trackId = insertTrack (db, "A/track.mp3");
    const auto detected = gridDetected();

    // active nao e userEdited (source = detected): deve ser substituida na reanalise.
    auto activeDetected = gridDetected();
    activeDetected.source = BeatGridSource::detected;
    REQUIRE (db.saveBeatGrids (trackId, detected, activeDetected));

    auto newlyDetected = gridDetected();
    newlyDetected.mode = BeatGridMode::dynamic;
    newlyDetected.bpm = 140.0;
    newlyDetected.beatTimesMs.clear();
    newlyDetected.beatTimesMs.addArray ({ 0, 428, 857, 1285 });
    newlyDetected.downbeatFlags.clear();
    newlyDetected.downbeatFlags.addArray ({ true, false, false, false });
    newlyDetected.firstDownbeatMs = 0;

    REQUIRE (db.replaceDetectedBeatGrid (trackId, newlyDetected));

    BeatGrid d2{}, a2{};
    REQUIRE (db.loadBeatGrids (trackId, d2, a2));
    requireSameGrid (newlyDetected, d2);

    // A grade ativa nao-manual tem de ser exatamente a Dynamic detectada:
    // os timestamps ML nao podem ser reconstruidos como uma grade Linear.
    REQUIRE (a2.isValid());
    REQUIRE (a2.mode == BeatGridMode::dynamic);
    REQUIRE (a2.source == BeatGridSource::detected);
    REQUIRE (a2.bpm == Catch::Approx (140.0));
    REQUIRE (a2.beatTimesMs == newlyDetected.beatTimesMs);

    db.close();
    file.deleteFile();
}

//------------------------------------------------------------------------------
TEST_CASE ("replaceDetectedBeatGrid sem linha existente cria active Dynamic a partir do detected",
           "[Database][BeatGridPersistence]")
{
    auto file = tempDbFile ("djdeck_replacedetected3_test.sqlite");
    LibraryDatabase db;
    REQUIRE (db.open (file));

    const auto trackId = insertTrack (db, "A/track.mp3");
    // Nenhuma linha em beat_grids ainda.

    auto newlyDetected = gridDetected();
    newlyDetected.mode = BeatGridMode::dynamic;
    newlyDetected.bpm = 140.0;
    newlyDetected.beatTimesMs.clear();
    newlyDetected.beatTimesMs.addArray ({ 0, 428, 857, 1285 });
    newlyDetected.downbeatFlags.clear();
    newlyDetected.downbeatFlags.addArray ({ true, false, false, false });
    newlyDetected.firstDownbeatMs = 0;

    REQUIRE (db.replaceDetectedBeatGrid (trackId, newlyDetected));

    BeatGrid d2{}, a2{};
    REQUIRE (db.loadBeatGrids (trackId, d2, a2));
    requireSameGrid (newlyDetected, d2);
    REQUIRE (a2.isValid());
    REQUIRE (a2.mode == BeatGridMode::dynamic);
    REQUIRE (a2.source == BeatGridSource::detected);
    REQUIRE (a2.bpm == Catch::Approx (140.0));
    REQUIRE (a2.beatTimesMs == newlyDetected.beatTimesMs);

    db.close();
    file.deleteFile();
}

//------------------------------------------------------------------------------
TEST_CASE ("persistAnalysisResult ativa a grade Dynamic detectada quando nao ha active anterior",
           "[Database][BeatGridPersistence]")
{
    auto file = tempDbFile ("djdeck_persist_dynamic_active.sqlite");
    LibraryDatabase db;
    REQUIRE (db.open (file));

    const auto trackId = insertTrack (db, "A/track.mp3");
    const auto result = syntheticAnalysisResult (trackId, "A/track.mp3");
    REQUIRE (db.persistAnalysisResult (trackId, result, syntheticCacheKey()));

    BeatGrid detected{}, active{};
    REQUIRE (db.loadBeatGrids (trackId, detected, active));
    requireSameGrid (result.beatGrid, detected);
    requireSameGrid (result.beatGrid, active);
    REQUIRE (active.mode == BeatGridMode::dynamic);
    REQUIRE (active.source == BeatGridSource::detected);

    juce::MemoryBlock detectedBlob, activeBlob;
    REQUIRE (readBeatGridBlob (db, trackId, 0, detectedBlob));
    REQUIRE (readBeatGridBlob (db, trackId, 1, activeBlob));
    REQUIRE (detectedBlob == activeBlob);

    db.close();
    file.deleteFile();
}

//------------------------------------------------------------------------------
TEST_CASE ("persistAnalysisResult preserva active userEdited byte a byte",
           "[Database][BeatGridPersistence]")
{
    auto file = tempDbFile ("djdeck_persist_user_edited.sqlite");
    LibraryDatabase db;
    REQUIRE (db.open (file));

    const auto trackId = insertTrack (db, "A/track.mp3");
    const auto initial = syntheticAnalysisResult (trackId, "A/track.mp3");
    REQUIRE (db.persistAnalysisResult (trackId, initial, syntheticCacheKey()));

    auto manual = initial.beatGrid;
    manual.source = BeatGridSource::userEdited;
    manual.firstDownbeatMs = 938;
    REQUIRE (db.saveActiveBeatGrid (trackId, manual));

    // Reescreve o blob cru com um byte reservado diferente: o decoder ignora
    // este byte, mas ele continua a fazer parte do blob persistido. Se o
    // persistir fizer decode->encode, este byte e perdido.
    auto manualBlob = encodeBeatGrid (manual);
    auto* raw = static_cast<juce::uint8*> (manualBlob.getData());
    raw[7] = 0x7f;
    REQUIRE (db.execute ("UPDATE beat_grids SET active_grid = X'"
                         + blobToHex (manualBlob) + "' WHERE track_id = "
                         + juce::String (trackId)));

    juce::MemoryBlock activeBefore;
    REQUIRE (readBeatGridBlob (db, trackId, 1, activeBefore));

    auto reanalysed = initial;
    reanalysed.bpm = 140.0;
    reanalysed.bpmConfidence = 0.8;
    reanalysed.beatGrid.bpm = 140.0;
    reanalysed.beatGrid.beatTimesMs.clear();
    reanalysed.beatGrid.beatTimesMs.addArray ({ 0, 428, 857, 1285 });
    reanalysed.beatGrid.downbeatFlags.clear();
    reanalysed.beatGrid.downbeatFlags.addArray ({ true, false, false, false });
    REQUIRE (db.persistAnalysisResult (trackId, reanalysed, syntheticCacheKey()));

    juce::MemoryBlock activeAfter;
    REQUIRE (readBeatGridBlob (db, trackId, 1, activeAfter));
    REQUIRE (activeAfter == activeBefore);
    REQUIRE (activeAfter.getSize() == activeBefore.getSize());

    BeatGrid detected{}, active{};
    REQUIRE (db.loadBeatGrids (trackId, detected, active));
    requireSameGrid (reanalysed.beatGrid, detected);
    REQUIRE (active.source == BeatGridSource::userEdited);
    REQUIRE (active.firstDownbeatMs == 938);

    db.close();
    file.deleteFile();
}

//------------------------------------------------------------------------------
TEST_CASE ("persistAnalysisResult substitui active automatica pela Dynamic detectada",
           "[Database][BeatGridPersistence]")
{
    auto file = tempDbFile ("djdeck_persist_auto_active.sqlite");
    LibraryDatabase db;
    REQUIRE (db.open (file));

    const auto trackId = insertTrack (db, "A/track.mp3");
    const auto initial = syntheticAnalysisResult (trackId, "A/track.mp3");
    REQUIRE (db.persistAnalysisResult (trackId, initial, syntheticCacheKey()));

    auto reanalysed = initial;
    reanalysed.bpm = 140.0;
    reanalysed.beatGrid.bpm = 140.0;
    reanalysed.beatGrid.beatTimesMs.clear();
    reanalysed.beatGrid.beatTimesMs.addArray ({ 0, 428, 857, 1285 });
    reanalysed.beatGrid.downbeatFlags.clear();
    reanalysed.beatGrid.downbeatFlags.addArray ({ true, false, false, false });
    REQUIRE (db.persistAnalysisResult (trackId, reanalysed, syntheticCacheKey()));

    BeatGrid detected{}, active{};
    REQUIRE (db.loadBeatGrids (trackId, detected, active));
    requireSameGrid (reanalysed.beatGrid, detected);
    requireSameGrid (reanalysed.beatGrid, active);
    REQUIRE (active.mode == BeatGridMode::dynamic);
    REQUIRE (active.source == BeatGridSource::detected);

    db.close();
    file.deleteFile();
}

//------------------------------------------------------------------------------
TEST_CASE ("persistAnalysisResult sem grade nova nao combina BPM fallback com grade anterior",
           "[Database][BeatGridPersistence]")
{
    auto file = tempDbFile ("djdeck_persist_invalid_grid.sqlite");
    LibraryDatabase db;
    REQUIRE (db.open (file));

    const auto trackId = insertTrack (db, "A/track.mp3");
    const auto initial = syntheticAnalysisResult (trackId, "A/track.mp3");
    REQUIRE (db.persistAnalysisResult (trackId, initial, syntheticCacheKey()));

    juce::MemoryBlock detectedBefore, activeBefore;
    REQUIRE (readBeatGridBlob (db, trackId, 0, detectedBefore));
    REQUIRE (readBeatGridBlob (db, trackId, 1, activeBefore));

    auto fallback = initial;
    fallback.bpm = 170.0;
    fallback.bpmConfidence = 0.2;
    fallback.bpmSource = "fallback_dsp";
    fallback.beatGrid = BeatGrid{};
    fallback.keyClassical = "D minor";
    fallback.keyCamelot = "7A";
    fallback.keyConfidence = 0.7;
    REQUIRE (db.persistAnalysisResult (trackId, fallback, syntheticCacheKey()));

    // O par BPM/confianca anterior continua a ser o que corresponde a grade
    // persistida: um BPM novo sem grade criaria uma leitura incoerente.
    AnalysisResult persisted;
    REQUIRE (db.loadAnalysisResult (trackId, persisted));
    REQUIRE (persisted.bpm == Catch::Approx (128.0));
    REQUIRE (persisted.bpmConfidence == Catch::Approx (0.9));
    REQUIRE (persisted.bpmSource == "beat_this_ml");

    // O resto da analise nova tem de ser persistido normalmente.
    REQUIRE (persisted.keyClassical == "D minor");
    REQUIRE (persisted.keyCamelot == "7A");

    BeatGrid detected{}, active{};
    REQUIRE (db.loadBeatGrids (trackId, detected, active));
    requireSameGrid (initial.beatGrid, detected);
    requireSameGrid (initial.beatGrid, active);

    juce::MemoryBlock detectedAfter, activeAfter;
    REQUIRE (readBeatGridBlob (db, trackId, 0, detectedAfter));
    REQUIRE (readBeatGridBlob (db, trackId, 1, activeAfter));
    REQUIRE (detectedBefore == detectedAfter);
    REQUIRE (activeBefore == activeAfter);

    const auto tracks = db.loadTracks();
    REQUIRE (tracks.size() == 1);
    REQUIRE (tracks[0].bpm == Catch::Approx (128.0));

    db.close();
    file.deleteFile();
}

//------------------------------------------------------------------------------
// ============ A4 (plano de correcoes 2026-12-28): a linha mista ============
//
// Reanalise de um ficheiro ALTERADO que nao devolve grade nova: o par
// BPM/grade anterior descreve OUTRO conteudo. Guardalo ao lado do
// hash/waveform/tom novos criava a linha mista — e a cache
// (hasReusableAnalysis) congelava-a como reutilizavel para sempre, com o
// callback tardio do deck a aplicar BPM novo + grade antiga.
//
// A regra da correccao: a preservacao so e coerente quando ha evidencia
// de que o conteudo e o MESMO (hash persistido == hash novo, ambos
// conhecidos). Hash vazio de qualquer lado = sem evidencia: vale a regra
// M7 (reanalise sem grade nao destroi a linha existente).

TEST_CASE ("A4-mista: conteudo alterado + reanalise sem grade removem a grade antiga e persistem o BPM novo",
           "[Database][BeatGridPersistence][A4-mista]")
{
    auto file = tempDbFile ("djdeck_a4_mista.sqlite");
    LibraryDatabase db;
    REQUIRE (db.open (file));

    // Faixa com hash conhecido desde a importacao.
    Song s { juce::File ("A/track.mp3") };
    s.title = "Faixa A4";
    s.contentHash = "hashA";
    const auto trackId = db.upsertTrack (s);
    REQUIRE (trackId > 0);

    // 1a analise: grade valida + hash A.
    auto first = syntheticAnalysisResult (trackId, "A/track.mp3");
    first.contentHash = "hashA";
    auto keyA = syntheticCacheKey ();
    keyA.contentHash = "hashA";
    REQUIRE (db.persistAnalysisResult (trackId, first, keyA));

    BeatGrid detectedBefore{}, activeBefore{};
    REQUIRE (db.loadBeatGrids (trackId, detectedBefore, activeBefore));

    // O ficheiro muda de bytes (tamanho/mtime/hash novos): nova analise
    // SEM grade (fallback DSP), BPM e tom do conteudo NOVO.
    auto second = syntheticAnalysisResult (trackId, "A/track.mp3");
    second.contentHash = "hashB";
    second.bpm = 90.0;
    second.bpmConfidence = 0.3;
    second.bpmSource = "fallback_dsp";
    second.beatGrid = BeatGrid{};
    second.keyClassical = "D minor";
    second.keyCamelot = "7A";
    auto keyB = syntheticCacheKey ();
    keyB.fileSize = 2048;
    keyB.fileMtimeMs = 2000;
    keyB.contentHash = "hashB";
    REQUIRE (db.persistAnalysisResult (trackId, second, keyB));

    // COERENCIA: o BPM persistido e o do conteudo NOVO (90), nao o par
    // antigo preservado sem evidencia de que a grade ainda vale.
    AnalysisResult persisted;
    REQUIRE (db.loadAnalysisResult (trackId, persisted));
    REQUIRE (persisted.bpm == Catch::Approx (90.0));          // <- RED: hoje preserva 128
    REQUIRE (persisted.bpmSource == "fallback_dsp");
    REQUIRE (persisted.keyClassical == "D minor");

    // A grade antiga descreve OUTRO conteudo: a linha sai — nao pode
    // ficar hash novo ao lado de grade velha.
    BeatGrid detected{}, active{};
    REQUIRE_FALSE (db.loadBeatGrids (trackId, detected, active));   // <- RED: hoje sobrevive

    // O hash da faixa e o do conteudo novo e o estado e 'done'.
    {
        Statement hs;
        REQUIRE (db.prepare ("SELECT content_hash, analysis_status FROM tracks WHERE id = ?", hs));
        REQUIRE (hs.bindInt64 (1, trackId));
        REQUIRE (hs.step());
        REQUIRE (hs.columnText (0) == "hashB");
        REQUIRE (hs.columnText (1) == "done");
        hs.reset();
    }

    // A cache so reutiliza o estado NOVO e coerente: a chave B bate, a A
    // nao — e o resultado reutilizado e o de 90 BPM, sem grade mista.
    REQUIRE (db.hasReusableAnalysis (trackId, keyB));
    REQUIRE_FALSE (db.hasReusableAnalysis (trackId, keyA));

    db.close();
    file.deleteFile();
}

TEST_CASE ("A4-mista: mesmo conteudo + reanalise sem grade preservam o par BPM/grade (M7 intacto)",
           "[Database][BeatGridPersistence][A4-mista]")
{
    auto file = tempDbFile ("djdeck_a4_same_content.sqlite");
    LibraryDatabase db;
    REQUIRE (db.open (file));

    Song s { juce::File ("A/track.mp3") };
    s.contentHash = "hashA";
    const auto trackId = db.upsertTrack (s);
    REQUIRE (trackId > 0);

    auto first = syntheticAnalysisResult (trackId, "A/track.mp3");
    first.contentHash = "hashA";
    auto key = syntheticCacheKey ();
    key.contentHash = "hashA";
    REQUIRE (db.persistAnalysisResult (trackId, first, key));

    // MESMO ficheiro (mesmo snapshot): reanalise que nao encontrou beats.
    auto fallback = first;
    fallback.bpm = 90.0;
    fallback.bpmSource = "fallback_dsp";
    fallback.beatGrid = BeatGrid{};
    REQUIRE (db.persistAnalysisResult (trackId, fallback, key));

    // Sem evidencia de mudanca, a regra M7 vale: o par BPM/grade que
    // corresponde a grade persistida continua a ser o que se grava.
    AnalysisResult persisted;
    REQUIRE (db.loadAnalysisResult (trackId, persisted));
    REQUIRE (persisted.bpm == Catch::Approx (128.0));
    REQUIRE (persisted.bpmSource == "beat_this_ml");

    BeatGrid detected{}, active{};
    REQUIRE (db.loadBeatGrids (trackId, detected, active));
    requireSameGrid (first.beatGrid, detected);

    db.close();
    file.deleteFile();
}

//------------------------------------------------------------------------------
TEST_CASE ("persistAnalysisResult sem grade anterior persiste BPM fallback e nao cria grade",
           "[Database][BeatGridPersistence]")
{
    auto file = tempDbFile ("djdeck_persist_fallback_only.sqlite");
    LibraryDatabase db;
    REQUIRE (db.open (file));

    const auto trackId = insertTrack (db, "A/track.mp3");
    auto fallback = syntheticAnalysisResult (trackId, "A/track.mp3");
    fallback.bpm = 170.0;
    fallback.bpmConfidence = 0.2;
    fallback.bpmSource = "fallback_dsp";
    fallback.beatGrid = BeatGrid{};
    REQUIRE (db.persistAnalysisResult (trackId, fallback, syntheticCacheKey()));

    AnalysisResult persisted;
    REQUIRE (db.loadAnalysisResult (trackId, persisted));
    REQUIRE (persisted.bpm == Catch::Approx (170.0));
    REQUIRE (persisted.bpmSource == "fallback_dsp");

    BeatGrid detected{}, active{};
    REQUIRE (! db.loadBeatGrids (trackId, detected, active));

    db.close();
    file.deleteFile();
}


//==============================================================================
// Schema v3 — pastas e playlists (plano T1).

TEST_CASE ("schema v3: banco novo nasce com as tabelas de playlist e user_version 3", "[Database][Schema]")
{
    auto file = tempDbFile ("djdeck_schema_v3_new.sqlite");
    LibraryDatabase db;
    REQUIRE (db.open (file));
    REQUIRE (db.getUserVersion() == 3);

    Statement s;
    REQUIRE (db.prepare ("SELECT COUNT(*) FROM playlist_folders", s));
    s.reset();
    REQUIRE (db.prepare ("SELECT COUNT(*) FROM playlists", s));
    s.reset();
    REQUIRE (db.prepare ("SELECT COUNT(*) FROM playlist_tracks", s));

    db.close();
    file.deleteFile();
}

TEST_CASE ("schema v3: foreign_keys e busy_timeout estao ligados em toda abertura", "[Database][Schema]")
{
    auto file = tempDbFile ("djdeck_schema_v3_pragmas.sqlite");
    LibraryDatabase db;
    REQUIRE (db.open (file));

    juce::int64 foreignKeys = 0, busyTimeout = -1;
    REQUIRE (readInt64 (db, "PRAGMA foreign_keys", foreignKeys));
    REQUIRE (readInt64 (db, "PRAGMA busy_timeout", busyTimeout));
    REQUIRE (foreignKeys == 1);
    REQUIRE (busyTimeout == 5000);

    db.close();
    file.deleteFile();
}


TEST_CASE ("schema v3: migracao v2 para v3 preserva faixas e e idempotente", "[Database][Schema]")
{
    auto file = tempDbFile ("djdeck_schema_v2_to_v3.sqlite");
    juce::int64 trackId = -1;
    {
        LibraryDatabase db;
        REQUIRE (db.open (file));
        // Simula um banco v2: baixa o user_version e grava uma faixa.
        REQUIRE (db.execute ("PRAGMA user_version = 2;"));
        trackId = insertTrack (db, "v2/track.mp3");
        REQUIRE (trackId > 0);
    }
    // Reabertura: initSchema promove 2 -> 3 sem tocar na faixa.
    {
        LibraryDatabase db;
        REQUIRE (db.open (file));
        REQUIRE (db.getUserVersion() == 3);
        const auto tracks = db.loadTracks();
        REQUIRE (tracks.size() == 1);
        REQUIRE (tracks[0].trackId == trackId);
        Statement s;
        REQUIRE (db.prepare ("SELECT COUNT(*) FROM playlist_tracks", s));
    }
    // Terceira abertura: idempotente.
    {
        LibraryDatabase db;
        REQUIRE (db.open (file));
        REQUIRE (db.getUserVersion() == 3);
        REQUIRE (db.loadTracks().size() == 1);
    }
    file.deleteFile();
}


//==============================================================================
// CRUD de pastas de playlist (plano T2).

TEST_CASE ("pastas: criar, aninhar, carregar em ordem", "[Database][PlaylistFolders]")
{
    auto file = tempDbFile ("djdeck_folders.sqlite");
    LibraryDatabase db;
    REQUIRE (db.open (file));

    const auto rock = db.createFolder ("Rock", 0);
    const auto metal = db.createFolder ("Metal", rock);
    REQUIRE (rock > 0);
    REQUIRE (metal > rock);

    const auto tree = db.loadFolderTree();
    REQUIRE (tree.size() == 2);
    REQUIRE (tree[0].name == "Rock");
    REQUIRE (tree[0].parentId == 0);
    REQUIRE (tree[1].name == "Metal");
    REQUIRE (tree[1].parentId == rock);

    db.close();
    file.deleteFile();
}

TEST_CASE ("pastas: excluir a raiz cascateia nas subpastas e solta as playlists", "[Database][PlaylistFolders]")
{
    auto file = tempDbFile ("djdeck_folders_cascade.sqlite");
    LibraryDatabase db;
    REQUIRE (db.open (file));

    const auto rock = db.createFolder ("Rock", 0);
    const auto metal = db.createFolder ("Metal", rock);
    REQUIRE (db.execute ("INSERT INTO playlists (name, folder_id) VALUES ('Favoritos', "
                         + juce::String (metal) + ")"));

    REQUIRE (db.deleteFolder (rock));
    REQUIRE (db.loadFolderTree().isEmpty());

    Statement s;
    REQUIRE (db.prepare ("SELECT folder_id FROM playlists WHERE name = 'Favoritos'", s));
    REQUIRE (s.step());
    REQUIRE (s.columnInt64 (0) == 0);   // NULL lido como 0 pelo wrapper

    db.close();
    file.deleteFile();
}

TEST_CASE ("pastas: moveFolder recusa ciclo", "[Database][PlaylistFolders]")
{
    auto file = tempDbFile ("djdeck_folders_cycle.sqlite");
    LibraryDatabase db;
    REQUIRE (db.open (file));
    const auto a = db.createFolder ("A", 0);
    const auto b = db.createFolder ("B", a);
    const auto c = db.createFolder ("C", b);
    REQUIRE (b > 0);

    REQUIRE_FALSE (db.moveFolder (a, c));   // A -> descendente de A: ciclo
    REQUIRE (db.moveFolder (c, 0));         // C -> raiz: permitido

    const auto tree = db.loadFolderTree();
    for (const auto& f : tree)
        if (f.id == c) REQUIRE (f.parentId == 0);

    db.close();
    file.deleteFile();
}


//==============================================================================
// CRUD de playlists (plano T3).

TEST_CASE ("playlists: criar na raiz e em pasta, renomear, mover", "[Database][Playlists]")
{
    auto file = tempDbFile ("djdeck_playlists.sqlite");
    LibraryDatabase db;
    REQUIRE (db.open (file));
    const auto pasta = db.createFolder ("Set", 0);

    const auto rootId = db.createPlaylist ("Raiz", 0);
    const auto insideId = db.createPlaylist ("Dentro", pasta);
    REQUIRE (rootId > 0);
    REQUIRE (insideId > rootId);

    auto lists = db.loadPlaylists();
    REQUIRE (lists.size() == 2);
    REQUIRE (lists[0].name == "Raiz");
    REQUIRE (lists[0].folderId == 0);
    REQUIRE (lists[1].folderId == pasta);

    REQUIRE (db.renamePlaylist (insideId, "Dentro 2"));
    REQUIRE (db.movePlaylist (insideId, 0));
    lists = db.loadPlaylists();
    for (const auto& p : lists)
    {
        if (p.id == insideId)
        {
            REQUIRE (p.name == "Dentro 2");
            REQUIRE (p.folderId == 0);
        }
    }

    db.close();
    file.deleteFile();
}

TEST_CASE ("playlists: apagar pasta nao apaga playlist (SET NULL)", "[Database][Playlists]")
{
    auto file = tempDbFile ("djdeck_playlists_setnull.sqlite");
    LibraryDatabase db;
    REQUIRE (db.open (file));
    const auto pasta = db.createFolder ("Set", 0);
    const auto id = db.createPlaylist ("Sabado", pasta);
    REQUIRE (db.deleteFolder (pasta));

    const auto lists = db.loadPlaylists();
    REQUIRE (lists.size() == 1);
    REQUIRE (lists[0].id == id);
    REQUIRE (lists[0].folderId == 0);

    db.close();
    file.deleteFile();
}

TEST_CASE ("playlists: deletePlaylist remove apenas o registro virtual", "[Database][Playlists]")
{
    auto file = tempDbFile ("djdeck_playlists_delete.sqlite");
    LibraryDatabase db;
    REQUIRE (db.open (file));
    const auto id = db.createPlaylist ("Apagar", 0);
    REQUIRE (db.deletePlaylist (id));
    REQUIRE (db.loadPlaylists().isEmpty());

    db.close();
    file.deleteFile();
}


//==============================================================================
// Associacao faixa <-> playlist (plano T4).

juce::int64 insertAssocTrack (LibraryDatabase& db, const juce::File& dir, const juce::String& name)
{
    auto file = dir.getChildFile (name);
    if (! file.exists()) file.create();     // upsertTrack le tamanho/mtime do arquivo
    Song song (file);
    song.title = name;
    return db.upsertTrack (song);
}


TEST_CASE ("associacao: ordem de insercao, duplicata ignorada, remocao sem renumero",
           "[Database][PlaylistTracks]")
{
    auto file = tempDbFile ("djdeck_assoc_order.sqlite");
    LibraryDatabase db;
    REQUIRE (db.open (file));
    const auto pl = db.createPlaylist ("Ordem", 0);
    const auto dir = tempDirForTest ("djdeck_assoc_order");
    const auto a = insertAssocTrack (db, dir, "a.mp3");
    const auto b = insertAssocTrack (db, dir, "b.mp3");
    const auto c = insertAssocTrack (db, dir, "c.mp3");

    REQUIRE (db.addTracksToPlaylist (pl, { a, b, c, a }));
    REQUIRE (db.loadPlaylistTrackIds (pl) == juce::Array<juce::int64> { a, b, c });

    REQUIRE (db.removeTrackFromPlaylist (pl, b));
    REQUIRE (db.addTracksToPlaylist (pl, { b }));
    REQUIRE (db.loadPlaylistTrackIds (pl) == juce::Array<juce::int64> { a, c, b });

    db.close();
    file.deleteFile();
}

TEST_CASE ("associacao: cascata nos dois sentidos", "[Database][PlaylistTracks]")
{
    auto file = tempDbFile ("djdeck_assoc_cascade.sqlite");
    LibraryDatabase db;
    REQUIRE (db.open (file));
    const auto pl = db.createPlaylist ("Cascata", 0);
    const auto dir = tempDirForTest ("djdeck_assoc_cascade");
    const auto t = insertAssocTrack (db, dir, "t.mp3");
    REQUIRE (db.addTracksToPlaylist (pl, { t }));

    REQUIRE (db.deletePlaylist (pl));
    REQUIRE (db.loadPlaylistTrackIds (pl).isEmpty());

    const auto pl2 = db.createPlaylist ("Outra", 0);
    REQUIRE (db.addTracksToPlaylist (pl2, { t }));
    REQUIRE (db.execute ("DELETE FROM tracks WHERE id = " + juce::String (t)));
    REQUIRE (db.loadPlaylistTrackIds (pl2).isEmpty());

    db.close();
    file.deleteFile();
}

TEST_CASE ("associacao: uniao da pasta deduplica e inclui subpastas", "[Database][PlaylistTracks]")
{
    auto file = tempDbFile ("djdeck_assoc_union.sqlite");
    LibraryDatabase db;
    REQUIRE (db.open (file));
    const auto root = db.createFolder ("Set", 0);
    const auto sub  = db.createFolder ("Sub", root);
    const auto p1 = db.createPlaylist ("P1", root);
    const auto p2 = db.createPlaylist ("P2", sub);
    const auto p3 = db.createPlaylist ("Fora", 0);
    const auto dir = tempDirForTest ("djdeck_assoc_union");
    const auto a = insertAssocTrack (db, dir, "a.mp3");
    const auto b = insertAssocTrack (db, dir, "b.mp3");
    REQUIRE (db.addTracksToPlaylist (p1, { a, b }));
    REQUIRE (db.addTracksToPlaylist (p2, { b }));
    REQUIRE (db.addTracksToPlaylist (p3, { a }));

    const auto unionIds = db.loadPlaylistFolderTrackIds (root);
    REQUIRE (unionIds.size() == 2);
    REQUIRE (unionIds.contains (a));
    REQUIRE (unionIds.contains (b));

    db.close();
    file.deleteFile();
}

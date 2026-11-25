#include "LibraryDatabase.h"

#include <sqlite3.h>

//==============================================================================
Statement::~Statement()
{
    if (stmt != nullptr)
        sqlite3_finalize (stmt);
}

Statement::Statement (Statement&& other) noexcept
    : db (other.db), stmt (other.stmt)
{
    other.stmt = nullptr;
}

Statement& Statement::operator= (Statement&& other) noexcept
{
    if (this != &other)
    {
        if (stmt != nullptr)
            sqlite3_finalize (stmt);

        db = other.db;
        stmt = other.stmt;
        other.stmt = nullptr;
    }
    return *this;
}

bool Statement::bindText (int index, const juce::String& text)
{
    if (stmt == nullptr)
        return false;

    const auto utf8 = text.toUTF8().getAddress();
    return sqlite3_bind_text (stmt, index, utf8, -1, SQLITE_TRANSIENT) == SQLITE_OK;
}

bool Statement::bindInt64 (int index, juce::int64 value)
{
    return stmt != nullptr && sqlite3_bind_int64 (stmt, index, value) == SQLITE_OK;
}

bool Statement::bindDouble (int index, double value)
{
    return stmt != nullptr && sqlite3_bind_double (stmt, index, value) == SQLITE_OK;
}

bool Statement::bindBlob (int index, const juce::MemoryBlock& blob)
{
    if (stmt == nullptr)
        return false;
    return sqlite3_bind_blob (stmt, index, blob.getData(), static_cast<int> (blob.getSize()), SQLITE_TRANSIENT) == SQLITE_OK;
}

bool Statement::step()
{
    if (stmt == nullptr)
        return false;

    return sqlite3_step (stmt) == SQLITE_ROW;
}

int Statement::stepRaw()
{
    if (stmt == nullptr)
        return SQLITE_ERROR;

    return sqlite3_step (stmt);
}

void Statement::reset()
{
    if (stmt != nullptr)
        (void) sqlite3_reset (stmt);
}

juce::String Statement::columnText (int column) const
{
    if (stmt == nullptr)
        return {};

    if (const auto* text = reinterpret_cast<const char*> (sqlite3_column_text (stmt, column)))
        return juce::String::fromUTF8 (text, sqlite3_column_bytes (stmt, column));

    return {};
}

juce::int64 Statement::columnInt64 (int column) const
{
    return stmt != nullptr ? sqlite3_column_int64 (stmt, column) : 0;
}

double Statement::columnDouble (int column) const
{
    return stmt != nullptr ? sqlite3_column_double (stmt, column) : 0.0;
}

juce::MemoryBlock Statement::columnBlob (int column) const
{
    juce::MemoryBlock block;

    if (stmt == nullptr)
        return block;

    if (const auto* data = sqlite3_column_blob (stmt, column))
    {
        const auto size = sqlite3_column_bytes (stmt, column);
        block.append (data, static_cast<size_t> (size));
    }

    return block;
}

//==============================================================================
LibraryDatabase::~LibraryDatabase()
{
    close();
}

void LibraryDatabase::close()
{
    if (dbHandle != nullptr)
    {
        const int rc = sqlite3_close_v2 (dbHandle);

        if (rc == SQLITE_OK)
        {
            dbHandle = nullptr;
            databaseFile = {};
            lastError.clear();
        }
        else
        {
            // sqlite3_close_v2() returns SQLITE_BUSY when prepared statements
            // are still outstanding; the connection stays open and the handle
            // must remain valid. Record the error instead of leaking/dangling.
            recordError (rc);
        }
    }
}

bool LibraryDatabase::open (const juce::File& file)
{
    close();

    databaseFile = file;
    const auto pathUtf8 = file.getFullPathName().toUTF8().getAddress();

    int rc = sqlite3_open_v2 (pathUtf8,
                              &dbHandle,
                              SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE,
                              nullptr);

    if (rc != SQLITE_OK || dbHandle == nullptr)
    {
        recordError (rc);
        close();
        return false;
    }

    // Chaves estrangeiras aplicadas para toda a vida desta conexao.
    // PRAGMA foreign_keys nao tem efeito dentro de uma transacao; nao estamos em nenhuma.
    if (! execute ("PRAGMA foreign_keys = ON;"))
    {
        close();
        return false;
    }

    // Inicializador de esquema v1 (idempotente: IF NOT EXISTS; reabrir um
    // banco v1 existente preserva as linhas e nunca falha).
    if (! initSchemaV1 ())
    {
        close();
        return false;
    }

    lastError.clear();
    return true;
}

bool LibraryDatabase::execute (const juce::String& sql)
{
    if (dbHandle == nullptr)
        return false;

    char* errmsg = nullptr;
    const int rc = sqlite3_exec (dbHandle,
                                 sql.toUTF8().getAddress(),
                                 nullptr,
                                 nullptr,
                                 &errmsg);

    if (errmsg != nullptr)
    {
        lastError = juce::String::fromUTF8 (errmsg);
        sqlite3_free (errmsg);
    }

    return rc == SQLITE_OK;
}

bool LibraryDatabase::prepare (const juce::String& sql, Statement& outStatement) const
{
    if (dbHandle == nullptr)
        return false;

    sqlite3_stmt* stmt = nullptr;
    const int rc = sqlite3_prepare_v2 (dbHandle,
                                       sql.toUTF8().getAddress(),
                                       -1,
                                       &stmt,
                                       nullptr);

    if (rc != SQLITE_OK)
    {
        recordError (rc);
        return false;
    }

    outStatement = Statement (dbHandle, stmt);
    return true;
}

int LibraryDatabase::getUserVersion() const
{
    if (dbHandle == nullptr)
        return -1;

    sqlite3_stmt* stmt = nullptr;
    const int rc = sqlite3_prepare_v2 (dbHandle, "PRAGMA user_version;", -1, &stmt, nullptr);

    if (rc != SQLITE_OK)
    {
        recordError (rc);
        return -1;
    }

    int version = -1;

    if (sqlite3_step (stmt) == SQLITE_ROW)
        version = static_cast<int> (sqlite3_column_int64 (stmt, 0));

    sqlite3_finalize (stmt);
    return version;
}

bool LibraryDatabase::initSchemaV1 ()
{
    if (dbHandle == nullptr)
        return false;

    const int currentVersion = getUserVersion ();
    if (currentVersion < 0)
        return false;

    // Versao futura nao suportada: falha em seguranca antes de tocar em qualquer dado.
    if (currentVersion > 1)
    {
        lastError = "Unsupported SQLite schema version " + juce::String (currentVersion)
                    + " — djdeck supports schema v1 only. Refusing to open to avoid mutating the database.";
        return false;
    }

    // IF NOT EXISTS: em um banco v1 existente tudo e no-op, linhas sao preservadas
    // e a reabertura nunca falha. Em um banco novo (versao 0), cria tudo e deixa versao 1.
    static const char* schemaStatements[] =
    {
        "CREATE TABLE IF NOT EXISTS tracks ("
        "  id INTEGER PRIMARY KEY,"
        "  path TEXT NOT NULL UNIQUE,"
        "  content_hash TEXT NOT NULL DEFAULT '',"
        "  file_size INTEGER NOT NULL,"
        "  file_mtime_ms INTEGER NOT NULL,"
        "  title TEXT NOT NULL DEFAULT '',"
        "  artist TEXT NOT NULL DEFAULT '',"
        "  album TEXT NOT NULL DEFAULT '',"
        "  genre TEXT NOT NULL DEFAULT '',"
        "  year TEXT NOT NULL DEFAULT '',"
        "  track_number TEXT NOT NULL DEFAULT '',"
        "  tagged_bpm REAL,"
        "  tagged_key TEXT,"
        "  rating INTEGER NOT NULL DEFAULT 0,"
        "  duration_seconds REAL NOT NULL DEFAULT 0,"
        "  analysis_status TEXT NOT NULL DEFAULT 'not_analyzed',"
        "  analysis_error TEXT NOT NULL DEFAULT '',"
        "  created_at INTEGER NOT NULL,"
        "  updated_at INTEGER NOT NULL"
        ");",
        "CREATE TABLE IF NOT EXISTS analysis_results ("
        "  track_id INTEGER PRIMARY KEY REFERENCES tracks(id) ON DELETE CASCADE,"
        "  analyzer_version INTEGER NOT NULL,"
        "  bpm REAL,"
        "  bpm_confidence REAL,"
        "  bpm_source TEXT NOT NULL,"
        "  key_classical TEXT,"
        "  key_camelot TEXT,"
        "  key_confidence REAL,"
        "  model_id TEXT,"
        "  model_version TEXT,"
        "  completed_at INTEGER NOT NULL"
        ");",
        "CREATE TABLE IF NOT EXISTS beat_grids ("
        "  track_id INTEGER PRIMARY KEY REFERENCES tracks(id) ON DELETE CASCADE,"
        "  detected_grid BLOB NOT NULL,"
        "  active_grid BLOB NOT NULL,"
        "  updated_at INTEGER NOT NULL"
        ");",
        "CREATE TABLE IF NOT EXISTS waveform_levels ("
        "  track_id INTEGER NOT NULL REFERENCES tracks(id) ON DELETE CASCADE,"
        "  samples_per_point INTEGER NOT NULL,"
        "  num_channels INTEGER NOT NULL,"
        "  sample_rate INTEGER NOT NULL,"
        "  total_samples INTEGER NOT NULL,"
        "  point_count INTEGER NOT NULL,"
        "  data BLOB NOT NULL,"
        "  PRIMARY KEY (track_id, samples_per_point)"
        ");",
        "CREATE INDEX IF NOT EXISTS tracks_bpm_idx ON analysis_results(bpm);",
        "CREATE INDEX IF NOT EXISTS tracks_key_idx ON analysis_results(key_camelot);",
        "CREATE INDEX IF NOT EXISTS tracks_content_hash_idx ON tracks(content_hash);",
        "PRAGMA user_version = 1;",
        nullptr
    };

    for (const char** stmt = schemaStatements; *stmt != nullptr; ++stmt)
    {
        if (! execute (*stmt))
            return false;
    }

    lastError.clear();
    return true;
}

void LibraryDatabase::recordError (int resultCode) const
{
    if (dbHandle != nullptr)
        lastError = juce::String::fromUTF8 (sqlite3_errmsg (dbHandle));
    else
        lastError = "SQLite error " + juce::String (resultCode);
}

//==============================================================================
juce::Array<Song> LibraryDatabase::loadTracks()
{
    juce::Array<Song> result;

    Statement s;
    if (! prepare (
            "SELECT id, path, content_hash, title, artist, album, genre, year, "
            "track_number, tagged_bpm, tagged_key, rating, duration_seconds, "
            "analysis_status, analysis_error FROM tracks",
            s))
        return result;

    while (s.step())
    {
        Song song;
        song.trackId = s.columnInt64 (0);
        song.file = juce::File (s.columnText (1));
        song.contentHash = s.columnText (2);
        song.title = s.columnText (3);
        song.artist = s.columnText (4);
        song.album = s.columnText (5);
        song.genre = s.columnText (6);
        song.year = s.columnText (7);
        song.trackNumber = s.columnText (8);
        song.bpm = s.columnDouble (9);
        song.key = s.columnText (10);
        song.rating = static_cast<int> (s.columnInt64 (11));
        song.lengthInSeconds = s.columnDouble (12);
        song.analysisStatus = s.columnText (13);
        song.analysisError = s.columnText (14);
        result.add (song);
    }

    s.reset();
    return result;
}

//==============================================================================
juce::int64 LibraryDatabase::upsertTrack (const Song& song)
{
    Statement s;
    if (! prepare (
            "INSERT INTO tracks (path, content_hash, file_size, file_mtime_ms, title, artist, album, "
            "genre, year, track_number, tagged_bpm, tagged_key, rating, duration_seconds, "
            "analysis_status, analysis_error, created_at, updated_at) "
            "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, 'not_analyzed', ?, ?, ?) "
            "ON CONFLICT(path) DO UPDATE SET "
            // content_hash nao e apagado por um hash vazio na memoria: so
            // sobrescreve quando o novo hash nao for vazio (Task 7 e quem
            // gerencia hashes).
            "content_hash = CASE WHEN excluded.content_hash <> '' THEN excluded.content_hash ELSE tracks.content_hash END, "
            "file_size = excluded.file_size, "
            "file_mtime_ms = excluded.file_mtime_ms, "
            "title = excluded.title, "
            "artist = excluded.artist, "
            "album = excluded.album, "
            "genre = excluded.genre, "
            "year = excluded.year, "
            "track_number = excluded.track_number, "
            "tagged_bpm = excluded.tagged_bpm, "
            "tagged_key = excluded.tagged_key, "
            "rating = excluded.rating, "
            "duration_seconds = excluded.duration_seconds, "
            "updated_at = excluded.updated_at",
            s))
        return -1;

    const juce::int64 now = juce::Time::getCurrentTime().toMilliseconds();
    const juce::String path = song.file.getFullPathName();

    if (! s.bindText (1, path)             || ! s.bindText (2, song.contentHash) ||
        ! s.bindInt64 (3, song.file.getSize()) || ! s.bindInt64 (4, song.file.getLastModificationTime().toMilliseconds()) ||
        ! s.bindText (5, song.title)        || ! s.bindText (6, song.artist) ||
        ! s.bindText (7, song.album)        || ! s.bindText (8, song.genre) ||
        ! s.bindText (9, song.year)         || ! s.bindText (10, song.trackNumber) ||
        ! s.bindDouble (11, song.bpm)       || ! s.bindText (12, song.key) ||
        ! s.bindInt64 (13, song.rating)     || ! s.bindDouble (14, song.lengthInSeconds) ||
        ! s.bindText (15, song.analysisError) || ! s.bindInt64 (16, now) ||
        ! s.bindInt64 (17, now))
        return -1;

    if (s.stepRaw() != SQLITE_DONE)
    {
        s.reset();
        return -1;
    }

    // last_insert_rowid() nao e confiavel apos ON CONFLICT DO UPDATE: ele
    // devolve o id da ultima linha inserida por um INSERT comum, nao o id da
    // linha existente atualizada pelo conflito. Resolve o id real pelo path.
    juce::int64 id = -1;
    Statement rowid;
    if (prepare ("SELECT id FROM tracks WHERE path = ?", rowid) && rowid.bindText (1, path) && rowid.step())
        id = rowid.columnInt64 (0);
    rowid.reset();
    s.reset();
    return id;
}

//==============================================================================
bool LibraryDatabase::updateTrackMetadata (const Song& song)
{
    if (song.trackId < 0)
        return false;

    Statement s;
    if (! prepare (
            "UPDATE tracks SET path = ?, content_hash = CASE WHEN ? <> '' THEN ? ELSE content_hash END, "
            "file_size = ?, file_mtime_ms = ?, "
            "title = ?, artist = ?, album = ?, genre = ?, year = ?, track_number = ?, "
            "tagged_bpm = ?, tagged_key = ?, rating = ?, duration_seconds = ?, updated_at = ? "
            "WHERE id = ?",
            s))
        return false;

    const juce::int64 now = juce::Time::getCurrentTime().toMilliseconds();
    const juce::String path = song.file.getFullPathName();

    if (! s.bindText (1, path)                                  || ! s.bindText (2, song.contentHash) ||
        ! s.bindText (3, song.contentHash)                      || ! s.bindInt64 (4, song.file.getSize()) ||
        ! s.bindInt64 (5, song.file.getLastModificationTime().toMilliseconds()) ||
        ! s.bindText (6, song.title)                            || ! s.bindText (7, song.artist) ||
        ! s.bindText (8, song.album)                            || ! s.bindText (9, song.genre) ||
        ! s.bindText (10, song.year)                            || ! s.bindText (11, song.trackNumber) ||
        ! s.bindDouble (12, song.bpm)                           || ! s.bindText (13, song.key) ||
        ! s.bindInt64 (14, song.rating)                         || ! s.bindDouble (15, song.lengthInSeconds) ||
        ! s.bindInt64 (16, now)                                 || ! s.bindInt64 (17, song.trackId))
        return false;

    const bool ok = s.stepRaw() == SQLITE_DONE && sqlite3_changes (dbHandle) > 0;
    s.reset();
    return ok;
}

//==============================================================================
bool LibraryDatabase::updateAnalysisStatus (juce::int64 trackId,
                                            const juce::String& status,
                                            const juce::String& error)
{
    Statement s;
    if (! prepare ("UPDATE tracks SET analysis_status = ?, analysis_error = ?, updated_at = ? WHERE id = ?", s))
        return false;

    const juce::int64 now = juce::Time::getCurrentTime().toMilliseconds();
    if (! s.bindText (1, status) || ! s.bindText (2, error) ||
        ! s.bindInt64 (3, now) || ! s.bindInt64 (4, trackId))
        return false;

    const bool ok = s.stepRaw() == SQLITE_DONE && sqlite3_changes (dbHandle) > 0;
    s.reset();
    return ok;
}

//==============================================================================
bool LibraryDatabase::loadBeatGrids (juce::int64 trackId,
                                     BeatGrid& detectedOut,
                                     BeatGrid& activeOut) const
{
    Statement s;
    if (! prepare ("SELECT detected_grid, active_grid FROM beat_grids WHERE track_id = ?", s))
        return false;
    if (! s.bindInt64 (1, trackId))
    {
        s.reset();
        return false;
    }
    if (! s.step())
    {
        s.reset();
        return false; // sem linha para este track
    }

    // Decodifica em temporarios: so escreve as saidas se AMBOS forem validos.
    BeatGrid detected{}, active{};
    const bool ok = decodeBeatGrid (s.columnBlob (0), detected)
                 && decodeBeatGrid (s.columnBlob (1), active);
    s.reset();

    if (! ok)
        return false;
    detectedOut = detected;
    activeOut = active;
    return true;
}

bool LibraryDatabase::saveBeatGrids (juce::int64 trackId,
                                     const BeatGrid& detected,
                                     const BeatGrid& active)
{
    if (! detected.isValid() || ! active.isValid())
        return false;

    const auto detectedBlob = encodeBeatGrid (detected);
    const auto activeBlob = encodeBeatGrid (active);

    Statement s;
    if (! prepare ("INSERT INTO beat_grids (track_id, detected_grid, active_grid, updated_at) "
                   "VALUES (?, ?, ?, ?) "
                   "ON CONFLICT(track_id) DO UPDATE SET "
                   "detected_grid = excluded.detected_grid, "
                   "active_grid = excluded.active_grid, "
                   "updated_at = excluded.updated_at", s))
        return false;

    const juce::int64 now = juce::Time::getCurrentTime().toMilliseconds();
    if (! s.bindInt64 (1, trackId) || ! s.bindBlob (2, detectedBlob)
        || ! s.bindBlob (3, activeBlob) || ! s.bindInt64 (4, now))
    {
        s.reset();
        return false;
    }

    const bool ok = s.stepRaw() == SQLITE_DONE;
    s.reset();
    return ok;
}

bool LibraryDatabase::saveActiveBeatGrid (juce::int64 trackId, const BeatGrid& active)
{
    if (! active.isValid())
        return false;

    const auto activeBlob = encodeBeatGrid (active);

    Statement s;
    if (! prepare ("UPDATE beat_grids SET active_grid = ?, updated_at = ? WHERE track_id = ?", s))
        return false;

    const juce::int64 now = juce::Time::getCurrentTime().toMilliseconds();
    if (! s.bindBlob (1, activeBlob) || ! s.bindInt64 (2, now) || ! s.bindInt64 (3, trackId))
    {
        s.reset();
        return false;
    }

    const bool ok = s.stepRaw() == SQLITE_DONE && sqlite3_changes (dbHandle) > 0;
    s.reset();
    return ok;
}

bool LibraryDatabase::replaceDetectedBeatGrid (juce::int64 trackId, const BeatGrid& newlyDetected)
{
    if (! newlyDetected.isValid())
        return false;

    const auto detectedBlob = encodeBeatGrid (newlyDetected);

    // Inicia a transacao atomica ANTES de qualquer leitura, para que a
    // leitura-modificacao-escrita do active seja indivisivel (Ruling 10).
    if (! execute ("BEGIN IMMEDIATE"))
        return false;

    bool ok = false;
    BeatGrid existingActive{};
    bool hasExistingActive = false;

    // Le o active existente dentro da transacao (leitura atomicamente ligada
    // a escrita que se segue).
    {
        Statement s;
        if (! prepare ("SELECT active_grid FROM beat_grids WHERE track_id = ?", s))
        { (void) execute ("ROLLBACK"); return false; }
        if (! s.bindInt64 (1, trackId))
        { s.reset(); (void) execute ("ROLLBACK"); return false; }
        if (s.step())
        {
            BeatGrid decoded{};
            if (decodeBeatGrid (s.columnBlob (0), decoded))
            {
                existingActive = decoded;
                hasExistingActive = true;
            }
        }
        s.reset();
    }

    // Monta o blob do active: preserva o manual (userEdited) byte a byte;
    // caso contrario (incluindo ausencia de linha), deriva um active Linear
    // do novo detected com source = detected.
    juce::MemoryBlock activeBlob;
    if (hasExistingActive && existingActive.source == BeatGridSource::userEdited)
        activeBlob = encodeBeatGrid (existingActive);
    else
    {
        BeatGrid derived = makeLinearGrid (newlyDetected, newlyDetected.bpm);
        derived.source = BeatGridSource::detected;
        activeBlob = encodeBeatGrid (derived);
    }

    // UPSERT dos dois blobs dentro da mesma transacao.
    {
        Statement s;
        if (! prepare ("INSERT INTO beat_grids (track_id, detected_grid, active_grid, updated_at) "
                       "VALUES (?, ?, ?, ?) "
                       "ON CONFLICT(track_id) DO UPDATE SET "
                       "detected_grid = excluded.detected_grid, "
                       "active_grid = excluded.active_grid, "
                       "updated_at = excluded.updated_at", s))
        { (void) execute ("ROLLBACK"); return false; }

        const juce::int64 now = juce::Time::getCurrentTime().toMilliseconds();
        if (! s.bindInt64 (1, trackId) || ! s.bindBlob (2, detectedBlob)
            || ! s.bindBlob (3, activeBlob) || ! s.bindInt64 (4, now))
        { s.reset(); (void) execute ("ROLLBACK"); return false; }

        if (s.stepRaw() != SQLITE_DONE)
        { s.reset(); (void) execute ("ROLLBACK"); return false; }
        s.reset();
        ok = true;
    }

    if (ok && ! execute ("COMMIT"))
        ok = false;

    if (! ok)
    {
        (void) execute ("ROLLBACK");
        return false;
    }
    return true;
}

//==============================================================================
bool LibraryDatabase::replaceTracks (const juce::Array<Song>& songs)
{
    if (! execute ("BEGIN"))
        return false;

    bool ok = true;

    // Upsert de cada faixa da playlist.
    for (int i = 0; i < songs.size() && ok; ++i)
        ok = upsertTrack (songs.getReference (i)) > 0;

    // Remove do banco as faixas que sairam da playlist. As linhas de
    // analise/grade/onda delas caem pelo cascade da chave estrangeira; faixas
    // que permanecem na lista nao perdem suas linhas de analise.
    if (ok)
    {
        Statement allPaths;
        if (! prepare ("SELECT path FROM tracks", allPaths))
            ok = false;
        else
        {
            juce::Array<juce::String> dbPaths;
            while (allPaths.step())
                dbPaths.add (allPaths.columnText (0));
            allPaths.reset();

            Statement del;
            if (! prepare ("DELETE FROM tracks WHERE path = ?", del))
                ok = false;
            else
            {
                for (const auto& path : dbPaths)
                {
                    bool stillPresent = false;
                    for (const auto& song : songs)
                        if (song.file.getFullPathName() == path)
                        {
                            stillPresent = true;
                            break;
                        }
                    if (! stillPresent)
                    {
                        if (! del.bindText (1, path) || del.stepRaw() != SQLITE_DONE)
                        {
                            ok = false;
                            break;
                        }
                        del.reset();
                    }
                }
            }
        }
    }

    if (ok && ! execute ("COMMIT"))
        ok = false;

    if (! ok)
    {
        const bool rollbackOk = execute ("ROLLBACK");
        juce::ignoreUnused (rollbackOk);
        return false;
    }

    return true;
}

//==============================================================================
int LibraryDatabase::migrateFromXml (const juce::Array<Song>& songs)
{
    // O banco ja tem autoridade: nao reimporta o XML sobre uma biblioteca existente.
    juce::int64 existing = 0;
    {
        Statement s;
        if (! prepare ("SELECT COUNT(*) FROM tracks", s))
            return 0;
        if (s.step())
            existing = s.columnInt64 (0);
        s.reset();
    }
    if (existing > 0)
        return 0;

    // Uma transacao so: begin, insere/atualiza cada faixa, commit. Qualquer
    // falha desfaz tudo e retorna 0 — nenhuma faixa parcial sobrevive.
    if (! execute ("BEGIN"))
        return 0;

    Statement upsert;
    if (! prepare (
            "INSERT INTO tracks (path, content_hash, file_size, file_mtime_ms, title, artist, album, "
            "genre, year, track_number, tagged_bpm, tagged_key, rating, duration_seconds, "
            "analysis_status, analysis_error, created_at, updated_at) "
            "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, 'not_analyzed', ?, ?, ?) "
            "ON CONFLICT(path) DO UPDATE SET "
            "content_hash = excluded.content_hash, "
            "file_size = excluded.file_size, "
            "file_mtime_ms = excluded.file_mtime_ms, "
            "title = excluded.title, "
            "artist = excluded.artist, "
            "album = excluded.album, "
            "genre = excluded.genre, "
            "year = excluded.year, "
            "track_number = excluded.track_number, "
            "tagged_bpm = excluded.tagged_bpm, "
            "tagged_key = excluded.tagged_key, "
            "rating = excluded.rating, "
            "duration_seconds = excluded.duration_seconds, "
            "updated_at = excluded.updated_at",
            upsert))
    {
        const bool rollbackOk = execute ("ROLLBACK");
        juce::ignoreUnused (rollbackOk);
        return 0;
    }

    const juce::int64 now = juce::Time::getCurrentTime().toMilliseconds();
    bool ok = true;

    for (int i = 0; i < songs.size() && ok; ++i)
    {
        const auto& song = songs.getReference (i);
        const juce::String path = song.file.getFullPathName();

        upsert.reset();
        if (! upsert.bindText (1, path) ||
            ! upsert.bindText (2, song.contentHash) ||
            ! upsert.bindInt64 (3, song.file.getSize()) ||
            ! upsert.bindInt64 (4, song.file.getLastModificationTime().toMilliseconds()) ||
            ! upsert.bindText (5, song.title) ||
            ! upsert.bindText (6, song.artist) ||
            ! upsert.bindText (7, song.album) ||
            ! upsert.bindText (8, song.genre) ||
            ! upsert.bindText (9, song.year) ||
            ! upsert.bindText (10, song.trackNumber) ||
            ! upsert.bindDouble (11, song.bpm) ||
            ! upsert.bindText (12, song.key) ||
            ! upsert.bindInt64 (13, song.rating) ||
            ! upsert.bindDouble (14, song.lengthInSeconds) ||
            ! upsert.bindText (15, song.analysisError) ||
            ! upsert.bindInt64 (16, now) ||
            ! upsert.bindInt64 (17, now))
        {
            ok = false;
            break;
        }

        if (upsert.stepRaw() != SQLITE_DONE)
            ok = false;
    }

    if (ok && ! execute ("COMMIT"))
        ok = false;

    if (! ok)
    {
        const bool rollbackOk = execute ("ROLLBACK");
        juce::ignoreUnused (rollbackOk);
        return 0;
    }

    return static_cast<int> (songs.size());
}

#include "LibraryDatabase.h"

#include "TempoEstimator.h"

#include <sqlite3.h>

#include <vector>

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

bool Statement::bindNull (int index)
{
    return stmt != nullptr && sqlite3_bind_null (stmt, index) == SQLITE_OK;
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

    // A worker do AnalysisService abre uma conexao SEPARADA para o mesmo
    // ficheiro. Sem busy_timeout, um BEGIN IMMEDIATE aqui falha com
    // SQLITE_BUSY ao colidir com uma escrita da worker.
    if (! execute ("PRAGMA busy_timeout = 5000;"))
    {
        close();
        return false;
    }

    // Inicializador de esquema (idempotente: IF NOT EXISTS; reabrir um
    // banco existente preserva as linhas e nunca falha).
    if (! initSchema ())
    {
        close();
        return false;
    }

    // P0, Task 4: repara as grades gravadas com o estimador antigo (BPM de
    // histograma ao lado de timestamps Dynamic corretos). Uma falha do
    // backfill NAO impede a abertura: a biblioteca continua legivel e a
    // proxima abertura tenta de novo.
    (void) repairBeatGrids();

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

bool LibraryDatabase::initSchema ()
{
    if (dbHandle == nullptr)
        return false;

    const int currentVersion = getUserVersion ();
    if (currentVersion < 0)
        return false;

    // Versao futura nao suportada: falha em seguranca antes de tocar em qualquer dado.
    if (currentVersion > schemaVersion)
    {
        lastError = juce::String ("Unsupported SQLite schema version ") + juce::String (currentVersion)
                    + juce::String::fromUTF8 (u8" — djdeck supports schema v") + juce::String (schemaVersion)
                    + " only. Refusing to open to avoid mutating the database.";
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
        // Snapshot do ficheiro no momento da analise: forma a chave de cache
        // (Task 8, Step 4). Um banco v1 recebe estas colunas pela migracao.
        "  file_size INTEGER NOT NULL DEFAULT 0,"
        "  file_mtime_ms INTEGER NOT NULL DEFAULT 0,"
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

        // Schema v3: navegacao de pastas/playlists. IF NOT EXISTS tambem
        // cobre bancos v1/v2 — a migracao so precisa de atualizar user_version.
        "CREATE TABLE IF NOT EXISTS playlist_folders ("
        "  id INTEGER PRIMARY KEY,"
        "  name TEXT NOT NULL,"
        "  parent_id INTEGER REFERENCES playlist_folders(id) ON DELETE CASCADE"
        ");",
        "CREATE TABLE IF NOT EXISTS playlists ("
        "  id INTEGER PRIMARY KEY,"
        "  name TEXT NOT NULL,"
        "  folder_id INTEGER REFERENCES playlist_folders(id) ON DELETE SET NULL"
        ");",
        "CREATE TABLE IF NOT EXISTS playlist_tracks ("
        "  playlist_id INTEGER NOT NULL REFERENCES playlists(id) ON DELETE CASCADE,"
        "  track_id INTEGER NOT NULL REFERENCES tracks(id) ON DELETE CASCADE,"
        "  position INTEGER NOT NULL,"
        "  PRIMARY KEY (playlist_id, track_id)"
        ");",
        "CREATE INDEX IF NOT EXISTS idx_playlist_tracks_order ON playlist_tracks(playlist_id, position);",
        "CREATE INDEX IF NOT EXISTS idx_playlists_folder ON playlists(folder_id);",
        "CREATE INDEX IF NOT EXISTS idx_playlist_folders_parent ON playlist_folders(parent_id);",
        nullptr
    };

    for (const char** stmt = schemaStatements; *stmt != nullptr; ++stmt)
    {
        if (! execute (*stmt))
            return false;
    }

    // Migracao v1 -> v2: analysis_results ganha o snapshot do ficheiro
    // (file_size/file_mtime_ms) que forma a chave de cache da analise.
    // Idempotente: cada coluna e so adicionada se ainda nao existir, para
    // que uma migracao interrompida a meio se heal na proxima abertura.
    if (currentVersion < 2)
    {
        if (! execute ("BEGIN IMMEDIATE"))
            return false;

        bool ok = true;

        if (! tableHasColumn ("analysis_results", "file_size"))
            ok = execute ("ALTER TABLE analysis_results ADD COLUMN file_size INTEGER NOT NULL DEFAULT 0;");

        if (ok && ! tableHasColumn ("analysis_results", "file_mtime_ms"))
            ok = execute ("ALTER TABLE analysis_results ADD COLUMN file_mtime_ms INTEGER NOT NULL DEFAULT 0;");

        if (ok)
            ok = execute ("PRAGMA user_version = 2;");

        if (ok)
            ok = execute ("COMMIT");
        else
            (void) execute ("ROLLBACK");

        if (! ok)
            return false;
    }

    // v2 -> v3: as tabelas de playlist ja foram criadas pelo schemaStatements
    // (IF NOT EXISTS). A migracao so precisa de promover o user_version.
    if (currentVersion < 3)
    {
        if (! execute ("BEGIN IMMEDIATE"))
            return false;

        bool ok = execute ("PRAGMA user_version = 3;");

        if (ok)
            ok = execute ("COMMIT");
        else
            (void) execute ("ROLLBACK");

        if (! ok)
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
bool LibraryDatabase::loadTracks (juce::Array<Song>& out)
{
    Statement s;
    // M5: o LEFT JOIN traz o resultado da analise (BPM e tonalidade). Sem ele,
    // a biblioteca mostrava sempre a tag do ficheiro e a analise so aparecia
    // na sessao em que tinha sido feita — depois de reabrir a aplicacao o
    // BPM e o tom voltavam aos valores da tag.
    if (! prepare (
            "SELECT t.id, t.path, t.content_hash, t.title, t.artist, t.album, t.genre, t.year, "
            "t.track_number, t.tagged_bpm, t.tagged_key, t.rating, t.duration_seconds, "
            "t.analysis_status, t.analysis_error, "
            "a.bpm, a.key_classical, a.key_camelot "
            "FROM tracks t LEFT JOIN analysis_results a ON a.track_id = t.id",
            s))
        return false;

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

        // O resultado da analise tem prioridade sobre a tag — e o que o
        // callback de conclusao ja fazia em memoria (ver PlaylistComponent).
        const double analysedBpm = s.columnDouble (15);
        if (analysedBpm > 0.0)
            song.bpm = analysedBpm;

        const juce::String analysedKey = s.columnText (16);
        if (analysedKey.isNotEmpty())
            song.key = analysedKey;

        song.keyCamelot = s.columnText (17);

        out.add (song);
    }

    s.reset();
    return true;
}

juce::Array<Song> LibraryDatabase::loadTracks()
{
    juce::Array<Song> result;
    const bool ok = loadTracks (result);
    juce::ignoreUnused (ok);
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
            // M5: `tagged_bpm`/`tagged_key` sao a TAG DO FICHEIRO. O valor
            // analisado vive em `analysis_results` e nao pode escrever por
            // cima da tag — senao, ao gravar a biblioteca, o BPM detetado
            // passava a ser a tag do ficheiro.
            "tagged_bpm = tracks.tagged_bpm, "
            "tagged_key = tracks.tagged_key, "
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
            // M5: as colunas da tag do ficheiro nao sao reescritas aqui — o
            // valor carregado em `song` pode ser o resultado da analise.
            "rating = ?, duration_seconds = ?, updated_at = ? "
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
        ! s.bindInt64 (12, song.rating)                         || ! s.bindDouble (13, song.lengthInSeconds) ||
        ! s.bindInt64 (14, now)                                 || ! s.bindInt64 (15, song.trackId))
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

    // Le a linha existente dentro da transacao. Se o active for manual, o
    // blob CRU e preservado byte a byte; qualquer outro caso (automatico,
    // ausente ou corrompido) recebe a Dynamic detectada nova.
    juce::MemoryBlock existingActiveBlob;
    BeatGrid existingActive{};
    const bool hasExistingActive =
        readBeatGridRow (trackId, existingActiveBlob, existingActive);
    juce::MemoryBlock activeBlob;

    if (hasExistingActive
        && existingActive.isValid()
        && existingActive.source == BeatGridSource::userEdited
        && ! existingActiveBlob.isEmpty())
    {
        activeBlob = existingActiveBlob;
    }
    else
    {
        activeBlob = detectedBlob;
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
bool LibraryDatabase::replaceTracks (const juce::Array<Song>& songs, bool allowRemovals)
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
    //
    // A1: esta e a unica parte destrutiva. E pulada quando o chamador diz que
    // a lista pode ser vazia por falha de leitura — nunca apague o banco por
    // causa de um SELECT que nao completou.
    if (ok && allowRemovals)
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

//==============================================================================
bool LibraryDatabase::tableHasColumn (const juce::String& table,
                                       const juce::String& column) const
{
    if (dbHandle == nullptr)
        return false;

    // O nome da tabela vem do codigo (nunca de input do utilizador), por
    // isso a interpolacao direta no PRAGMA e segura.
    const juce::String sql ("PRAGMA table_info(" + table + ");");

    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2 (dbHandle, sql.toUTF8().getAddress(), -1, &stmt, nullptr) != SQLITE_OK)
    {
        recordError (SQLITE_ERROR);
        return false;
    }

    bool found = false;

    while (sqlite3_step (stmt) == SQLITE_ROW)
    {
        const auto* name = reinterpret_cast<const char*> (sqlite3_column_text (stmt, 1));
        if (name != nullptr && juce::String::fromUTF8 (name) == column)
        {
            found = true;
            break;
        }
    }

    sqlite3_finalize (stmt);
    return found;
}

//==============================================================================
bool LibraryDatabase::readBeatGridRow (juce::int64 trackId,
                                        juce::MemoryBlock& activeBlobOut,
                                        BeatGrid& activeGridOut) const
{
    if (dbHandle == nullptr || trackId < 0)
        return false;

    Statement s;
    if (! prepare ("SELECT active_grid FROM beat_grids WHERE track_id = ?", s))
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

    activeBlobOut = s.columnBlob (0);
    activeGridOut = BeatGrid{};

    // Um blob activo corrompido nao deve impedir a escrita: o resolvedor pode
    // cair para a grade detectada valida. A linha existe, logo devolve true.
    BeatGrid decoded{};
    if (decodeBeatGrid (activeBlobOut, decoded))
        activeGridOut = decoded;

    s.reset();
    return true;
}

//==============================================================================
bool LibraryDatabase::loadAnalysisTempo (juce::int64 trackId,
                                         double& bpmOut,
                                         double& confidenceOut,
                                         juce::String& sourceOut) const
{
    bpmOut = 0.0;
    confidenceOut = 0.0;
    sourceOut.clear();

    if (dbHandle == nullptr || trackId < 0)
        return false;

    Statement s;
    if (! prepare ("SELECT bpm, bpm_confidence, bpm_source FROM analysis_results "
                   "WHERE track_id = ?", s))
        return false;

    if (! s.bindInt64 (1, trackId))
    {
        s.reset();
        return false;
    }

    bool found = false;
    if (s.step())
    {
        bpmOut = s.columnDouble (0);
        confidenceOut = s.columnDouble (1);
        sourceOut = s.columnText (2);
        found = bpmOut > 0.0;
    }

    s.reset();
    return found;
}

//==============================================================================
// Backfill das grades gravadas com o estimador ANTIGO (P0, Task 4).
//
// O estimador antigo gravava o centro de uma bin de histograma log2 como
// BPM — 1,3% de erro numa faixa de 126 BPM — ao lado de timestamps Dynamic
// CORRETOS. Como a analise e cacheada, a biblioteca do utilizador precisa
// de reparacao sem re-correr o ML: o BPM e derivado dos proprios
// timestamps, que sao a fonte da verdade do periodo.
bool LibraryDatabase::repairBeatGrids()
{
    if (dbHandle == nullptr)
        return false;

    struct Row
    {
        juce::int64 trackId = 0;
        juce::MemoryBlock detected;
        juce::MemoryBlock active;
    };

    // Le as linhas primeiro: a descodificacao nao precisa de transacao e o
    // conjunto e uma linha por faixa da biblioteca.
    std::vector<Row> rows;
    {
        Statement s;
        if (! prepare ("SELECT track_id, detected_grid, active_grid FROM beat_grids", s))
            return false;

        while (s.step())
        {
            Row row;
            row.trackId = s.columnInt64 (0);
            row.detected = s.columnBlob (1);
            row.active = s.columnBlob (2);
            rows.push_back (row);
        }

        s.reset();
    }

    if (rows.empty())
        return true;

    if (! execute ("BEGIN IMMEDIATE"))
        return false;

    bool ok = true;
    int repaired = 0;

    for (const auto& row : rows)
    {
        if (! ok)
            break;

        // Detectada corrompida ou nao Dynamic: a linha fica como esta.
        BeatGrid detected{};
        if (! decodeBeatGrid (row.detected, detected))
            continue;

        if (detected.mode != BeatGridMode::dynamic)
            continue;

        // Os timestamps detectados sao a fonte da verdade do periodo.
        juce::Array<double> beatSeconds;
        beatSeconds.ensureStorageAllocated (detected.beatTimesMs.size());
        for (juce::int64 ms : detected.beatTimesMs)
            beatSeconds.add (static_cast<double> (ms) / 1000.0);

        const auto tempo = estimateTempo (beatSeconds);
        if (! tempo.valid || tempo.bpm <= 0.0)
            continue;

        BeatGrid repairedDetected = detected;
        repairedDetected.bpm = tempo.bpm;

        const auto detectedBlob = encodeBeatGrid (repairedDetected);
        juce::MemoryBlock activeBlob = row.active;

        // A activa manual (userEdited) e preservada byte a byte. Qualquer
        // outra activa — incluindo uma corrompida — passa a ser a Dynamic
        // detectada reparada.
        BeatGrid active{};
        if (! decodeBeatGrid (row.active, active)
            || active.source != BeatGridSource::userEdited)
        {
            activeBlob = detectedBlob;
        }

        // Idempotencia por CONTEUDO: se nada muda, nada e escrito.
        if (detectedBlob == row.detected && activeBlob == row.active)
            continue;

        Statement upd;
        if (! prepare ("UPDATE beat_grids SET detected_grid = ?, active_grid = ?, updated_at = ? "
                       "WHERE track_id = ?", upd))
        {
            ok = false;
            break;
        }

        const juce::int64 now = juce::Time::getCurrentTime().toMilliseconds();
        if (! upd.bindBlob (1, detectedBlob)
            || ! upd.bindBlob (2, activeBlob)
            || ! upd.bindInt64 (3, now)
            || ! upd.bindInt64 (4, row.trackId)
            || upd.stepRaw() != SQLITE_DONE)
        {
            ok = false;
            break;
        }

        upd.reset();

        // O registo da analise passa a reflectir a derivacao nova (auditoria
        // da DETECCAO). `tracks.tagged_bpm` nao e tocada: pode ser a edicao
        // manual do utilizador.
        Statement analysis;
        if (prepare ("UPDATE analysis_results SET bpm = ?, bpm_confidence = ? "
                     "WHERE track_id = ? AND bpm IS NOT NULL", analysis))
        {
            (void) analysis.bindDouble (1, tempo.bpm);
            (void) analysis.bindDouble (2, tempo.confidence);
            (void) analysis.bindInt64 (3, row.trackId);
            (void) analysis.stepRaw();
            analysis.reset();
        }

        ++repaired;
    }

    if (ok)
        ok = execute ("COMMIT");
    else
        (void) execute ("ROLLBACK");

    if (! ok)
        return false;

    if (repaired > 0)
        juce::Logger::writeToLog ("[LibraryDatabase] backfill de grades: "
                                  + juce::String (repaired) + " linha(s) reparada(s)");

    return true;
}

//==============================================================================
bool LibraryDatabase::persistAnalysisResult (juce::int64 trackId,
                                             const AnalysisResult& result,
                                             const AnalysisCacheKey& cacheKey)
{
    if (dbHandle == nullptr || trackId < 0)
        return false;

    // A waveform e um artefacto obrigatorio: e ela que alimenta a big/mini
    // waveform dos decks (Task 9). Sem ela a transacao nao e confirmada.
    if (result.waveformPeaks.getSize() <= 0)
    {
        lastError = "resultado de analise sem waveform: nada a persistir";
        return false;
    }

    if (! execute ("BEGIN IMMEDIATE"))
        return false;

    // Par BPM/confianca que sera realmente persistido. Quando a analise nova
    // nao trouxe grade valida, este bloco evita o defeito de escrever um BPM
    // novo ao lado de uma grade antiga: recupera o par que corresponde a
    // grade que continua no banco.
    double effectiveBpm = result.bpm;
    double effectiveBpmConfidence = result.bpmConfidence;
    juce::String effectiveBpmSource = result.bpmSource.isNotEmpty()
                                        ? result.bpmSource
                                        : juce::String ("dsp_fallback");
    bool effectiveBpmValid = effectiveBpm > 0.0;

    juce::MemoryBlock existingActiveBlob;
    BeatGrid existingActive{};
    const bool hasExistingActive =
        readBeatGridRow (trackId, existingActiveBlob, existingActive);

    // A4 (plano de correcoes 2026-12-28): a grade anterior so pode ser
    // preservada como par coherente do BPM quando descreve O MESMO
    // conteudo que esta a ser gravado. O content_hash persistido em
    // `tracks` e o do conteudo da analise ANTERIOR: quando ambos os hashes
    // sao conhecidos e DIFERENTES, o ficheiro mudou desde la — grade e par
    // BPM pertencem a OUTRO conteudo, e guarda-los ao lado do
    // hash/waveform/tom novos criava a linha mista que
    // hasReusableAnalysis() depois congelava como reutilizavel para
    // sempre (e o callback tardio do deck aplicava BPM novo + grade
    // antiga). Hash vazio de qualquer lado = sem evidencia de mudanca:
    // vale a regra M7 (reanalise sem grade nao destroi a linha
    // existente) — e um cacheKey sem hash nunca e reutilizavel pela
    // cache de qualquer forma.
    juce::String persistedContentHash;
    {
        Statement hs;
        if (prepare ("SELECT content_hash FROM tracks WHERE id = ?", hs)
            && hs.bindInt64 (1, trackId)
            && hs.step())
            persistedContentHash = hs.columnText (0);
        hs.reset();
    }

    const bool contentChanged =
        ! persistedContentHash.isEmpty()
        && ! cacheKey.contentHash.isEmpty()
        && persistedContentHash != cacheKey.contentHash;

    if (! result.beatGrid.isValid() && hasExistingActive && ! contentChanged)
    {
        double previousBpm = 0.0;
        double previousConfidence = 0.0;
        juce::String previousSource;

        if (loadAnalysisTempo (trackId, previousBpm, previousConfidence, previousSource))
        {
            effectiveBpm = previousBpm;
            effectiveBpmConfidence = previousConfidence;
            effectiveBpmSource = previousSource.isNotEmpty()
                                   ? previousSource
                                   : juce::String ("preserved_analysis");
            effectiveBpmValid = effectiveBpm > 0.0;
        }
        else if (existingActive.isValid())
        {
            effectiveBpm = existingActive.bpm;
            effectiveBpmConfidence = existingActive.confidence;
            effectiveBpmSource = "beat_grid_preserved";
            effectiveBpmValid = effectiveBpm > 0.0;
        }
    }

    // 1) analysis_results — o registo de auditoria do resultado detectado.
    {
        Statement s;
        if (! prepare ("INSERT INTO analysis_results (track_id, analyzer_version, bpm, "
                       "bpm_confidence, bpm_source, key_classical, key_camelot, key_confidence, "
                       "model_id, model_version, file_size, file_mtime_ms, completed_at) "
                       "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?) "
                       "ON CONFLICT(track_id) DO UPDATE SET "
                       "analyzer_version = excluded.analyzer_version, "
                       "bpm = excluded.bpm, "
                       "bpm_confidence = excluded.bpm_confidence, "
                       "bpm_source = excluded.bpm_source, "
                       "key_classical = excluded.key_classical, "
                       "key_camelot = excluded.key_camelot, "
                       "key_confidence = excluded.key_confidence, "
                       "model_id = excluded.model_id, "
                       "model_version = excluded.model_version, "
                       "file_size = excluded.file_size, "
                       "file_mtime_ms = excluded.file_mtime_ms, "
                       "completed_at = excluded.completed_at", s))
        { (void) execute ("ROLLBACK"); return false; }

        const juce::int64 now = juce::Time::getCurrentTime().toMilliseconds();
        if (! s.bindInt64 (1, trackId)
            || ! s.bindInt64 (2, cacheKey.analyzerVersion)
            || ! s.bindDouble (3, effectiveBpm)
            || ! s.bindDouble (4, effectiveBpmConfidence)
            || ! s.bindText (5, effectiveBpmSource)
            || ! s.bindText (6, result.keyClassical)
            || ! s.bindText (7, result.keyCamelot)
            || ! s.bindDouble (8, result.keyConfidence)
            || ! s.bindText (9, cacheKey.modelId)
            || ! s.bindText (10, cacheKey.modelVersion)
            || ! s.bindInt64 (11, cacheKey.fileSize)
            || ! s.bindInt64 (12, cacheKey.fileMtimeMs)
            || ! s.bindInt64 (13, now))
        { s.reset(); (void) execute ("ROLLBACK"); return false; }

        if (s.stepRaw() != SQLITE_DONE)
        { s.reset(); (void) execute ("ROLLBACK"); return false; }

        s.reset();
    }

    // 2) beat_grids — detectada + ativa.
    //
    // A grade ativa manual (userEdited) e preservada byte a byte; a ativa
    // automatica passa a ser a Dynamic detectada. Sem grade valida, nada
    // aqui e escrito: a grade anterior permanece intacta.
    //
    // M7 (causa raiz provada por probe): um juce::MemoryBlock vazio tem
    // getData() == nullptr, e o sqlite3_bind_blob() com ponteiro NULL liga
    // SQL NULL. Como `detected_grid`/`active_grid` sao BLOB NOT NULL, escrever
    // um bloco vazio falhava com SQLITE_CONSTRAINT no STEP — e a transacao
    // INTEIRA era desfeita: no fallback DSP (sem beats) a analise completa
    // (BPM, tom e waveform) nunca era persistida. Por isso uma analise sem
    // grade detectada nao escreve nada em beat_grids: nao ha nada de valido
    // para gravar em coluna NOT NULL, e a linha existente (tipicamente a
    // grade ativa editada pelo utilizador) fica INTACTA.
    if (! result.beatGrid.isValid())
    {
        // M7: sem grade detectada nao ha nada de valido para gravar nas
        // colunas NOT NULL. Escrever blobs vazios ligaria SQL NULL e faria
        // o STEP falhar com SQLITE_CONSTRAINT — a transacao inteira seria
        // desfeita e a analise (BPM, tom, waveform) nunca seria persistida.
        //
        // A linha existente fica INTACTA: uma reanalise que nao encontrou
        // beats nao pode sobrescrever nem esvaziar a grade que o utilizador
        // ve, e o registo da analise (etapa 1) e a waveform (etapa 3) seguem
        // normalmente.
        //
        // A4 — EXCEPCAO (conteudo alterado): quando o hash persistido e o
        // hash novo sao conhecidos e diferentes, a linha existente descreve
        // OUTRO conteudo. Deixa-la seria manter a incoerencia viva: hash +
        // waveform + tom novos ao lado de grade/BPM de outro ficheiro (a
        // cache congelava esse estado, e o deck alinhar batidas de um
        // conteudo que ja nao existe). Remover dentro da MESMA transacao e
        // registar no log: a proxima analise com grade reconstrui a linha.
        if (hasExistingActive && contentChanged)
        {
            Statement del;
            if (! prepare ("DELETE FROM beat_grids WHERE track_id = ?", del)
                || ! del.bindInt64 (1, trackId)
                || del.stepRaw() != SQLITE_DONE)
            { del.reset(); (void) execute ("ROLLBACK"); return false; }
            del.reset();

            juce::Logger::writeToLog ("[djdeck] A4: grade removida - o conteudo da faixa mudou "
                                      "desde a analise anterior (" + persistedContentHash.substring (0, 8)
                                      + " -> " + cacheKey.contentHash.substring (0, 8) + ")");
        }
    }
    else
    {
        const juce::MemoryBlock detectedBlob = encodeBeatGrid (result.beatGrid);

        // A linha existente ja foi lida na mesma transacao. O blob activo CRU
        // e reutilizado quando a grade activa e manual; qualquer outro caso
        // (automatica, ausente ou activa corrompida) passa a receber a grade
        // Dynamic detectada nova.
        juce::MemoryBlock activeBlob;

        if (hasExistingActive
            && existingActive.isValid()
            && existingActive.source == BeatGridSource::userEdited
            && ! existingActiveBlob.isEmpty())
        {
            activeBlob = existingActiveBlob;
        }
        else
        {
            activeBlob = detectedBlob;
        }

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
    }

    // 3) waveform_levels — o blob "jatm" pronto para o AudioThumbnail.
    {
        const juce::int64 samplesPerPoint = result.waveformSamplesPerPoint > 0
                                                ? result.waveformSamplesPerPoint : 1024;
        // Numero de pontos (miniaturas) do nivel: 1 + floor(total / samplesPerPoint),
        // a mesma formula do cabecalho "jatm".
        const juce::int64 pointCount = result.waveformTotalSamples > 0
                                           ? 1 + result.waveformTotalSamples / samplesPerPoint
                                           : 0;

        Statement s;
        if (! prepare ("INSERT INTO waveform_levels (track_id, samples_per_point, num_channels, "
                       "sample_rate, total_samples, point_count, data) "
                       "VALUES (?, ?, ?, ?, ?, ?, ?) "
                       "ON CONFLICT(track_id, samples_per_point) DO UPDATE SET "
                       "num_channels = excluded.num_channels, "
                       "sample_rate = excluded.sample_rate, "
                       "total_samples = excluded.total_samples, "
                       "point_count = excluded.point_count, "
                       "data = excluded.data", s))
        { (void) execute ("ROLLBACK"); return false; }

        if (! s.bindInt64 (1, trackId)
            || ! s.bindInt64 (2, samplesPerPoint)
            || ! s.bindInt64 (3, result.waveformNumChannels)
            || ! s.bindInt64 (4, result.waveformSampleRate)
            || ! s.bindInt64 (5, result.waveformTotalSamples)
            || ! s.bindInt64 (6, pointCount)
            || ! s.bindBlob (7, result.waveformPeaks))
        { s.reset(); (void) execute ("ROLLBACK"); return false; }

        if (s.stepRaw() != SQLITE_DONE)
        { s.reset(); (void) execute ("ROLLBACK"); return false; }

        s.reset();
    }

    // 4) Faixa — estado da verificacao + cache.
        //
        // ATENCAO (integridade da tag): tagged_bpm e tagged_key sao a TAG DO
        // FICHEIRO, e a analise nao as escreve. Escrever aqui tornava a coluna
        // circular — o valor passava a ser sempre o do nosso detector, e a
        // biblioteca perdia a unica referencia independente que tem. O resultado
        // detectado vive em analysis_results (bloco 1); a UI escolhe entre os
        // dois. content_hash e' a excepcao legitima: descreve o ficheiro que
        // FOI analisado, nao um valor detectado.
        {
            const bool hashValid = ! result.contentHash.isEmpty();

            Statement s;
            if (! prepare ("UPDATE tracks SET "
                           "content_hash = CASE WHEN ? THEN ? ELSE content_hash END, "
                           "analysis_status = 'done', analysis_error = '', updated_at = ? "
                           "WHERE id = ?", s))
            { (void) execute ("ROLLBACK"); return false; }

            const juce::int64 now = juce::Time::getCurrentTime().toMilliseconds();
            if (! s.bindInt64 (1, hashValid ? 1 : 0)
                || ! s.bindText (2, result.contentHash)
                || ! s.bindInt64 (3, now)
                || ! s.bindInt64 (4, trackId))
            { s.reset(); (void) execute ("ROLLBACK"); return false; }

        if (s.stepRaw() != SQLITE_DONE)
        { s.reset(); (void) execute ("ROLLBACK"); return false; }

        s.reset();
    }

    if (! execute ("COMMIT"))
    {
        (void) execute ("ROLLBACK");
        return false;
    }

    lastError.clear();
    return true;
}

//==============================================================================
bool LibraryDatabase::hasReusableAnalysis (juce::int64 trackId,
                                            const AnalysisCacheKey& cacheKey) const
{
    if (dbHandle == nullptr || trackId < 0)
        return false;

    Statement s;
    if (! prepare ("SELECT a.analyzer_version, a.model_version, a.model_id, "
                   "a.file_size, a.file_mtime_ms, t.content_hash "
                   "FROM analysis_results a JOIN tracks t ON t.id = a.track_id "
                   "WHERE a.track_id = ?", s))
        return false;

    if (! s.bindInt64 (1, trackId))
    { s.reset(); return false; }

    bool reusable = false;

    if (s.step())
    {
        reusable = s.columnInt64 (0) == cacheKey.analyzerVersion
                && s.columnText (1) == cacheKey.modelVersion
                && s.columnText (2) == cacheKey.modelId
                && s.columnInt64 (3) == cacheKey.fileSize
                && s.columnInt64 (4) == cacheKey.fileMtimeMs
                // Exige um hash REAL: sem ele voltariamos ao comportamento
                // antigo (size+mtime), que e exatamente o defeito A5.
                && cacheKey.contentHash.isNotEmpty()
                && s.columnText (5) == cacheKey.contentHash;
    }

    s.reset();
    return reusable;
}

//==============================================================================
bool LibraryDatabase::loadWaveformLevels (juce::int64 trackId,
                                          int samplesPerPoint,
                                          juce::MemoryBlock& blobOut) const
{
    if (dbHandle == nullptr || trackId < 0 || samplesPerPoint <= 0)
        return false;

    Statement s;
    if (! prepare ("SELECT data FROM waveform_levels "
                   "WHERE track_id = ? AND samples_per_point = ?", s))
        return false;

    if (! s.bindInt64 (1, trackId) || ! s.bindInt64 (2, samplesPerPoint))
        return false;

    if (! s.step())
        return false;

    // O SELECT devolve UMA coluna ("data"), logo o indice 0 — como em
    // todos os outros leitores deste arquivo.
    blobOut = s.columnBlob (0);
    return blobOut.getSize() > 0;
}

bool LibraryDatabase::loadAnalysisResult (juce::int64 trackId,
                                           AnalysisResult& resultOut) const
{
    if (dbHandle == nullptr || trackId < 0)
        return false;

    Statement s;
    if (! prepare ("SELECT bpm, bpm_confidence, bpm_source, key_classical, key_camelot, "
                   "key_confidence FROM analysis_results WHERE track_id = ?", s))
        return false;

    if (! s.bindInt64 (1, trackId))
    { s.reset(); return false; }

    bool found = false;

    if (s.step())
    {
        resultOut.trackId = trackId;
        resultOut.bpm = s.columnDouble (0);
        resultOut.bpmConfidence = s.columnDouble (1);
        resultOut.bpmSource = s.columnText (2);
        resultOut.keyClassical = s.columnText (3);
        resultOut.keyCamelot = s.columnText (4);
        resultOut.keyConfidence = s.columnDouble (5);
        found = true;
    }

    s.reset();
    return found;
}


//==============================================================================
// Pastas de playlist (arvore virtual). Nenhuma funcao toca ficheiros no disco.

juce::Array<PlaylistFolderRecord> LibraryDatabase::loadFolderTree() const
{
    juce::Array<PlaylistFolderRecord> out;
    Statement s;
    if (! prepare ("SELECT id, name, parent_id FROM playlist_folders ORDER BY id", s))
        return out;
    while (s.step())
        out.add ({ s.columnInt64 (0), s.columnText (1), s.columnInt64 (2) });
    return out;
}

juce::int64 LibraryDatabase::createFolder (const juce::String& name, juce::int64 parentId)
{
    if (name.isEmpty())
        return -1;

    Statement s;
    if (! prepare ("INSERT INTO playlist_folders (name, parent_id) VALUES (?, ?)", s))
        return -1;

    const bool bound = s.bindText (1, name)
                    && (parentId > 0 ? s.bindInt64 (2, parentId) : s.bindNull (2));
    if (! bound || s.stepRaw() != SQLITE_DONE)
        return -1;

    return sqlite3_last_insert_rowid (dbHandle);
}

bool LibraryDatabase::renameFolder (juce::int64 id, const juce::String& newName)
{
    if (newName.isEmpty() || id <= 0)
        return false;

    Statement s;
    if (! prepare ("UPDATE playlist_folders SET name = ? WHERE id = ?", s))
        return false;
    if (! s.bindText (1, newName) || ! s.bindInt64 (2, id))
        return false;
    return s.stepRaw() == SQLITE_DONE;
}

bool LibraryDatabase::deleteFolder (juce::int64 id)
{
    if (id <= 0)
        return false;

    Statement s;
    if (! prepare ("DELETE FROM playlist_folders WHERE id = ?", s))
        return false;
    if (! s.bindInt64 (1, id))
        return false;
    return s.stepRaw() == SQLITE_DONE;
}

bool LibraryDatabase::moveFolder (juce::int64 id, juce::int64 newParentId)
{
    if (id <= 0 || id == newParentId)
        return false;

    // Guarda contra ciclo: sobe a cadeia de ancestrais do destino e recusa
    // se `id` aparecer nela. A UI ainda nao expoe mover, mas o banco protege.
    juce::int64 cursor = newParentId;
    int depth = 0;
    while (cursor > 0 && depth++ < 1000)
    {
        if (cursor == id)
            return false;

        Statement ancestor;
        if (! prepare ("SELECT parent_id FROM playlist_folders WHERE id = ?", ancestor))
            return false;
        if (! ancestor.bindInt64 (1, cursor))
            return false;
        if (! ancestor.step())
            break;                      // destino inexistente: trata como raiz
        cursor = ancestor.columnInt64 (0);
    }

    Statement s;
    if (! prepare ("UPDATE playlist_folders SET parent_id = ? WHERE id = ?", s))
        return false;
    const bool bound = s.bindInt64 (2, id)
                    && (newParentId > 0 ? s.bindInt64 (1, newParentId) : s.bindNull (1));
    if (! bound)
        return false;
    return s.stepRaw() == SQLITE_DONE;
}


//==============================================================================
// Playlists virtuais.

juce::Array<PlaylistRecord> LibraryDatabase::loadPlaylists() const
{
    juce::Array<PlaylistRecord> out;
    Statement s;
    if (! prepare ("SELECT id, name, folder_id FROM playlists ORDER BY id", s))
        return out;
    while (s.step())
        out.add ({ s.columnInt64 (0), s.columnText (1), s.columnInt64 (2) });
    return out;
}

juce::int64 LibraryDatabase::createPlaylist (const juce::String& name, juce::int64 folderId)
{
    if (name.isEmpty())
        return -1;

    Statement s;
    if (! prepare ("INSERT INTO playlists (name, folder_id) VALUES (?, ?)", s))
        return -1;
    const bool bound = s.bindText (1, name)
                    && (folderId > 0 ? s.bindInt64 (2, folderId) : s.bindNull (2));
    if (! bound || s.stepRaw() != SQLITE_DONE)
        return -1;
    return sqlite3_last_insert_rowid (dbHandle);
}

bool LibraryDatabase::renamePlaylist (juce::int64 id, const juce::String& newName)
{
    if (newName.isEmpty() || id <= 0)
        return false;
    Statement s;
    if (! prepare ("UPDATE playlists SET name = ? WHERE id = ?", s))
        return false;
    if (! s.bindText (1, newName) || ! s.bindInt64 (2, id))
        return false;
    return s.stepRaw() == SQLITE_DONE;
}

bool LibraryDatabase::deletePlaylist (juce::int64 id)
{
    if (id <= 0)
        return false;
    Statement s;
    if (! prepare ("DELETE FROM playlists WHERE id = ?", s))
        return false;
    if (! s.bindInt64 (1, id))
        return false;
    return s.stepRaw() == SQLITE_DONE;
}

bool LibraryDatabase::movePlaylist (juce::int64 id, juce::int64 newFolderId)
{
    if (id <= 0)
        return false;

    // 0 e' a raiz (NULL na coluna) — nao existe linha de pasta. Qualquer
    // outro id tem de existir de facto: sem esta guarda, um -1 ou um id
    // inexistente gravavam um folder_id orfao — a playlist saia da arvore
    // sem ninguem a poder ver.
    if (newFolderId < 0)
        return false;

    if (newFolderId > 0)
        {
            Statement s;
            if (! prepare ("SELECT 1 FROM playlist_folders WHERE id = ?", s))
                return false;
            if (! s.bindInt64 (1, newFolderId))
                return false;
            if (! s.step())
                return false;          // pasta inexistente
            s.reset();
        }

        Statement s;
    if (! prepare ("UPDATE playlists SET folder_id = ? WHERE id = ?", s))
        return false;
    // folderId == 0 e' a raiz: gravar NULL, senao viola a FK.
    const bool bound = s.bindInt64 (2, id)
                    && (newFolderId > 0 ? s.bindInt64 (1, newFolderId) : s.bindNull (1));
    if (! bound)
        return false;
    return s.stepRaw() == SQLITE_DONE;
}


//==============================================================================
// Associacao faixa <-> playlist.

bool LibraryDatabase::addTracksToPlaylist (juce::int64 playlistId,
                                           const juce::Array<juce::int64>& trackIds)
{
    if (playlistId <= 0 || trackIds.isEmpty())
        return false;
    if (! execute ("BEGIN IMMEDIATE"))
        return false;

    bool ok = true;
    Statement s;
    if (! prepare ("INSERT OR IGNORE INTO playlist_tracks (playlist_id, track_id, position) "
                   "SELECT ?, ?, COALESCE(MAX(position) + 1, 0) "
                   "FROM playlist_tracks WHERE playlist_id = ?", s))
        ok = false;

    for (const auto trackId : trackIds)
    {
        if (! ok) break;
        s.reset();
        ok = s.bindInt64 (1, playlistId)
          && s.bindInt64 (2, trackId)
          && s.bindInt64 (3, playlistId)
          && s.stepRaw() == SQLITE_DONE;
    }

    if (ok) ok = execute ("COMMIT");
    else    (void) execute ("ROLLBACK");
    return ok;
}

bool LibraryDatabase::removeTrackFromPlaylist (juce::int64 playlistId, juce::int64 trackId)
{
    if (playlistId <= 0 || trackId < 0)
        return false;
    Statement s;
    if (! prepare ("DELETE FROM playlist_tracks WHERE playlist_id = ? AND track_id = ?", s))
        return false;
    return s.bindInt64 (1, playlistId)
        && s.bindInt64 (2, trackId)
        && s.stepRaw() == SQLITE_DONE;
}

juce::Array<juce::int64> LibraryDatabase::loadPlaylistTrackIds (juce::int64 playlistId) const
{
    juce::Array<juce::int64> out;
    if (playlistId <= 0)
        return out;
    Statement s;
    if (! prepare ("SELECT track_id FROM playlist_tracks WHERE playlist_id = ? "
                   "ORDER BY position, track_id", s))
        return out;
    if (! s.bindInt64 (1, playlistId))
        return out;
    while (s.step())
        out.add (s.columnInt64 (0));
    return out;
}

juce::Array<PlaylistRecord> LibraryDatabase::loadPlaylistsForTrack (juce::int64 trackId) const
{
    juce::Array<PlaylistRecord> out;
    if (trackId < 0)
        return out;

    Statement s;
    if (! prepare ("SELECT p.id, p.name, p.folder_id "
                   "FROM playlists p "
                   "JOIN playlist_tracks pt ON pt.playlist_id = p.id "
                   "WHERE pt.track_id = ? "
                   "ORDER BY p.name COLLATE NOCASE, p.id", s))
        return out;
    if (! s.bindInt64 (1, trackId))
        return out;
    while (s.step())
        out.add ({ s.columnInt64 (0), s.columnText (1), s.columnInt64 (2) });
    return out;
}

juce::Array<juce::int64> LibraryDatabase::loadPlaylistFolderTrackIds (juce::int64 folderId) const
{
    juce::Array<juce::int64> out;
    if (folderId <= 0)
        return out;

    // CTE recursiva: a propria pasta mais todos os descendentes; DISTINCT
    // deduplica por track_id; ORDER BY torna o resultado deterministico.
    Statement s;
    if (! prepare ("WITH RECURSIVE subtree(id) AS ("
                   "  SELECT ?"
                   "  UNION ALL"
                   "  SELECT f.id FROM playlist_folders f JOIN subtree t ON f.parent_id = t.id"
                   ") "
                   "SELECT DISTINCT pt.track_id "
                   "  FROM playlist_tracks pt "
                   "  JOIN playlists p ON p.id = pt.playlist_id "
                   " WHERE p.folder_id IN (SELECT id FROM subtree) "
                   " ORDER BY pt.track_id", s))
        return out;
    if (! s.bindInt64 (1, folderId))
        return out;
    while (s.step())
        out.add (s.columnInt64 (0));
    return out;
}

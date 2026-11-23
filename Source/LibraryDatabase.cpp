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

bool Statement::step()
{
    if (stmt == nullptr)
        return false;

    return sqlite3_step (stmt) == SQLITE_ROW;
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

bool LibraryDatabase::prepare (const juce::String& sql, Statement& outStatement)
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
        "  analysis_status TEXT NOT NULL DEFAULT 'queued',"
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

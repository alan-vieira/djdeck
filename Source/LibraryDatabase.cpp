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

    // Schema inicial: versao 1. Tarefas posteriores estendem este schema.
    if (! execUserVersion ())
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

bool LibraryDatabase::execUserVersion ()
{
    if (dbHandle == nullptr)
        return false;

    // Fixed literal PRAGMA — no dynamic SQL concatenation, per spec.
    sqlite3_stmt* stmt = nullptr;
    const int rc = sqlite3_prepare_v2 (dbHandle,
                                       "PRAGMA user_version = 1;",
                                       -1,
                                       &stmt,
                                       nullptr);

    if (rc != SQLITE_OK)
    {
        recordError (rc);
        return false;
    }

    const int stepResult = sqlite3_step (stmt);
    const bool ok = (stepResult == SQLITE_ROW || stepResult == SQLITE_DONE);

    if (! ok)
        recordError (stepResult);

    sqlite3_finalize (stmt);
    return ok;
}

void LibraryDatabase::recordError (int resultCode) const
{
    if (dbHandle != nullptr)
        lastError = juce::String::fromUTF8 (sqlite3_errmsg (dbHandle));
    else
        lastError = "SQLite error " + juce::String (resultCode);
}

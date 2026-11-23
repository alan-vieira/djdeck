#pragma once

// Wrapper RAII minimo sobre a API C do SQLite 3.54.1 (amalgamacao
// project-owned, baixada e compilada pelo CMake em Builds/_deps/sqlite-src).
//
// Nenhuma excecao escapa desta camada: erros do SQLite viram juce::String
// obtidos com sqlite3_errmsg() e podem ser consultados com getLastError().
//
// O JUCE 9 nao tem juce::SQLiteDatabase; esta e a camada de acesso ao banco
// da biblioteca de faixas (Source/LibraryDatabase.*).

#include <juce_core/juce_core.h>

struct sqlite3;
struct sqlite3_stmt;

// Consulta parametrizada preparada. O sqlite3_stmt e finalizado no
// destrutor; copias nao sao permitidas. Movimentacao e valida apos
// Statement::prepare() retornar true.
class Statement
{
public:
    Statement() = default;
    ~Statement();

    Statement (const Statement&) = delete;
    Statement& operator= (const Statement&) = delete;

    Statement (Statement&& other) noexcept;
    Statement& operator= (Statement&& other) noexcept;

    [[nodiscard]] bool bindText (int index, const juce::String& text);
    [[nodiscard]] bool bindInt64 (int index, juce::int64 value);
    [[nodiscard]] bool bindDouble (int index, double value);

    // true = houve linha e o cursor esta posicionado nela;
    // false = fim do conjunto (SQLITE_DONE) ou erro.
    [[nodiscard]] bool step();

    // Reinicia o statement para reutilizacao (os binds ja feitos sao mantidos).
    void reset();

    [[nodiscard]] bool isValid() const noexcept { return stmt != nullptr; }

    [[nodiscard]] juce::String columnText (int column) const;
    [[nodiscard]] juce::int64 columnInt64 (int column) const;
    [[nodiscard]] double columnDouble (int column) const;
    [[nodiscard]] juce::MemoryBlock columnBlob (int column) const;

private:
    friend class LibraryDatabase;

    Statement (sqlite3* database, sqlite3_stmt* statement) noexcept
        : db (database), stmt (statement) {}

    sqlite3* db = nullptr;
    sqlite3_stmt* stmt = nullptr;
};

// Banco de dados da biblioteca: abertura RAII, execucao e statements.
class LibraryDatabase
{
public:
    LibraryDatabase() = default;
    ~LibraryDatabase();

    LibraryDatabase (const LibraryDatabase&) = delete;
    LibraryDatabase& operator= (const LibraryDatabase&) = delete;

    // Abre (ou cria) o banco em `file`, executa o inicializador de esquema v1
    // (tabelas/indices IF NOT EXISTS, PRAGMA foreign_keys = ON, PRAGMA
    // user_version = 1) e deixa o esquema na versao 1. Retorna false em
    // falha; veja getLastError(). Bancos de versao futura nao suportada
    // falham em seguranca, sem mutar dados.
    bool open (const juce::File& file);

    // Fecha o banco (close_v2). Statements preparados devem ser destruidos
    // antes; caso contrario o fechamento fica adiado ate o ultimo deles.
    void close();

    [[nodiscard]] bool isOpen() const noexcept { return dbHandle != nullptr; }
    [[nodiscard]] juce::File getDatabaseFile() const noexcept { return databaseFile; }

    // Executa SQL sem vinculos de parametro.
    [[nodiscard]] bool execute (const juce::String& sql);

    // Prepara `sql` para execucao parametrizada. Retorna false em falha.
    [[nodiscard]] bool prepare (const juce::String& sql, Statement& outStatement);

    // Versao do esquema (PRAGMA user_version).
    [[nodiscard]] int getUserVersion() const;

    // Ultima mensagem de erro do SQLite (vazia quando a ultima operacao teve sucesso).
    [[nodiscard]] juce::String getLastError() const noexcept { return lastError; }

private:
    // Inicializador de esquema v1 idempotente: cria tabelas/indices com
    // IF NOT EXISTS (no-op em um banco v1 existente), habilita
    // PRAGMA foreign_keys = ON e deixa PRAGMA user_version = 1. Falha em
    // seguranca (sem mutar dados) se o banco ja estiver em uma versao
    // futura nao suportada (> 1).
    [[nodiscard]] bool initSchemaV1 ();
    [[nodiscard]] void recordError (int resultCode) const;

    sqlite3* dbHandle = nullptr;
    juce::File databaseFile;
    mutable juce::String lastError;
};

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
#include "Song.h"
#include "BeatGrid.h"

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
    [[nodiscard]] bool bindBlob (int index, const juce::MemoryBlock& blob);

    // true = houve linha e o cursor esta posicionado nela;
    // false = fim do conjunto (SQLITE_DONE) ou erro.
    [[nodiscard]] bool step();

    // Retorna o codigo bruto do sqlite3_step (SQLITE_ROW, SQLITE_DONE ou um
    // codigo de erro). Usado por migracao, que precisa distinguir "linha
    // pronta" de "falha na escrita" dentro de uma transacao.
    [[nodiscard]] int stepRaw();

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
    [[nodiscard]] bool prepare (const juce::String& sql, Statement& outStatement) const;

    // Versao do esquema (PRAGMA user_version).
    [[nodiscard]] int getUserVersion() const;

    // Ultima mensagem de erro do SQLite (vazia quando a ultima operacao teve sucesso).
    [[nodiscard]] juce::String getLastError() const noexcept { return lastError; }

    //==============================================================================
    // API de dominio: leitura, escrita e atualizacao de faixas da biblioteca.

    // Carrega todas as faixas persistidas, incluindo o trackId estavel e o
    // analysisStatus de cada uma. Usada na reabertura (cache de metadados).
    [[nodiscard]] juce::Array<Song> loadTracks();

    // Insere uma faixa nova ou atualiza os metadados de um path existente
    // (ON CONFLICT(path)). Nao toca em analysis_status, analysis_error nem em
    // linhas de analise/grade/onda. Retorna o trackId estavel da faixa.
    [[nodiscard]] juce::int64 upsertTrack (const Song& song);

    // Atualizacao de metadados mutaveis de uma faixa existente (identificada
    // por trackId). Preserva analysis_results, beat_grids e waveform_levels.
    // Nao altera analysis_status/analysis_error.
    [[nodiscard]] bool updateTrackMetadata (const Song& song);

    // Atualiza apenas o estado de verificacao e o erro de uma faixa.
    [[nodiscard]] bool updateAnalysisStatus (juce::int64 trackId,
                                             const juce::String& status,
                                             const juce::String& error);

    //==============================================================================
    // API de grades de batida (Task 6): detetada e ativa sao registros separados
    // e sao lidas/escritas explicitamente; nao ha merge implicito.
    [[nodiscard]] bool loadBeatGrids (juce::int64 trackId,
                                      BeatGrid& detectedOut,
                                      BeatGrid& activeOut) const;
    [[nodiscard]] bool saveBeatGrids (juce::int64 trackId,
                                      const BeatGrid& detected,
                                      const BeatGrid& active);
    [[nodiscard]] bool saveActiveBeatGrid (juce::int64 trackId, const BeatGrid& active);
    [[nodiscard]] bool replaceDetectedBeatGrid (juce::int64 trackId, const BeatGrid& newlyDetected);

    // Substitui todo o conteudo da playlist numa unica transacao: upsert de
    // cada faixa da lista e remocao das faixas que sairam dela. As linhas de
    // analise/grade/onda das faixas que permanecem sao preservadas (cascade
    // apenas remove as das faixas excluidas). Retorna false e faz rollback
    // se qualquer operacao falhar.
    [[nodiscard]] bool replaceTracks (const juce::Array<Song>& songs);

    // Migracao transacional e idempotente do XML legado. Retorna o numero de
    // faixas importadas; retorna 0 e não importa nada se o banco ja contiver
    // faixas (deixa a biblioteca existente como autoridade). Em caso de
    // falha no meio do caminho, faz rollback e retorna 0.
    int migrateFromXml (const juce::Array<Song>& songs);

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

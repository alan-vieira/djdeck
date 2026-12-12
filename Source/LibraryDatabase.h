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
#include "AnalysisResult.h"
#include "PlaylistRecords.h"

struct sqlite3;
struct sqlite3_stmt;

//==============================================================================
// Chave de cache de uma analise (Task 8, Step 4).
//
// Reutiliza-se o resultado anterior quando o FICHEIRO e o VERSAO DO
// ANALISADOR/MODELO nao mudaram. O snapshot do ficheiro (size + mtime) e
// persistido junto do resultado — sem ele, uma reabertura do app nao
// conseguiria saber se a analise anterior ainda vale.
struct AnalysisCacheKey
{
    juce::int64 fileSize = 0;
    juce::int64 fileMtimeMs = 0;
    int analyzerVersion = 1;
    juce::String modelId;
    juce::String modelVersion;

    // A5: SHA-256 dos bytes. tamanho + mtime nao bastam: alterar o ficheiro
    // preservando ambos reaproveitaria um resultado obsoleto.
    juce::String contentHash;
};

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
    [[nodiscard]] bool bindNull (int index);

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

    // Mesma leitura, mas com resultado explicito: devolve false se a consulta
    // falhar (banco fechado, tabela ausente, erro de SQL). Usada por quem
    // precisa distinguir "biblioteca vazia" de "leitura falhou" antes de
    // persistir — ver A1 na auditoria de 2026-11-30.
    [[nodiscard]] bool loadTracks (juce::Array<Song>& out);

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
    // Sincroniza a tabela `tracks` com `songs`.
    //
    // ATENCAO (A1): allowRemovals=false desliga a clausula DELETE. Chamadores
    // que podem estar com uma lista vazia por FALHA DE LEITURA (e nao por
    // acao do usuario) devem passar false — caso contrario uma leitura
    // mal-sucedida apaga permanentemente todas as faixas e suas analises.
    [[nodiscard]] bool replaceTracks (const juce::Array<Song>& songs,
                                      bool allowRemovals = true);

    // Migracao transacional e idempotente do XML legado. Retorna o numero de
    // faixas importadas; retorna 0 e não importa nada se o banco ja contiver
    // faixas (deixa a biblioteca existente como autoridade). Em caso de
    // falha no meio do caminho, faz rollback e retorna 0.
    int migrateFromXml (const juce::Array<Song>& songs);

    //==============================================================================
    // Persistencia transacional da analise (Task 8).

    // Grava analysis_results, beat_grids e waveform_levels e substitui os
    // valores EFETIVOS da faixa (BPM/key) numa UNICA transacao. Qualquer
    // falha faz rollback completo: nada e gravado. Deteccoes ausentes ou
    // invalidas nao substituem o valor efetivo anterior — o campo mantem o
    // que ja estava.
    //
    // A grade ativa manual (userEdited) e preservada byte a byte. Uma grade
    // ativa automatica e substituida pela nova grade detectada Dynamic. Uma
    // reanalise sem grade detectada nao combina um BPM novo com a grade
    // anterior: preserva o par BPM/confianca que corresponde a essa grade.
    [[nodiscard]] bool persistAnalysisResult (juce::int64 trackId,
                                              const AnalysisResult& result,
                                              const AnalysisCacheKey& cacheKey);

    // Verdadeiro se existe uma analise persistida cuja chave de cache
    // coincide com `cacheKey` (mesmo ficheiro, mesmo analisador e modelo).
    [[nodiscard]] bool hasReusableAnalysis (juce::int64 trackId,
                                            const AnalysisCacheKey& cacheKey) const;

    // Carrega a analise persistida de uma faixa (auditoria / reuso).
    [[nodiscard]] bool loadAnalysisResult (juce::int64 trackId,
                                           AnalysisResult& resultOut) const;

    //==============================================================================
    // API de waveform (Task 9, Step 4).
    //
    // Carrega o blob de picos ("jatm", formato do juce::AudioThumbnail) da
    // tabela waveform_levels para a faixa e para o nivel pedido.
    //
    // `samplesPerPoint` e o nivel de resolucao (1024 para a mini waveform,
    // 2048 para a big waveform). Retorna false se esse nivel nao existir:
    // o blob pode existir so num nivel (a analise grava 1024), e nesse caso
    // o chamador decide se agrega ou usa o caminho de decodificacao.
    //
    // O blob devolvido e uma COPIA: o chamador pode_move-lo para o
    // AudioThumbnail sem afectar a base de dados.
    [[nodiscard]] bool loadWaveformLevels (juce::int64 trackId,
                                          int samplesPerPoint,
                                          juce::MemoryBlock& blobOut) const;

    //==============================================================================
    // Navegacao da biblioteca: pastas de playlist (arvore virtual).
    // Nenhuma destas funções toca ficheiros de audio no disco.

    [[nodiscard]] juce::Array<PlaylistFolderRecord> loadFolderTree() const;
    [[nodiscard]] juce::int64 createFolder (const juce::String& name, juce::int64 parentId);
    [[nodiscard]] bool renameFolder (juce::int64 id, const juce::String& newName);
    [[nodiscard]] bool deleteFolder (juce::int64 id);
    [[nodiscard]] bool moveFolder (juce::int64 id, juce::int64 newParentId);

    //==============================================================================
    // Playlists virtuais.

    [[nodiscard]] juce::Array<PlaylistRecord> loadPlaylists() const;
    [[nodiscard]] juce::int64 createPlaylist (const juce::String& name, juce::int64 folderId);
    [[nodiscard]] bool renamePlaylist (juce::int64 id, const juce::String& newName);
    [[nodiscard]] bool deletePlaylist (juce::int64 id);
    [[nodiscard]] bool movePlaylist (juce::int64 id, juce::int64 newFolderId);

    // Associacao faixa <-> playlist.

    [[nodiscard]] bool addTracksToPlaylist (juce::int64 playlistId,
                                            const juce::Array<juce::int64>& trackIds);
    [[nodiscard]] bool removeTrackFromPlaylist (juce::int64 playlistId, juce::int64 trackId);
    [[nodiscard]] juce::Array<juce::int64> loadPlaylistTrackIds (juce::int64 playlistId) const;

    // As playlists que CONTEM a faixa, ordenadas por nome. Serve o menu
    // "remover de ..." fora de uma playlist concreta: la o destino tem de ser
    // escolhido, e so o banco sabe onde a faixa esta.
    [[nodiscard]] juce::Array<PlaylistRecord> loadPlaylistsForTrack (juce::int64 trackId) const;
    [[nodiscard]] juce::Array<juce::int64> loadPlaylistFolderTrackIds (juce::int64 folderId) const;

    //==============================================================================
    // Versao do esquema suportada por esta build.
    //
    // v2: analysis_results ganhou file_size/file_mtime_ms (o snapshot do
    // ficheiro no momento da analise), que forma a chave de cache.
    // v3: playlist_folders/playlists/playlist_tracks (navegacao da biblioteca).
    static constexpr int schemaVersion = 3;

private:
    // Inicializador de esquema idempotente: cria tabelas/indices com
    // IF NOT EXISTS (no-op em um banco existente), aplica a migracao
    // v1 -> v2 quando preciso, habilita PRAGMA foreign_keys = ON e deixa
    // PRAGMA user_version = schemaVersion. Falha em seguranca (sem mutar
    // dados) se o banco ja estiver em uma versao futura nao suportada.
    [[nodiscard]] bool initSchema ();

    // Verdadeiro se a tabela `table` tem a coluna `column`. Usado pela
    // migracao v1 -> v2, que precisa ser idempotente mesmo que uma migracao
    // anterior tenha falhado a meio.
    [[nodiscard]] bool tableHasColumn (const juce::String& table,
                                       const juce::String& column) const;

    // Le a linha de beat_grids da faixa. Devolve o blob activo CRU e, quando
    // ele decodifica, tambem a grade activa. Uma linha inexistente devolve
    // false; um blob activo corrompido devolve true com grid invalida.
    [[nodiscard]] bool readBeatGridRow (juce::int64 trackId,
                                        juce::MemoryBlock& activeBlobOut,
                                        BeatGrid& activeGridOut) const;

    // Le o par BPM/confianca persistido anteriormente (auditoria da analise
    // detectada). Usado para nao escrever um BPM novo ao lado de uma grade
    // antiga quando a nova analise nao tem grade valida.
    [[nodiscard]] bool loadAnalysisTempo (juce::int64 trackId,
                                          double& bpmOut,
                                          double& confidenceOut,
                                          juce::String& sourceOut) const;

    // Backfill idempotente das grades gravadas com o estimador antigo
    // (P0, Task 4). Redeve o BPM dos timestamps detectados, promove a
    // activa AUTOMATICA a Dynamic detectada e preserva a activa manual
    // (userEdited) byte a byte. Linhas corrompidas ou com detectada nao
    // Dynamic ficam intactas. Chamado em open() depois de initSchema();
    // uma falha faz ROLLBACK completo e nao impede a abertura do banco.
    [[nodiscard]] bool repairBeatGrids();

    [[nodiscard]] void recordError (int resultCode) const;

    sqlite3* dbHandle = nullptr;
    juce::File databaseFile;
    mutable juce::String lastError;
};

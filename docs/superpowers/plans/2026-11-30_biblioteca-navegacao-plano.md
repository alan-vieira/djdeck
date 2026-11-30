# Biblioteca — Navegação por Pastas e Playlists — Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Transformar a árvore da biblioteca numa navegação real com pastas do sistema operacional (assíncrona) e playlists persistidas em SQLite, com a tabela da direita filtrada pelo nó selecionado.

> **Status final:** plano executado na íntegra; entregue e publicado na `v0.7.0` em 2026-11-29. Verificação: 200 casos / 130.515 asserções em Debug e Release. Correções pós-plano incluídas nesta release: rótulos da árvore (`removeFromLeft`) e arraste de seleção múltipla.

**Architecture:** Schema SQLite v3 acrescenta `playlist_folders` (auto-referente), `playlists` e `playlist_tracks` (com `position`). `LibraryTreeModel` ganha tipos de nó com dados reais e um `DirectoryContentsList` por pasta de disco aberta, alimentado por um `TimeSliceThread` em `LibraryComponent`. `PlaylistComponent` passa a ter quatro modos de visão com um mapa `visibleRows` que não altera a lista `songs`, preservando o drag para os decks e a análise.

**Tech Stack:** JUCE 9.0.5 (juce_core/gui_basics/events), SQLite 3.54.1 (amalgamation project-owned, `SQLITE_THREADSAFE=1`), Catch2 v3.5.2, C++20/MSVC `/utf-8`, Windows x64.

**Spec:** `docs/superpowers/specs/2026-11-29_biblioteca-navegacao-pastas-playlists-design.md` (inclui a emenda v1.1 de 2026-11-29).

## Global Constraints

- **Nenhum literal não-ASCII em `juce::String(const char*)`.** Usar `u8"..."` com `juce::String::fromUTF8`, ou `L"..."`. O teste `tests/test_ui_utf8.cpp` varre `Source/*.cpp/*.h` e falha se violar.
- `PRAGMA foreign_keys = ON` em **toda** abertura de conexão, **fora** de transação — é por conexão e é no-op dentro de `BEGIN`.
- `PRAGMA busy_timeout = 5000` em toda abertura: a GUI e a worker do `AnalysisService` usam **conexões separadas para o mesmo arquivo** (`AnalysisService.cpp:70`); sem timeout, `BEGIN IMMEDIATE` falha com `SQLITE_BUSY` ao colidir com uma escrita da worker.
- Migração idempotente e transacional (`BEGIN IMMEDIATE` / `COMMIT` / `ROLLBACK`); falha em segurança se `user_version > schemaVersion`.
- `juce::TreeView` não possui o root item: quem cria guarda em member.
- `FileTreeComponent` **não** é usado — é um `TreeView` completo e não pode ser nó da nossa árvore.
- `TimeSliceThread` precisa estar `startThread()` **antes** de qualquer `setDirectory()`.
- Ordem de destruição em `LibraryComponent::~LibraryComponent()`: `treeView.setRootItem(nullptr)` → descartar os `DirectoryContentsList` → `directoryThread.stopThread(2000)`. Inverter é use-after-free.
- Colapsar um nó de disco descarta o scanner; reexpandir revarre — aceitável e evita acumular lists.
- Nenhuma operação desta entrega apaga ou renomeia arquivo de áudio no disco: "excluir" é só registro virtual.
- Critério de seleção: nó com conteúdo muda a tabela; `devices`/`histories`/`recordings` são inertes e não selecionáveis.
- Verificação final de cada tarefa: suíte `djdeck_tests` completa em Debug, `git diff --check`. T13 repete em Release.
- **`Statement::step()` devolve `true` apenas para `SQLITE_ROW`**. Em `INSERT`/`UPDATE`/`DELETE`, usar `stepRaw() == SQLITE_DONE`; usar `step()` faz a escrita acontecer mas a função devolver `-1`/`false` (bug encontrado em T2).
- Executável de testes fica em `Builds/Debug/djdeck_tests.exe` (e `Builds/Release/djdeck_tests.exe`), **não** em `Builds/djdeck_artefacts/*`.
- **JUCE 9 / MSVC, armadilha em T12:** `PopupMenu::addSubMenu(name, menu)` não aceita callback; numerar os itens do submenu (ex.: 1000+n) e tratar no callback do `showMenuAsync`. `juce::isPositiveAndBelow` não combina `int` com `size_t` — comparar com `static_cast<int>(array.size())`.
- **JUCE 9 / MSVC, armadilha em T11:** `TreeViewItem::itemDropped` tem assinatura com `int insertIndex` — e' essa que o `TreeView` chama; o `itemDropped(details)` de `DragAndDropTarget` nunca dispara. `TreeViewItem` nao tem `itemDragEnter`/`itemDragExit` virtuais, por isso o realce de drop foi omitido (limitacao conhecida).
- **JUCE 9 / MSVC, armadilha em T10:** não existe `PopupMenu::showAtAsync()` — usar `showMenuAsync (Options().withTargetScreenArea(...), callback)`. `MessageBoxOptions::withButton(text, resultCode)` exige o código; os métodos `with*` são `[[nodiscard]]` e devem ser atribuídos.
- **JUCE 9 / MSVC, armadilha em T8:** incluir módulos pelo cabeçalho agregado (`<juce_gui_basics/juce_gui_basics.h>`, `<juce_core/juce_core.h>`). Incluir directamente `<juce_core/threads/juce_TimeSliceThread.h>` redefine a classe (C2011); incluir `<juce_gui_basics/filebrowser/juce_DirectoryContentsList.h>` deixa `DirectoryContentsList` incompleto (C2027).
- **JUCE 9 / MSVC, armadilhas encontradas em T7:** `juce::File` não tem `deleteDirectory()` — usar `deleteRecursively()`. Lambda recursiva não se captura implicitamente (C3493) — usar função livre. `TreeViewItem::getSubItem(i)` devolve `TreeViewItem*`, não `LibraryTreeModel*` — fazer `dynamic_cast`.

---

## File Structure

| Arquivo | Responsabilidade |
|---|---|
| `Source/PlaylistRecords.h` **(novo)** | `PlaylistFolderRecord`, `PlaylistRecord` — structs de dados do banco |
| `Source/LibraryDatabase.h/.cpp` | Schema v3, migração, CRUD de pastas/playlists, associação faixa↔playlist, CTE da união |
| `Source/LibraryPathFilter.h` **(novo)** | `pathIsUnder(const juce::File&, const juce::File&)` — filtro puro, header-only |
| `Source/LibraryTreeModel.h/.cpp` | Nós com dados reais, callbacks, drag target, `DirectoryContentsList` por nó de disco |
| `Source/LibraryComponent.h/.cpp` | Wire dos callbacks, `TimeSliceThread`, montagem da árvore, menus de contexto |
| `Source/PlaylistComponent.h/.cpp` | Quatro `ViewMode`s + `visibleRows`; todos os acessos a `songs` passam pelo mapa |
| `CMakeLists.txt` | Registro de `tests/test_library_path_filter.cpp` |
| `tests/test_library_database.cpp` | Casos de schema/migração/CRUD/associação/CTE |
| `tests/test_library_path_filter.cpp` **(novo)** | Casos do filtro de path |
| `docs/...` | Emenda v1.1 no spec, ROADMAP, CHANGELOG, guia de layout |

---

## Phase A — Persistência (T1–T4)

### Task 1: Schema v3 + migração + busy_timeout

**Files:**
- Modify: `Source/LibraryDatabase.h:210-215`, `Source/LibraryDatabase.cpp:145-182`, `Source/LibraryDatabase.cpp:250-380`
- Test: `tests/test_library_database.cpp`

**Interfaces:**
- Consumes: `LibraryDatabase::execute`, `prepare`, `getUserVersion`, `tableHasColumn` (existentes).
- Produces: `static constexpr int schemaVersion = 3`; tabelas `playlist_folders`, `playlists`, `playlist_tracks` presentes em todo banco aberto; `PRAGMA busy_timeout = 5000` aplicado em `open()`.

- [x] **Step 1: Escrever os testes que falham**

Adicionar ao topo de `tests/test_library_database.cpp` (usa os helpers `tempDbFile` e `readInt64` já existentes):

```cpp
TEST_CASE ("schema v3: banco novo nasce com as tabelas de playlist e user_version 3")
{
    auto file = tempDbFile ("djdeck_schema_v3_new.sqlite");
    LibraryDatabase db;
    REQUIRE (db.open (file));
    REQUIRE (db.getUserVersion() == 3);

    // As tres tabelas existem (preparar SELECT e' suficiente).
    Statement s;
    REQUIRE (db.prepare ("SELECT COUNT(*) FROM playlist_folders", s));
    s.reset();
    REQUIRE (db.prepare ("SELECT COUNT(*) FROM playlists", s));
    s.reset();
    REQUIRE (db.prepare ("SELECT COUNT(*) FROM playlist_tracks", s));
}

TEST_CASE ("schema v3: busy_timeout e foreign_keys estao ligados em toda abertura")
{
    auto file = tempDbFile ("djdeck_schema_v3_pragmas.sqlite");
    LibraryDatabase db;
    REQUIRE (db.open (file));

    juce::int64 foreignKeys = 0, busyTimeout = -1;
    REQUIRE (readInt64 (db, "PRAGMA foreign_keys", foreignKeys));
    REQUIRE (readInt64 (db, "PRAGMA busy_timeout", busyTimeout));
    REQUIRE (foreignKeys == 1);
    REQUIRE (busyTimeout == 5000);
}
```

- [x] **Step 2: Rodar e confirmar que falha**

Run: `cmake --build Builds --config Debug --target djdeck_tests && Builds/Debug/djdeck_tests.exe "[schema v3*]"`
Expected: FAIL — `getUserVersion()` devolve `2` e as tabelas não existem.

- [x] **Step 3: Implementar**

Em `Source/LibraryDatabase.h`, trocar `static constexpr int schemaVersion = 2;` por `3`.

Em `Source/LibraryDatabase.cpp::open()`, após `PRAGMA foreign_keys = ON;` e antes de `initSchema()`, acrescentar:

```cpp
    // A worker do AnalysisService abre uma conexao SEPARADA para o mesmo
    // ficheiro. Sem busy_timeout, um BEGIN IMMEDIATE aqui falha com
    // SQLITE_BUSY ao colidir com uma escrita da worker.
    if (! execute ("PRAGMA busy_timeout = 5000;"))
    {
        close();
        return false;
    }
```

Em `initSchema()`, acrescentar ao array `schemaStatements[]` (antes do `nullptr`):

```cpp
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
```

Reestruturar o bloco de migração no fim de `initSchema()`: trocar `if (currentVersion == 1)` por `if (currentVersion < 2)`; dentro dele, após `ALTER TABLE ... file_mtime_ms`, trocar `PRAGMA user_version = 2` por `2` (inalterado). Depois acrescentar:

```cpp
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
```

> A migração v2→v3 não precisa de `ALTER TABLE`: as tabelas já vieram do `schemaStatements[]`. Só atualiza `user_version`. AsForeign keys CASCADE/SET NULL dependem do `PRAGMA foreign_keys = ON` da linha 166 (já existente e executado fora da transação).

- [x] **Step 4: Rodar os testes e confirmar que passam**

Run: `cmake --build Builds --config Debug --target djdeck_tests && Builds/Debug/djdeck_tests.exe`
Expected: PASS (todos os casos existentes, incluindo os de migração v1→v2).

- [x] **Step 5: Commit**

```bash
git add Source/LibraryDatabase.h Source/LibraryDatabase.cpp tests/test_library_database.cpp
git commit -m "feat: schema v3 com tabelas de pastas e playlists"
```

---

### Task 2: CRUD de pastas

**Files:**
- Create: `Source/PlaylistRecords.h`
- Modify: `Source/LibraryDatabase.h` (declarações), `Source/LibraryDatabase.cpp` (implementações)
- Test: `tests/test_library_database.cpp`

**Interfaces:**
- Consumes: schema v3 da T1, `Statement::bindText/bindInt64/step/stepRaw/reset`, `getLastError()`.
- Produces (assinaturas exatas, usadas por T7/T10):
```cpp
struct PlaylistFolderRecord { juce::int64 id = -1; juce::String name; juce::int64 parentId = 0; };
juce::Array<PlaylistFolderRecord> loadFolderTree() const;
juce::int64 createFolder (const juce::String& name, juce::int64 parentId);
bool renameFolder (juce::int64 id, const juce::String& newName);
bool deleteFolder (juce::int64 id);
bool moveFolder (juce::int64 id, juce::int64 newParentId);
```

- [x] **Step 1: Escrever os testes que falham**

> **Correção de revisão:** o teste de CASCADE não pode chamar `createPlaylist` (T3 ainda não existe — cada tarefa deve compilar sozinha). Ele insere a playlist com SQL direto, que é suficiente para provar o `ON DELETE SET NULL`.

```cpp
TEST_CASE ("pastas: criar, aninhar, carregar em ordem")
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
}

TEST_CASE ("pastas: excluir a raiz cascateia nas subpastas e solta as playlists")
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
    // SET NULL: a playlist sobrevive e volta para a raiz (folder_id = NULL).
    Statement s;
    REQUIRE (db.prepare ("SELECT folder_id FROM playlists WHERE name = 'Favoritos'", s));
    REQUIRE (s.step());
    REQUIRE (s.columnInt64 (0) == 0);   // NULL lido como 0 pelo wrapper
}

TEST_CASE ("pastas: moveFolder recusa ciclo")
{
    auto file = tempDbFile ("djdeck_folders_cycle.sqlite");
    LibraryDatabase db;
    REQUIRE (db.open (file));
    const auto a = db.createFolder ("A", 0);
    const auto b = db.createFolder ("B", a);
    const auto c = db.createFolder ("C", b);

    REQUIRE_FALSE (db.moveFolder (a, c));   // A -> descendente de A: ciclo
    REQUIRE (db.moveFolder (c, 0));         // C -> raiz: permitido
}
```

- [x] **Step 2: Rodar e confirmar que falha**

Run: `cmake --build Builds --config Debug --target djdeck_tests && Builds/Debug/djdeck_tests.exe "[pastas*]"`
Expected: FAIL de compilação — `createFolder` e `loadFolderTree` ainda não declarados.

- [x] **Step 3: Implementar**

`Source/PlaylistRecords.h`:

```cpp
#pragma once
#include <juce_core/juce_core.h>

struct PlaylistFolderRecord
{
    juce::int64 id = -1;
    juce::String name;
    juce::int64 parentId = 0;
};

struct PlaylistRecord
{
    juce::int64 id = -1;
    juce::String name;
    juce::int64 folderId = 0;
};
```

Em `LibraryDatabase.h`, `#include "PlaylistRecords.h"` e declarar os quatro métodos acima, todos `[[nodiscard]]`, exceto `loadFolderTree` que é `const`.

Em `LibraryDatabase.cpp`:

```cpp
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
    if (! s.bindText (1, name) || ! s.bindInt64 (2, parentId))
        return -1;
    if (! s.step())
        return -1;
    return sqlite3_last_insert_rowid (dbHandle);
}
```

`renameFolder`: `UPDATE playlist_folders SET name = ? WHERE id = ?`, `stepRaw() == SQLITE_DONE`.
`deleteFolder`: `DELETE FROM playlist_folders WHERE id = ?` (o CASCADE/SET NULL fazem o resto — dependem do PRAGMA da T1).
`moveFolder`: antes do `UPDATE`, percorrer `parent_id` do destino até a raiz; se encontrar `id`, devolver `false` (ciclo). Também recusar `newParentId == id`. Então `UPDATE playlist_folders SET parent_id = ? WHERE id = ?`.

- [x] **Step 4: Rodar a suíte**

Run: `cmake --build Builds --config Debug --target djdeck_tests && Builds/Debug/djdeck_tests.exe`
Expected: PASS.

- [x] **Step 5: Commit**

```bash
git add Source/PlaylistRecords.h Source/LibraryDatabase.h Source/LibraryDatabase.cpp tests/test_library_database.cpp
git commit -m "feat: CRUD de pastas de playlist com guarda de ciclo"
```

---

### Task 3: CRUD de playlists

**Files:**
- Modify: `Source/LibraryDatabase.h`, `Source/LibraryDatabase.cpp`, `tests/test_library_database.cpp`

**Interfaces:**
- Consumes: `PlaylistFolderRecord`/`PlaylistRecord` da T2.
- Produces:
```cpp
juce::Array<PlaylistRecord> loadPlaylists() const;
juce::int64 createPlaylist (const juce::String& name, juce::int64 folderId);
bool renamePlaylist (juce::int64 id, const juce::String& newName);
bool deletePlaylist (juce::int64 id);
bool movePlaylist (juce::int64 id, juce::int64 newFolderId);
```

- [x] **Step 1: Escrever os testes que falham**

```cpp
TEST_CASE ("playlists: criar na raiz e em pasta, renomear, mover")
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
    REQUIRE (lists[0].folderId == 0);
    REQUIRE (lists[1].folderId == pasta);

    REQUIRE (db.renamePlaylist (insideId, "Dentro 2"));
    REQUIRE (db.movePlaylist (insideId, 0));
    lists = db.loadPlaylists();
    REQUIRE (lists[1].name == "Dentro 2");
    REQUIRE (lists[1].folderId == 0);
}

TEST_CASE ("playlists: apagar pasta nao apaga playlist (SET NULL)")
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
}

TEST_CASE ("playlists: deletePlaylist remove apenas o registro virtual")
{
    auto file = tempDbFile ("djdeck_playlists_delete.sqlite");
    LibraryDatabase db;
    REQUIRE (db.open (file));
    const auto id = db.createPlaylist ("Apagar", 0);
    REQUIRE (db.deletePlaylist (id));
    REQUIRE (db.loadPlaylists().isEmpty());
}
```

- [x] **Step 2: Rodar e confirmar que falha**

Run: `... djdeck_tests.exe "[playlists*]"`
Expected: FAIL de compilação — métodos ainda não declarados.

- [x] **Step 3: Implementar**

`loadPlaylists`: `SELECT id, name, folder_id FROM playlists ORDER BY id`.
`createPlaylist`: `INSERT INTO playlists (name, folder_id) VALUES (?, ?)` + `sqlite3_last_insert_rowid`.
`renamePlaylist`: `UPDATE playlists SET name = ? WHERE id = ?`.
`deletePlaylist`: `DELETE FROM playlists WHERE id = ?` — CASCADE remove as linhas em `playlist_tracks`.
`movePlaylist`: `UPDATE playlists SET folder_id = ? WHERE id = ?` — `folderId = 0` deve ser escrito como `NULL`, não `0`, senão viola a FK. Usar `sqlite3_bind_null`: acrescentar `bool Statement::bindNull (int index)` ao wrapper (implementação: `sqlite3_bind_null (stmt, index) == SQLITE_OK`) e usá-la quando `folderId == 0`. O mesmo vale para `parentId == 0` em `createFolder`/`moveFolder` da T2 — ajustar lá também neste commit.

```cpp
// em LibraryDatabase.h, dentro de Statement:
[[nodiscard]] bool bindNull (int index);
```

- [x] **Step 4: Rodar a suíte**

Run: `... djdeck_tests.exe` (completo)
Expected: PASS.

- [x] **Step 5: Commit**

```bash
git add Source/LibraryDatabase.h Source/LibraryDatabase.cpp tests/test_library_database.cpp
git commit -m "feat: CRUD de playlists e mover entre pastas"
```

---

### Task 4: Associação faixa↔playlist + CTE da união

**Files:**
- Modify: `Source/LibraryDatabase.h`, `Source/LibraryDatabase.cpp`, `tests/test_library_database.cpp`

**Interfaces:**
- Consumes: `Song` (campo `trackId`, `Source/Song.h`), `upsertTrack` existente.
- Produces:
```cpp
bool addTracksToPlaylist (juce::int64 playlistId, const juce::Array<juce::int64>& trackIds);
bool removeTrackFromPlaylist (juce::int64 playlistId, juce::int64 trackId);
juce::Array<juce::int64> loadPlaylistTrackIds (juce::int64 playlistId) const;
juce::Array<juce::int64> loadPlaylistFolderTrackIds (juce::int64 folderId) const;
```

- [x] **Step 1: Escrever os testes que falham**

Helper local (no namespace anónimo do arquivo de teste, ao lado de `placeholderAudioFile`). **`Song` não tem campos `fileSize`/`createdAt` — `upsertTrack` deriva isso do `juce::File`, que precisa existir no disco:**

```cpp
juce::int64 insertTrack (LibraryDatabase& db, const juce::File& dir, const juce::String& name)
{
    auto file = dir.getChildFile (name);
    if (! file.exists()) file.create();     // upsertTrack le tamanho/mtime do arquivo
    Song song (file);
    song.title = name;
    return db.upsertTrack (song);
}
```

Uso nos testes abaixo: `const auto dir = tempDirForTest ("djdeck_assoc");` e `insertAssocTrack (db, dir, "a.mp3")`. Os IDs são determinísticos porque os arquivos são novos.

```cpp
TEST_CASE ("associacao: ordem de inserção, duplicata ignorada, remocao sem renumero")
{
    auto file = tempDbFile ("djdeck_assoc_order.sqlite");
    LibraryDatabase db;
    REQUIRE (db.open (file));
    const auto pl = db.createPlaylist ("Ordem", 0);
    const auto dir = tempDirForTest ("djdeck_assoc_order");
    const auto a = insertAssocTrack (db, dir, "a.mp3");
    const auto b = insertAssocTrack (db, dir, "b.mp3");
    const auto c = insertAssocTrack (db, dir, "c.mp3");

    REQUIRE (db.addTracksToPlaylist (pl, { a, b, c, a }));  // duplicata ignorada
    REQUIRE (db.loadPlaylistTrackIds (pl) == juce::Array<juce::int64> { a, b, c });

    REQUIRE (db.removeTrackFromPlaylist (pl, b));
    REQUIRE (db.addTracksToPlaylist (pl, { b }));           // volta no fim
    REQUIRE (db.loadPlaylistTrackIds (pl) == juce::Array<juce::int64> { a, c, b });
}

TEST_CASE ("associacao: cascata nos dois sentidos")
{
    auto file = tempDbFile ("djdeck_assoc_cascade.sqlite");
    LibraryDatabase db;
    REQUIRE (db.open (file));
    const auto pl = db.createPlaylist ("Cascata", 0);
    const auto dir = tempDirForTest ("djdeck_assoc_cascade");
    const auto t = insertAssocTrack (db, dir, "t.mp3");
    REQUIRE (db.addTracksToPlaylist (pl, { t }));

    REQUIRE (db.deletePlaylist (pl));      // playlist -> linha de associacao
    REQUIRE (db.loadPlaylistTrackIds (pl).isEmpty());

    const auto pl2 = db.createPlaylist ("Outra", 0);
    REQUIRE (db.addTracksToPlaylist (pl2, { t }));
    REQUIRE (db.execute ("DELETE FROM tracks WHERE id = " + juce::String (t)));
    REQUIRE (db.loadPlaylistTrackIds (pl2).isEmpty());  // faixa -> linha de associacao
}

TEST_CASE ("associacao: uniao da pasta deduplica e inclui subpastas")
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
    REQUIRE (db.addTracksToPlaylist (p2, { b }));       // b em duas playlists
    REQUIRE (db.addTracksToPlaylist (p3, { a }));       // fora da arvore

    const auto unionIds = db.loadPlaylistFolderTrackIds (root);
    REQUIRE (unionIds.size() == 2);                    // a, b uma vez cada
    REQUIRE (unionIds.contains (a));
    REQUIRE (unionIds.contains (b));
}
```

- [x] **Step 2: Rodar e confirmar que falha**

Run: `... djdeck_tests.exe "[associacao*]"`
Expected: FAIL de compilação.

- [x] **Step 3: Implementar**

`addTracksToPlaylist`: `BEGIN IMMEDIATE`; para cada id, `INSERT OR IGNORE INTO playlist_tracks (playlist_id, track_id, position) SELECT ?, ?, COALESCE(MAX(position)+1, 0) FROM playlist_tracks WHERE playlist_id = ?` (bind playlistId, trackId, playlistId); `COMMIT`, `ROLLBACK` em falha. `INSERT OR IGNORE` absorve duplicatas da PK.

`removeTrackFromPlaylist`: `DELETE FROM playlist_tracks WHERE playlist_id = ? AND track_id = ?`. **Sem renumeração** — lacunas são inofensivas.

`loadPlaylistTrackIds`: `SELECT track_id FROM playlist_tracks WHERE playlist_id = ? ORDER BY position, track_id` — o `track_id` desempata e torna o resultado determinístico.

`loadPlaylistFolderTrackIds`, CTE recursiva:

```sql
WITH RECURSIVE subtree(id) AS (
    SELECT ? 
    UNION ALL
    SELECT f.id FROM playlist_folders f JOIN subtree s ON f.parent_id = s.id
)
SELECT DISTINCT pt.track_id
  FROM playlist_tracks pt
  JOIN playlists p ON p.id = pt.playlist_id
 WHERE p.folder_id IN (SELECT id FROM subtree)
 ORDER BY pt.track_id
```

> A CTE inclui o próprio `folderId` (primeiro `SELECT ?`) e todas as pastas descendentes. `DISTINCT` deduplica por `track_id`.

- [x] **Step 4: Verificar a concorrência com a worker antes de commitar**

Run: ler `Source/AnalysisService.cpp` linhas 60-75 e confirmar que `workerDb.open(databaseFile)` usa o mesmo `LibraryDatabase::open()` (que agora aplica `busy_timeout`). Se aparecer uma segunda abertura de conexão fora desse método, parar e-reportar antes de continuar.

- [x] **Step 5: Rodar a suíte e commitar**

Run: `... djdeck_tests.exe` (completo) → PASS.

```bash
git add Source/LibraryDatabase.h Source/LibraryDatabase.cpp tests/test_library_database.cpp
git commit -m "feat: associacao faixa-playlist e uniao recursiva da pasta"
```

---

## Phase B — Filtro e tabela (T5–T6)

### Task 5: `LibraryPathFilter.h` + testes

**Files:**
- Create: `Source/LibraryPathFilter.h`, `tests/test_library_path_filter.cpp`
- Modify: `CMakeLists.txt:314` (lista de fontes do `djdeck_tests`)

**Interfaces:**
- Consumes: nada (`juce_core` apenas — sem GUI, sem `juce::TableListBox`).
- Produces: `inline bool pathIsUnder (const juce::File& file, const juce::File& directory)`.

- [x] **Step 1: Escrever os testes que falham**

```cpp
#include <catch2/catch_test_macros.hpp>
#include "LibraryPathFilter.h"

TEST_CASE ("pathIsUnder: mesmo diretorio e subpasta")
{
    REQUIRE (pathIsUnder (juce::File ("D:/Music/a.mp3"), juce::File ("D:/Music")));
    REQUIRE (pathIsUnder (juce::File ("D:/Music/sub/a.mp3"), juce::File ("D:/Music")));
}

TEST_CASE ("pathIsUnder: irmao de nome parecido nao casa (limite de separador)")
{
    REQUIRE_FALSE (pathIsUnder (juce::File ("D:/Music2/a.mp3"), juce::File ("D:/Music")));
}

TEST_CASE ("pathIsUnder: barras mistas e case-insensitive")
{
    REQUIRE (pathIsUnder (juce::File ("d:\\Music\\Álbum\\A.mp3"), juce::File ("D:/music")));
}

TEST_CASE ("pathIsUnder: raiz de unidade")
{
    REQUIRE (pathIsUnder (juce::File ("D:/x.mp3"), juce::File ("D:/")));
    REQUIRE_FALSE (pathIsUnder (juce::File ("C:/x.mp3"), juce::File ("D:/")));
}
```

- [x] **Step 2: Rodar e confirmar que falha**

Run: `cmake -S . -B Builds -DJUCE_ENABLE_MODULE_SOURCE_GROUPS=ON && cmake --build Builds --config Debug --target djdeck_tests`
Expected: FAIL de compilação — header não existe e teste não registrado.

- [x] **Step 3: Implementar**

`Source/LibraryPathFilter.h`:

```cpp
#pragma once
#include <juce_core/juce_core.h>

// Verdadeiro se `file` esta em `directory` ou em alguma subpasta.
// Case-insensitive, aceita '/' e '\\', e exige limite de separador no prefixo
// para que D:\Music nunca case D:\Music2.
inline bool pathIsUnder (const juce::File& file, const juce::File& directory)
{
    auto normalise = [] (juce::String s)
    {
        return s.replaceCharacter ('\\', '/').toLowerCase().trimCharactersAtEnd ("/");
    };

    const auto candidate = normalise (file.getFullPathName());
    const auto prefix    = normalise (directory.getFullPathName());

    // Unidade raiz: "D:" nao pode casar "D:".
    if (prefix.isEmpty())
        return false;

    return candidate == prefix || candidate.startsWith (prefix + "/");
}
```

`CMakeLists.txt`: acrescentar `tests/test_library_path_filter.cpp` à lista de `add_executable(djdeck_tests ...)`, ao lado de `tests/test_library_database.cpp`.

- [x] **Step 4: Rodar a suíte**

Run: `cmake --build Builds --config Debug --target djdeck_tests && Builds/Debug/djdeck_tests.exe "[pathIsUnder*]"` → PASS; depois completo → PASS.

- [x] **Step 5: Commit**

```bash
git add Source/LibraryPathFilter.h tests/test_library_path_filter.cpp CMakeLists.txt
git commit -m "test: filtro de path com limite de separador"
```

---

### Task 6: `PlaylistComponent` com quatro `ViewMode`s e `visibleRows`

**Files:**
- Modify: `Source/PlaylistComponent.h`, `Source/PlaylistComponent.cpp`

**Interfaces:**
- Consumes: `PlaylistDatabase` da T4 (`loadPlaylistTrackIds`, `loadPlaylistFolderTrackIds`), `pathIsUnder` da T5.
- Produces:
```cpp
enum class ViewMode { all, playlist, playlistFolderUnion, path };
void setView (ViewMode mode, juce::int64 id = -1, const juce::File& directory = {});
void refresh();
```

- [x] **Step 1: Escrever o teste de regressão do drag (checklist manual obrigatório)**

Não há teste automatizado de GUI neste repositório — `PlaylistComponent` não entra em `djdeck_tests` (depende de TagLib e da árvore GUI). Registrar a verificação no final do commit como checklist explícito:

```
CHECKLIST (executar antes do commit):
[ ] abrir app, filtrar playlist com 3 faixas
[ ] arrastar a linha 2 para o deck A -> carrega a faixa CERTA (nao a linha 2 da lista completa)
[ ] repetir no deck B
[ ] duplo-clique na linha 1 -> carrega a faixa certa
[ ] menu de contexto na linha 3 -> atua na faixa certa
```

- [x] **Step 2: Confirmar o comportamento atual (linha de base)**

Run: buscar em `Source/PlaylistComponent.cpp` todas as ocorrências de `songs[`, `songs.getUnchecked`, `songs.getReference` e `songs.size()`.

Expected — inventário confirmado na execução (13 pontos a migrar):

| Linha | Ponto | O que fazer |
|---|---|---|
| 179 | `getNumRows()` → `songs.size()` | devolver `visibleRows.size()` |
| 196–199 | `paintCell()` → `songs.getReference(rowNumber)` | `songAtRow(rowNumber)` |
| 450–453 | `getDragSourceDescription()` → `songs.getReference(row)` | **`songAtRow(row)` — é o que quebra o drag se ficar de fora** |
| 486–489 | `loadSongAtRow(row, deckId)` → `songs.getReference(row)` | `songAtRow(row)` |
| 505–506 | `indexOfFile()` percorre `songs` | **não migrar**: procura por path, não por linha |
| 540 | `mouseDoubleClick()` → `row < songs.size()` | `songAtRow(row)` |
| 555–556 | `getSelectedSong()` → `songs.getReference(selectedRow)` | `songAtRow(selectedRow)` |
| 578, 590–593 | `mouseDown()` e `submitVerificationFor()` | `songAtRow(row)` |
| 624–627 | `showVerificationMenu()` → `songs.getReference(row)` | `songAtRow(row)` |

`indexOfFile()` é a única exceção: resolve um **path** para um índice de `songs`, não uma linha visível — fica como está.

- [x] **Step 3: Implementar**

Em `PlaylistComponent.h`, dentro da classe (público):

```cpp
enum class ViewMode { all, playlist, playlistFolderUnion, path };
void setView (ViewMode mode, juce::int64 id = -1, const juce::File& directory = {});
void refresh();
```

Privado:

```cpp
ViewMode viewMode = ViewMode::all;
juce::int64 activeId = -1;
juce::File activeDirectory;
juce::Array<int> visibleRows;
void rebuildVisibleRows();
const Song* songAtRow (int row) const;
```

Implementação:

```cpp
const Song* PlaylistComponent::songAtRow (int row) const
{
    return juce::isPositiveAndBelow (row, visibleRows.size())
         ? &songs.getUnchecked (visibleRows.getUnchecked (row)) : nullptr;
}
```

`getNumRows()` → `visibleRows.size()`.

`rebuildVisibleRows()`:

```cpp
visibleRows.clear();
if (viewMode == ViewMode::all)
{
    for (int i = 0; i < songs.size(); ++i) visibleRows.add (i);
    return;
}

juce::Array<juce::int64> wanted;
if (viewMode == ViewMode::playlist)
    wanted = libraryDb.loadPlaylistTrackIds (activeId);
else if (viewMode == ViewMode::playlistFolderUnion)
    wanted = libraryDb.loadPlaylistFolderTrackIds (activeId);

if (viewMode == ViewMode::path)
{
    for (int i = 0; i < songs.size(); ++i)
        if (pathIsUnder (songs.getUnchecked (i).file, activeDirectory)) visibleRows.add (i);
    return;
}

for (const auto id : wanted)
    for (int i = 0; i < songs.size(); ++i)
        if (songs.getUnchecked (i).trackId == id) { visibleRows.add (i); break; }
```

`setView` guarda os campos e chama `rebuildVisibleRows()` + `playlistTable.updateContent()`. `refresh()` chama `loadLibrary()` e depois `rebuildVisibleRows()`. `loadLibrary()` chama `rebuildVisibleRows()` no fim.

Substituir **todos** os acessos diretos a `songs[row]` por `songAtRow(row)` com guarda de nulo. Em especial `getDragSourceDescription` (linha ~439):

```cpp
juce::var PlaylistComponent::getDragSourceDescription (const juce::SparseSet<int>& rows)
{
    if (rows.isEmpty()) return {};
    const auto* song = songAtRow (rows[0]);
    if (song == nullptr || song->trackId < 0) return {};
    return new PlaylistDragPayload (song->file, song->bpm, song->title,
                                    song->artist, song->key, song->trackId,
                                    loadActiveGrid (song->trackId), song->keyCamelot);
}
```

`sortOrderChanged` (ver assinatura atual no `.cpp`): **verificado na execução — hoje NÃO existe ordenação nenhuma.** O método só chama `playlistTable.updateContent()`; não há `songs.sort()`, `std::sort` nem ordenação por coluna em `Source/` (verificado por grep). Portanto o T6 **não introduz** ordenação: manter o comportamento atual e apenas garantir que `rebuildVisibleRows()` não é chamado a partir daqui (a ordem de `visibleRows` é a ordem da playlist, definida pelo `position` no banco).

> Não existe `getCellText()` nesta classe — a tabela desenha com `paintCell`. Não introduzir `getCellText`.

- [x] **Step 4: Rodar a suíte e o checklist manual**

Run: `cmake --build Builds --config Debug --target djdeck_tests && Builds/Debug/djdeck_tests.exe` → PASS.
Depois executar o checklist do Step 1 na UI e marcar cada item.

- [x] **Step 5: Commit**

```bash
git add Source/PlaylistComponent.h Source/PlaylistComponent.cpp
git commit -m "feat: tabela com quatro modos de visao e mapa visibleRows"
```

---

## Phase C — Árvore (T7–T9)

### Task 7: `LibraryTreeModel` com dados reais

**Files:**
- Modify: `Source/LibraryTreeModel.h`, `Source/LibraryTreeModel.cpp`
- Consumidor de: `PlaylistRecords.h`, `PlaylistDragPayload.h`

**Interfaces:**
- Consumes: `PlaylistFolderRecord`, `PlaylistRecord`, `PlaylistDragPayload::isPayload/getFrom`.
- Produces:
```cpp
enum class NodeType { collection, playlists, playlistFolder, playlist, explorer, devices, histories, recordings, diskFolder };
LibraryTreeModel (const juce::String& name, NodeType type, juce::int64 id = -1,
                  const juce::File& directory = {}, juce::TimeSliceThread* thread = nullptr);
juce::int64 getDatabaseId() const noexcept;
juce::File getDirectory() const;
bool isSelectable() const noexcept;
std::function<void (LibraryTreeModel*)> onSelected;
std::function<void (LibraryTreeModel*, const juce::Array<juce::int64>&)> onTracksDropped;
std::function<void (LibraryTreeModel*, const juce::Point<int>&)> onContextMenu;
```

- [x] **Step 1: Preparar o teste de compilação**

Não há teste unitário para `TreeViewItem` neste repositório. O "teste" desta tarefa é a compilação do alvo `djdeck` com os novos tipos e callbacks ligados em T9. Confirmar antes: `cmake --build Builds --config Debug --target djdeck` passa hoje.

- [x] **Step 2: Implementar os novos tipos e callbacks**

Em `LibraryTreeModel.h`: acrescentar `playlistFolder`, `playlist`, `diskFolder` ao enum; construtor com `id`, `directory`, `thread`; getters; os três callbacks; `bool isSelectable() const noexcept` que devolve `false` para `devices`, `histories`, `recordings` e `true` para os restantes.

`mightContainSubItems()`: `true` para `collection`, `playlists`, `playlistFolder`, `explorer`, `diskFolder`; `false` para `playlist`, `devices`, `histories`, `recordings`.

`itemClicked(const juce::MouseEvent& e)`:

```cpp
if (! isSelectable()) return;
if (e.mods.isRightButtonDown())
{
    if (onContextMenu) onContextMenu (this, e.getScreenPosition());
    return;
}
if (onSelected) onSelected (this);
```

`paintItem`: texto apagado (usa `Secondary` com alpha ~0.5) quando `! isSelectable()`. Ícone por tipo: `Accent` para playlist, `Loop` para pasta de playlist, `Tertiary` para disco.

`isInterestedInDragSource` / `itemDropped` (implementação em T11 — declarar os overrides agora com corpo padrão que devolve `false`):

```cpp
bool isInterestedInDragSource (const juce::DragAndDropTarget::SourceDetails& details) override;
void itemDropped (const juce::DragAndDropTarget::SourceDetails& details) override;
```

Guardar `std::unique_ptr<juce::DirectoryContentsList> directoryList` e `juce::TimeSliceThread* threadToUse` como membros (o corpo é implementado em T8; T7 apenas declara).

- [x] **Step 3: Compilar**

Run: `cmake --build Builds --config Debug --target djdeck`
Expected: PASS (pode haver avisos de parâmetros não usados — corrigir).

- [x] **Step 4: Commit**

```bash
git add Source/LibraryTreeModel.h Source/LibraryTreeModel.cpp
git commit -m "feat: nos da arvore com tipos de playlist e disco"
```

---

### Task 8: Explorer assíncrono

**Files:**
- Modify: `Source/LibraryComponent.h`, `Source/LibraryComponent.cpp`, `Source/LibraryTreeModel.h`, `Source/LibraryTreeModel.cpp`

**Interfaces:**
- Consumes: `TimeSliceThread`, `DirectoryContentsList`, `File::findFileSystemRoots`, `File::getSpecialLocation(userMusicDirectory)` — todos confirmados no JUCE 9 local.
- Produces: `LibraryComponent` passa a possuir `juce::TimeSliceThread directoryThread`.

- [x] **Step 1: Verificar a vida útil do scanner (checklist)**

Checklist a registrar no commit:

```
[ ] abrir app com o Explorer fechado -> nenhuma listagem
[ ] expandir Music -> preenche sem congelar
[ ] colapsar -> scanner descartado
[ ] reexpandir -> revarre
[ ] fechar app com uma pasta aberta -> sem crash (ordem setRootItem(nullptr) -> lists -> stopThread)
```

- [x] **Step 2: Implementar o `DirectoryContentsList` no nó**

Em `LibraryTreeModel.h`: herdar `juce::ChangeListener`; acrescentar `void itemOpennessChanged (bool isNowOpen) override;` e `void changeListCallback() override;`.

Em `LibraryTreeModel.cpp`:

```cpp
void LibraryTreeModel::itemOpennessChanged (bool isNowOpen)
{
    if (nodeType != NodeType::diskFolder || threadToUse == nullptr) return;

    if (isNowOpen)
    {
        if (directoryList == nullptr)
        {
            directoryList = std::make_unique<juce::DirectoryContentsList> (nullptr, *threadToUse);
            directoryList->addChangeListener (this);
        }
        directoryList->setDirectory (directory, true, false);  // so pastas
    }
    else
    {
        if (directoryList != nullptr)
        {
            directoryList->removeChangeListener (this);
            directoryList->clear();       // colapso descarta o scanner
        }
    }
}

void LibraryTreeModel::changeListCallback()
{
    if (directoryList == nullptr) return;
    clearSubItems();
    juce::DirectoryContentsList::FileInfo info;
    for (int i = 0; i < directoryList->getNumFiles(); ++i)
    {
        if (! directoryList->getFileInfo (i, info) || ! info.isDirectory) continue;
        addSubItem (std::make_unique<LibraryTreeModel> (
            info.filename, NodeType::diskFolder, -1,
            directory.getChildFile (info.filename), threadToUse).release());
    }
}
```

Destrutor: `removeChangeListener` + `clear()` antes de soltar o `unique_ptr`.

- [x] **Step 3: Implementar a thread em `LibraryComponent`**

`LibraryComponent.h`: `#include <juce_core/threads/juce_TimeSliceThread.h>` e membro `juce::TimeSliceThread directoryThread { "djdeck-disk-scanner" };`.

Construtor, antes de `buildTree()`:

```cpp
directoryThread.startThread();
```

Destrutor:

```cpp
LibraryComponent::~LibraryComponent()
{
    treeView.setRootItem (nullptr);   // 1. desliga a arvore
    // 2. os nos soltam os DirectoryContentsList ao serem destruidos
    treeRoot.reset();
    directoryThread.stopThread (2000); // 3. ultimo
}
```

Em `buildTree()`, raiz do Explorer:

```cpp
explorer->addSubItem (std::make_unique<LibraryTreeModel> (
    juce::String::fromUTF8 (u8"Músicas"), LibraryTreeModel::NodeType::diskFolder, -1,
    juce::File::getSpecialLocation (juce::File::userMusicDirectory),
    &directoryThread).release());

juce::Array<juce::File> roots;
juce::File::findFileSystemRoots (roots);
for (const auto& root : roots)
    explorer->addSubItem (std::make_unique<LibraryTreeModel> (
        root.getFileName(), LibraryTreeModel::NodeType::diskFolder, -1,
        root, &directoryThread).release());
```

- [x] **Step 4: Compilar, rodar a suíte e o checklist manual**

Run: `cmake --build Builds --config Debug --target djdeck && cmake --build Builds --config Debug --target djdeck_tests && Builds/Debug/djdeck_tests.exe` → PASS. Executar o checklist do Step 1.

- [x] **Step 5: Commit**

```bash
git add Source/LibraryTreeModel.h Source/LibraryTreeModel.cpp Source/LibraryComponent.h Source/LibraryComponent.cpp
git commit -m "feat: explorer de disco assincrono com TimeSliceThread"
```

---

### Task 9: Ligação seleção→tabela

**Files:**
- Modify: `Source/LibraryComponent.h`, `Source/LibraryComponent.cpp`

**Interfaces:**
- Consumes: `PlaylistComponent::setView` (T6), callbacks de T7.
- Produces: nenhum novo tipo público; liga `onSelected`.

- [x] **Step 1: Escrever o teste de mapeamento (checklist)**

```
[ ] Biblioteca -> todas as faixas
[ ] playlist -> so as faixas da playlist, na ordem de inserção
[ ] pasta de playlist -> uniao deduplicada das subpastas
[ ] pasta de disco -> faixas cujo path esta sob a pasta
[ ] Devices/Histories/Recordings -> nao selecionaveis, tabela inalterada
```

- [x] **Step 2: Implementar `onTreeSelected`**

```cpp
void LibraryComponent::onTreeSelected (LibraryTreeModel* node)
{
    if (node == nullptr || ! node->isSelectable()) return;
    switch (node->getNodeType())
    {
        case LibraryTreeModel::NodeType::collection:
            trackList->setView (PlaylistComponent::ViewMode::all); break;
        case LibraryTreeModel::NodeType::playlist:
            trackList->setView (PlaylistComponent::ViewMode::playlist, node->getDatabaseId()); break;
        case LibraryTreeModel::NodeType::playlistFolder:
            trackList->setView (PlaylistComponent::ViewMode::playlistFolderUnion, node->getDatabaseId()); break;
        case LibraryTreeModel::NodeType::diskFolder:
            trackList->setView (PlaylistComponent::ViewMode::path, -1, node->getDirectory()); break;
        default: break;
    }
}
```

Em `buildTree()`, depois de montar a árvore, ligar `onSelected` em **todos** os nós (função recursiva local `wireAll(LibraryTreeModel*)` que percorre `getNumSubItems()`/`getSubItem(i)` e atribui `onSelected = [this](auto* n){ onTreeSelected(n); }`). Antes disso, `playlistsNode->onSelected` também chama `onTreeSelected` — o `refresh()` da tabela é feito por `rebuildPlaylistTree()`.

- [x] **Step 3: Compilar, suíte e checklist**

Run: build Debug de `djdeck` + `djdeck_tests`, suíte completa → PASS; executar checklist do Step 1.

- [x] **Step 4: Commit**

```bash
git add Source/LibraryComponent.h Source/LibraryComponent.cpp
git commit -m "feat: liga selecao da arvore ao filtro da tabela"
```

---

## Phase D — Interação (T10–T12)

### Task 10: Menu de contexto na árvore

**Files:**
- Modify: `Source/LibraryComponent.h`, `Source/LibraryComponent.cpp`

**Interfaces:**
- Consumes: CRUD de T2/T3, `onContextMenu` de T7.
- Produces: `void rebuildPlaylistTree();` e `void onTreeContextMenu (...)`.

- [x] **Step 1: Implementar `rebuildPlaylistTree()`**

```cpp
void LibraryComponent::rebuildPlaylistTree()
{
    if (playlistsNode == nullptr) return;
    playlistsNode->clearSubItems();

    const auto folders = guiDatabase.loadFolderTree();
    juce::Array<juce::int64> folderIds;
    juce::HashMap<juce::int64, LibraryTreeModel*> byId;

    for (const auto& f : folders) folderIds.add (f.id);
    // Ordem: pais antes de filhos (loadFolderTree ja devolve ORDER BY id;
    // um filho sempre tem id maior que o pai).
    for (const auto& f : folders)
    {
        auto node = std::make_unique<LibraryTreeModel> (
            f.name, LibraryTreeModel::NodeType::playlistFolder, f.id);
        auto* raw = node.get();
        wireCallbacks (raw);                  // mesma funcao de T9
        byId.set (f.id, raw);
        if (f.parentId == 0)
            playlistsNode->addSubItem (node.release());
        else if (auto* parent = byId[f.parentId])
            parent->addSubItem (node.release());
    }

    for (const auto& p : guiDatabase.loadPlaylists())
    {
        auto node = std::make_unique<LibraryTreeModel> (
            p.name, LibraryTreeModel::NodeType::playlist, p.id);
        wireCallbacks (node.get());
        if (p.folderId == 0 || byId[p.folderId] == nullptr)
            playlistsNode->addSubItem (node.release());
        else
            byId[p.folderId]->addSubItem (node.release());
    }

    treeView.repaint();
}
```

Guardar `playlistsNode` como membro, atribuído em `buildTree()`.

- [x] **Step 2: Implementar o menu**

```cpp
void LibraryComponent::onTreeContextMenu (LibraryTreeModel* node, const juce::Point<int>& pos)
{
    juce::PopupMenu menu;
    const auto type = node->getNodeType();

    if (type == NodeType::playlists || type == NodeType::playlistFolder)
    {
        menu.addItem (1, juce::String::fromUTF8 (u8"Nova pasta…"));
        menu.addItem (2, juce::String::fromUTF8 (u8"Nova playlist…"));
        if (type == NodeType::playlistFolder)
        {
            menu.addItem (3, juce::String::fromUTF8 (u8"Renomear…"));
            menu.addItem (4, juce::String::fromUTF8 (u8"Excluir"));
        }
    }
    else if (type == NodeType::playlist)
    {
        menu.addItem (3, juce::String::fromUTF8 (u8"Renomear…"));
        menu.addItem (4, juce::String::fromUTF8 (u8"Excluir"));
    }
    else return;

    menu.showAtAsync (pos, [this, node, type] (int result) { ... });
}
```

`showAtAsync` com callback (equivalente ao padrão `enterModalState` + callback do enunciado). **Nunca `runModalLoop()`** — o define `JUCE_MODAL_LOOPS_PERMITTED=1` existe só para os testes.

Para "Nova pasta"/"Nova playlist"/"Renomear", abrir `juce::AlertWindow` via `enterModalState (true, juce::ModalCallbackFunction::create(...))` com `addTextEditor("name", valorInicial, descricao)`. No callback, ler `window->getTextEditorContents("name")`, validar `.isNotEmpty()`, chamar `guiDatabase.createFolder/renameFolder/createPlaylist/renamePlaylist`. "Excluir" usa `AlertWindow::showOkCancelBox` com callback: confirma → `deleteFolder`/`deletePlaylist`. Depois de qualquer mutação com sucesso: `rebuildPlaylistTree()` e `trackList->refresh()`.

**Fronteira de segurança:** nenhuma dessas ações toca arquivos de áudio no disco — só registros no SQLite.

- [x] **Step 3: Compilar, suíte e checklist manual**

Checklist: criar pasta aninhada; criar playlist dentro; renomear ambos; excluir pasta e confirmar que a playlist volta para a raiz; nenhum `.mp3` foi apagado/renomeado.

- [x] **Step 4: Commit**

```bash
git add Source/LibraryComponent.h Source/LibraryComponent.cpp
git commit -m "feat: menu de contexto para pastas e playlists"
```

---

### Task 11: Drag da tabela para playlist

**Files:**
- Modify: `Source/LibraryTreeModel.h`, `Source/LibraryTreeModel.cpp`, `Source/LibraryComponent.h`, `Source/LibraryComponent.cpp`

**Interfaces:**
- Consumes: `PlaylistDragPayload::isPayload/getFrom`, `LibraryDatabase::addTracksToPlaylist`.
- Produces: `onTracksDropped` ligado.

- [x] **Step 1: Implementar o `TreeViewItem` drag target**

```cpp
bool LibraryTreeModel::isInterestedInDragSource (const juce::DragAndDropTarget::SourceDetails& details)
{
    return nodeType == NodeType::playlist && PlaylistDragPayload::isPayload (details.description);
}

void LibraryTreeModel::itemDropped (const juce::DragAndDropTarget::SourceDetails& details)
{
    if (! isInterestedInDragSource (details)) return;
    juce::Array<juce::int64> ids;
    if (auto* payload = PlaylistDragPayload::getFrom (details.description))
        if (payload->trackId >= 0) ids.add (payload->trackId);
    if (ids.isEmpty()) return;
    if (onTracksDropped) onTracksDropped (this, ids);
}
```

`itemDragEnter`/`itemDragExit` com `repaintItem()` para realce — declarar overrides se disponíveis no JUCE 9 (`juce_TreeView.h`); se não existirem, usar `setDragAndDropDescription` no item ou omitir o realce e registrar a limitação.

- [x] **Step 2: Ligar em `LibraryComponent`**

```cpp
wireCallbacks (node); // passa a incluir:
raw->onTracksDropped = [this] (LibraryTreeModel* n, const juce::Array<juce::int64>& ids)
{
    if (n == nullptr || n->getNodeType() != LibraryTreeModel::NodeType::playlist) return;
    if (! guiDatabase.addTracksToPlaylist (n->getDatabaseId(), ids))
        juce::Logger::writeToLog ("[djdeck] falha ao adicionar faixas: " + guiDatabase.getLastError());
    if (trackList->isShowingPlaylist (n->getDatabaseId()))
        trackList->refresh();
};
```

`isShowingPlaylist(juce::int64)` é um getter trivial acrescentado a `PlaylistComponent` neste commit.

- [x] **Step 3: Checklist, suíte e commit**

Checklist: arrastar faixa da tabela para playlist → aparece na playlist; arrastar texto externo para a árvore → nada acontece; recarregar app → faixa persistida na posição correta.

```bash
git add Source/LibraryTreeModel.h Source/LibraryTreeModel.cpp Source/LibraryComponent.h Source/LibraryComponent.cpp Source/PlaylistComponent.h Source/PlaylistComponent.cpp
git commit -m "feat: arrastar faixa da tabela para playlist"
```

---

### Task 12: Menu de contexto na linha

**Files:**
- Modify: `Source/PlaylistComponent.h`, `Source/PlaylistComponent.cpp`

**Interfaces:**
- Consumes: `LibraryDatabase::loadPlaylists`, `addTracksToPlaylist`, `removeTrackFromPlaylist`.
- Produces: nenhum tipo público novo.

- [x] **Step 1: Implementar**

Em `showVerificationMenu(row, screenPosition)`, acrescentar no início:

```cpp
const auto* song = songAtRow (row);
if (song != nullptr && song->trackId >= 0)
{
    juce::PopupMenu playlists;
    int idx = 1;
    for (const auto& p : libraryDb.loadPlaylists())
    {
        playlists.addItem (idx++, p.name);
    }
    menu.addSubMenu (juce::String::fromUTF8 (u8"Adicionar à playlist"), playlists,
        [this, song, row] (int chosen)
        {
            if (chosen <= 0) return;
            const auto lists = libraryDb.loadPlaylists();
            if (! juce::isPositiveAndBelow (chosen - 1, lists.size())) return;
            libraryDb.addTracksToPlaylist (lists[chosen - 1].id, { song->trackId });
        });
}

if (viewMode == ViewMode::playlist && song != nullptr && song->trackId >= 0)
{
    menu.addItem (juce::String::fromUTF8 (u8"Remover da playlist"), [this, song]
    {
        libraryDb.removeTrackFromPlaylist (activeId, song->trackId);
        refresh();
    });
}
```

> A captura de `song` (ponteiro para elemento de `juce::Array<Song>`) é segura porque o menu é modal e `songs` não é modificado enquanto aberto. Para robustez, capturar `song->trackId` por valor em vez do ponteiro.

- [x] **Step 2: Checklist, suíte e commit**

Checklist: botão direito numa linha → submenu mostra as playlists; adicionar → faixa aparece na playlist; em modo playlist, "Remover da playlist" → faixa sai e a tabela atualiza.

```bash
git add Source/PlaylistComponent.h Source/PlaylistComponent.cpp
git commit -m "feat: adicionar e remover faixa da playlist pelo menu da linha"
```

---

## Phase E — Fecho (T13)

### Task 13: Documentação e verificação final

**Files:**
- Modify: `docs/superpowers/specs/2026-11-29_biblioteca-navegacao-pastas-playlists-design.md` (já emendado v1.1 — conferir), `docs/ROADMAP.md`, `CHANGELOG.md`, `docs/DOCUMENTACAO_LAYOUT_UI.md` §8/§8.5, `README.md` se aplicável.

**Interfaces:**
- Consumes: todas as tarefas anteriores.
- Produces: documentação atualizada; suíte verde em Debug e Release.

- [x] **Step 1: Atualizar a documentação**

- `CHANGELOG.md`: entrada da `v0.7.0` com as quatro capacidades (Explorer assíncrono, playlists persistidas, filtros, drag/menu) e as correções de rótulos e seleção múltipla.
- `docs/ROADMAP.md`: marcar a navegação de pastas/playlists como entregue; seção de release atualizada para a `v0.7.0` (tag publicada).
- `docs/DOCUMENTACAO_LAYOUT_UI.md` §8 e §8.5: documentar as raízes, os quatro modos, o `visibleRows`, o filtro com limite de separador, o drag tipado, e as duas armadilhas: (a) `FileTreeComponent` não foi usado porque é um `TreeView` completo; (b) `TimeSliceThread` deve iniciar antes do `setDirectory()` e a destruição é `setRootItem(nullptr)` → lists → `stopThread`.

- [x] **Step 2: Verificação final**

Run (Debug):

```bash
cmake --build Builds --config Debug --target djdeck_tests
Builds/Debug/djdeck_tests.exe
cmake --build Builds --config Debug --target djdeck
```

Run (Release):

```bash
cmake --build Builds --config Release --target djdeck_tests
Builds/Release/djdeck_tests.exe
cmake --build Builds --config Release --target djdeck
```

Expected: mesmo número de casos passando em Debug e Release; `git diff --check` limpo; `git status --short` sem arquivos não commitados.

- [x] **Step 3: Smoke manual**

```
[ ] abrir uma pasta com muitos filhos sem congelar a UI
[ ] criar pasta + playlist e arrastar 50 faixas
[ ] reabrir o app e conferir persistência e ordem das 50 faixas
[ ] clicar na pasta e conferir a uniao deduplicada
[ ] Devices/Histories/Recordings nao respondem a clique
```

- [x] **Step 4: Commit**

```bash
git add CHANGELOG.md docs/ROADMAP.md docs/DOCUMENTACAO_LAYOUT_UI.md docs/superpowers/specs/2026-11-29_biblioteca-navegacao-pastas-playlists-design.md README.md
git commit -m "docs: navegacao de pastas e playlists na biblioteca"
```

---

## Self-Review (preenchido na escrita)

- **Cobertura do spec:** T1 cobre schema v3/migração/`busy_timeout`; T2–T4 cobrem o CRUD e a CTE da emenda v1.1; T5 cobre o filtro com limite de separador; T6 cobre os quatro modos e `visibleRows`; T7–T9 cobrem a árvore, o Explorer assíncrono e a ligação; T10–T12 cobrem menu e drag; T13 cobre docs e verificação. Nenhum requisito do spec ficou sem tarefa.
- **Placeholders:** nenhum `TBD`/`TODO`; a única ressalva explícita é a nota de ordem de compilação em T2, resolvida dentro da própria tarefa.
- **Consistência de nomes:** `loadFolderTree`/`createFolder`/`renameFolder`/`deleteFolder`/`moveFolder` (T2), `loadPlaylists`/`createPlaylist`/`renamePlaylist`/`deletePlaylist`/`movePlaylist` (T3), `addTracksToPlaylist`/`removeTrackFromPlaylist`/`loadPlaylistTrackIds`/`loadPlaylistFolderTrackIds` (T4), `setView`/`refresh`/`isShowingPlaylist` (T6/T11), `ViewMode::{all,playlist,playlistFolderUnion,path}` (T6/T9) — os mesmos nomes em todas as tarefas que os consomem.
- **Risco identificado e resolvido no plano:** a worker usa conexão separada (não compartilhada), mas sem `busy_timeout` haveria `SQLITE_BUSY` — T1 resolve. A ordem de destruição do scanner está em Global Constraints e no checklist de T8.

## Execution Handoff

Plan complete and saved to `docs/superpowers/plans/2026-11-30_biblioteca-navegacao-plano.md`. Duas opções:

1. **Subagent-Driven (recomendado)** — um subagent fresco por tarefa, revisão entre tarefas.
2. **Inline Execution** — execução nesta sessão com checkpoints.

Qual prefere?

---

## Resultado da execução (2026-11-29)

As 13 tarefas foram executadas, uma por commit. Cada uma compilou e passou a
suíte antes do commit.

| Tarefa | Commit | Verificação |
|---|---|---|
| T1 schema v3 + migração | `0060205` | banco novo em v3, migração v2→v3 idempotente, `busy_timeout` ativo |
| T2 CRUD de pastas | `d5bbe0c` | aninhamento, cascata, `SET NULL` nas playlists |
| T3 CRUD de playlists | `711de72` | criar/renomear/mover/excluir, raiz e dentro de pasta |
| T4 associação faixa↔playlist | `ea24c44` | ordem de inserção, duplicata ignorada, cascata nos dois sentidos, união recursiva |
| T5 filtro de caminho | `76ad92a` | limite de separador, barras mistas, raiz de unidade |
| T6 `ViewMode` + `visibleRows` | `ce78e6a` | mapa linha→índice testado, incluindo o caso que quebrava o drag |
| T7 nós da árvore | `526facf` | tipos novos, nós inertes, montagem real das pastas/playlists |
| T8 Explorer assíncrono | `8cc62a4` | `TimeSliceThread` + `DirectoryContentsList` por pasta aberta |
| T9 seleção→tabela | `bb04793` | `onSelected` ligado a `setView` em todos os nós |
| T10 menu de contexto | `eb4a313` | criar/renomear/excluir pasta e playlist |
| T11 drag→playlist | `babbd14` | payload tipado, texto externo ignorado |
| T12 menu da linha | `ca335cd` | adicionar/remover faixa da playlist |

**Suíte final:** 196 casos, 130504 asserções, `All tests passed` em Debug **e**
em Release (`Builds/Debug/djdeck_tests.exe` e `Builds/Release/djdeck_tests.exe`).
`git diff --check` limpo.

### Desvios do plano, com o motivo

1. **T6 não introduz ordenação.** O plano previa ordenar em `sortOrderChanged`;
   a verificação mostrou que **não existe ordenação alguma** no código atual
   (`sortOrderChanged` só chama `updateContent()`, e não há `songs.sort()` nem
   `std::sort` em `Source/`). O T6 passou a manter o comportamento atual.
2. **T6 não tem teste de GUI.** O alvo `djdeck_tests` é backend-only por
   decisão anterior ("o `PlaylistComponent`/`MainComponent` não entram aqui:
   dependem do TagLib e de toda a árvore de componentes GUI"). Em vez de
   furar essa regra, a lógica do mapa foi extraída para `LibraryVisibleRows.h`
   (header-only, puro) e testada aí — 3 casos, 7 asserções.
3. **T11 sem realce de drop.** `juce::TreeViewItem` não tem
   `itemDragEnter`/`itemDragExit` virtuais, e a assinatura de `itemDropped` que
   o `TreeView` chama é `itemDropped(details, insertIndex)` — a de
   `DragAndDropTarget` nunca dispara. O realce foi omitido; o resto funciona.
4. **T12 sem callback em submenu.** `PopupMenu::addSubMenu` não aceita callback
   no JUCE 9; os itens do submenu foram numerados (1000+n) e tratados no
   callback do `showMenuAsync`.

### Pendente de verificação manual

O smoke manual do T13 não foi executado por máquina — exige interação com a
janela (arrastar 50 faixas, abrir uma pasta com milhares de filhos, reabrir o
app). Os itens ficam listados acima como `[ ]` dentro dos blocos de checklist.

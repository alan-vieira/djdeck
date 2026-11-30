# Especificação de Design — Navegação por Pastas e Playlists na Biblioteca

**Data:** 2026-11-29
**Classificação:** arquitetural (novo subsistema de persistência + reestruturação da árvore + filtro da tabela)
**Status:** aprovado em conversa; **implementado e publicado na v0.7.0** (2026-11-29)

## 1.1 Emenda de 2026-11-29 (decisões fechadas antes do plano)

Duas decisões que estavam em aberto no corpo deste documento foram resolvidas e **substituem** o que estava escrito:

1. **Clique em pasta de playlists**: não mostra mais a biblioteca inteira (enganoso: clicar em "Set de Sábado" e ver 4.000 faixas que não estão lá). Passa a mostrar a **união das faixas das playlists descendentes, deduplicada por `track_id`**. Custa um quarto modo de visão, `playlistFolderUnion(id)`, implementado com CTE recursiva no SQLite. A tabela `5.5` abaixo e a seção `5.6` devem ser lidas com esta substituição.
2. **`Devices`/`Histories`/`Recordings`**: deixam de ser "clicar e nada acontece" (parece bug). Passam a ser **nós não selecionáveis**, com estilo inerte (texto apagado). Critério uniforme: nó com conteúdo muda a tabela; nó sem implementação não recebe seleção.

Consequência adicional: a migração v2→v3 e a abertura de conexão continuam com `PRAGMA foreign_keys = ON` em **toda** abertura (é por conexão, não persiste no arquivo) e **fora** da transação (é no-op dentro dela). A worker do `AnalysisService` abre uma conexão **separada** para o mesmo arquivo (`AnalysisService.cpp:70`) — não há conexão compartilhada com a GUI, mas há contenção de arquivo: `PRAGMA busy_timeout` não está configurado em nenhum lugar do projeto, então um `BEGIN IMMEDIATE` da GUI pode falhar com `SQLITE_BUSY` enquanto a worker escreve. A T1 do plano acrescenta `PRAGMA busy_timeout = 5000` em `open()`; é uma correção de infraestrutura, não mudança de desenho.

## 1. Objetivo

Fazer da metade esquerda da biblioteca uma navegação real: `Biblioteca` (todas as faixas), `Playlists` (pastas e playlists persistidas) e `Explorer` (pastas do sistema operacional), com a tabela da direita mostrando as faixas do nó selecionado. Hoje a árvore é decorativa (`Collection › Playlists › Favorites/Imported`, `Explorer › Music`, `Devices`, `Histories`, `Recordings`), `LibraryTreeModel::onSelected` nunca é ligado e a tabela mostra sempre a biblioteca inteira.

## 2. Estado atual verificado

- `Source/LibraryComponent.h/.cpp`: `juce::TreeView treeView` à esquerda (largura exata do Figma, 249 px) e `PlaylistComponent trackList` à direita. `buildTree()` cria os nós estáticos e chama `treeView.setRootItem(root.get())`; o root é guardado em `treeRoot`.
- `Source/LibraryTreeModel.h/.cpp`: `TreeViewItem` com `paintItem`, `itemClicked`, `itemDoubleClicked`, `mightContainSubItems()` sempre `true`, `onSelected` nunca conectado. `NodeType` = `collection, playlists, explorer, devices, histories, recordings, folder`.
- `Source/LibraryDatabase.h/.cpp`: schema v2 (`tracks`, `analysis_results`, `beat_grids`, `waveform_levels`). `initSchema()` roda `schemaStatements[]` com `IF NOT EXISTS`, aplica a migração v1→v2 em `BEGIN IMMEDIATE`, e falha em segurança se `user_version > schemaVersion`. **Não existe tabela de pastas nem de playlists.**
- `Source/PlaylistComponent.h/.cpp`: `songs` é carregado inteiro do SQLite; `getNumRows()` devolve `songs.size()`; `getDragSourceDescription()` devolve um `juce::var` contendo `PlaylistDragPayload` (que já carrega `trackId`).
- `Source/PlaylistDragPayload.h`: `typeToken = "djdeck/playlistTrack"`, `isPayload(var)`, `getFrom(var)`, campo `trackId`.
- `Source/Song.h`: `trackId` (`-1` = não persistido) e `juce::File file` (path canônico em `file.getFullPathName()`).
- Testes: Catch2 v3, alvo `djdeck_tests`, casos em `tests/test_library_database.cpp`. Build: `cmake --build Builds --config Debug --target djdeck_tests`.

## 3. Decisões do usuário

1. Clicar numa pasta do Explorer → a tabela mostra as faixas da biblioteca cujo caminho está dentro dessa pasta, **incluindo subpastas** (não há second scan do disco: a biblioteca é a autoridade).
2. Entrada de faixas em playlist por **dois caminhos**: arrastar a linha da tabela até o nó da playlist, e menu de contexto na linha → "Adicionar à playlist".
3. Gestão: **criar/renomear/excluir pastas de playlist (aninhadas) e playlists**.
4. Árvore com **raízes separadas** — `Biblioteca`, `Playlists`, `Explorer` — mantendo `Devices`, `Histories`, `Recordings`; estilo Rekordbox.
5. Ordem das faixas dentro da playlist = **ordem de inserção** (primeiro adicionado primeiro), persistida em `playlist_tracks.position`.
6. Fora de escopo: reordenar faixas dentro da playlist por arrastar; `Devices`/`Histories`/`Recordings` funcionais.
7. Idioma da UI e da documentação: português.

## 4. Avaliação da sugestão do Google (anexo de 2026-11-29)

A sugestão propõe `FileTreeComponent` + `DirectoryContentsList` + `TimeSliceThread`. Após auditoria do JUCE 9 em `Builds/_deps/juce-src/modules`:

| Item | Decisão | Justificativa verificada no fonte |
|---|---|---|
| `TimeSliceThread` + `DirectoryContentsList` | **Aceito** | `useTimeSlice()` varre em fatias de ~150 ms; `getNumFiles()/getFileInfo()` usam `fileListLock`; `changed()` chama `sendChangeMessage()`, entregue na message thread (`ChangeBroadcaster.h:71-77`) — seguro para atualizar a `TreeView` |
| `FileTreeComponent` | **Rejeitado** | É ele próprio um `TreeView` com root, seleção e drag por `String` próprios. Não pode ser nó de outra árvore; daríamos duas árvores separadas e perderíamos o payload tipado `PlaylistDragPayload` |
| `WildcardFileFilter("*.mp3;...")` | **Rejeitado** | Queremos só pastas: `setDirectory(dir, true, false)` já faz isso (`includeDirectories=true, includeFiles=false`) |
| `setDragAndDropDescription("AudioFileDrag")` | **Rejeitado** | String não distingue o drag interno do drop de arquivos do SO; usamos o payload tipado existente |
| `AudioFormatReader::metadataValues` | **Rejeitado** | TagLib já faz a leitura de metadados |
| `getSpecialLocation(userMusicDirectory)`, `findFileSystemRoots()` | **Aceito** | Atalho "Músicas" e unidades `C:\`, `D:\` na raiz do Explorer |

Nota: o risco real da leitura síncrona não é travar a thread de áudio (ela é separada), é congelar a GUI ao expandir uma pasta com milhares de entradas.

## 5. Arquitetura

### 5.1 Schema v3

`schemaVersion` passa de `2` para `3`. Adicionar ao array `schemaStatements[]` (todas com `IF NOT EXISTS`, para que um banco novo já nasça completo):

```sql
CREATE TABLE IF NOT EXISTS playlist_folders (
  id         INTEGER PRIMARY KEY,
  name       TEXT NOT NULL,
  parent_id  INTEGER REFERENCES playlist_folders(id) ON DELETE CASCADE,
  created_at INTEGER NOT NULL
);
CREATE UNIQUE INDEX IF NOT EXISTS playlist_folders_unique_name
  ON playlist_folders(COALESCE(parent_id, 0), name);

CREATE TABLE IF NOT EXISTS playlists (
  id         INTEGER PRIMARY KEY,
  name       TEXT NOT NULL,
  folder_id  INTEGER REFERENCES playlist_folders(id) ON DELETE SET NULL,
  created_at INTEGER NOT NULL
);
CREATE UNIQUE INDEX IF NOT EXISTS playlists_unique_name
  ON playlists(COALESCE(folder_id, 0), name);

CREATE TABLE IF NOT EXISTS playlist_tracks (
  playlist_id INTEGER NOT NULL REFERENCES playlists(id) ON DELETE CASCADE,
  track_id    INTEGER NOT NULL REFERENCES tracks(id) ON DELETE CASCADE,
  position    INTEGER NOT NULL,
  PRIMARY KEY (playlist_id, track_id)
);
CREATE INDEX IF NOT EXISTS playlist_tracks_order_idx
  ON playlist_tracks(playlist_id, position);
```

`ON DELETE CASCADE` em `playlist_folders.parent_id` remove toda a subárvore de pastas; o `ON DELETE SET NULL` em `playlists.folder_id` faz as playlists sobreviverem como filhas diretas de `Playlists`. `ON DELETE CASCADE` em `playlist_tracks.track_id` evita órfãos quando uma faixa sai da biblioteca.

**Migração v2→v3:** dentro de `BEGIN IMMEDIATE`, executar `PRAGMA user_version = 3` e `COMMIT` (`ROLLBACK` em falha). Reestruturar o trecho final de `initSchema()` como duas etapas independentes e idempotentes: `if (currentVersion < 2) { ...v1→v2... }` e `if (currentVersion < 3) { ...v2→v3... }`, usando o `currentVersion` lido no início. Assim um banco v1 recebe as duas migrações na mesma abertura, um banco v2 só a segunda, e um banco v3 nenhuma. `currentVersion > schemaVersion` continua falhando antes de qualquer escrita.

### 5.2 API nova em `LibraryDatabase.h/.cpp`

Tipos de registro (novo cabeçalho `Source/PlaylistRecords.h`, mantendo `LibraryDatabase.h` enxuto):

```cpp
struct PlaylistFolderRecord
{
    juce::int64 id = -1;
    juce::String name;
    juce::int64 parentId = 0;   // 0 = raiz (filha direta de Playlists)
};

struct PlaylistRecord
{
    juce::int64 id = -1;
    juce::String name;
    juce::int64 folderId = 0;   // 0 = sem pasta
};
```

Métodos (todos com prepared statements parametrizados, sem concatenação de SQL com dados do usuário):

```cpp
juce::Array<PlaylistFolderRecord> loadPlaylistFolders() const;
juce::Array<PlaylistRecord>      loadPlaylists() const;

// -1 em falha (inclusive nome duplicado no mesmo pai)
juce::int64 createPlaylistFolder (const juce::String& name, juce::int64 parentId);
bool        renamePlaylistFolder (juce::int64 id, const juce::String& newName);
bool        deletePlaylistFolder (juce::int64 id);

juce::int64 createPlaylist (const juce::String& name, juce::int64 folderId);
bool        renamePlaylist (juce::int64 id, const juce::String& newName);
bool        deletePlaylist (juce::int64 id);

// Transacional; ignora ids já presentes (usa INSERT OR IGNORE + MAX(position)+1).
bool addTracksToPlaylist (juce::int64 playlistId, const juce::Array<juce::int64>& trackIds);
bool removeTrackFromPlaylist (juce::int64 playlistId, juce::int64 trackId);

// Ordem de inserção (ORDER BY position, track_id).
juce::Array<juce::int64> loadPlaylistTrackIds (juce::int64 playlistId) const;

// União deduplicada de todas as playlists descendentes da pasta (emenda v1.1),
// incluindo as filhas diretas; CTE recursiva sobre playlist_folders.parent_id.
juce::Array<juce::int64> loadPlaylistFolderTrackIds (juce::int64 folderId) const;
```

`created_at` usa `juce::Time::currentTimeMillis()`. Nomes são validados pelo chamador (não vazios), e a unicidade é garantida pelo índice do banco, não por checagem prévia.

### 5.3 Árvore — `LibraryTreeModel.h/.cpp`

Estender `NodeType` com `playlistFolder`, `playlist`, `diskFolder`. Assinatura do construtor:

```cpp
// `threadToUse` e obrigatorio (nao nulo) quando typeToUse == diskFolder.
LibraryTreeModel (const juce::String& nameToUse,
                  NodeType typeToUse,
                  juce::int64 idToUse = -1,
                  const juce::File& directoryToUse = {},
                  juce::TimeSliceThread* threadToUse = nullptr);
```

Novos getters: `getDatabaseId()`, `getDirectory()`. Novos callbacks públicos:

```cpp
std::function<void (LibraryTreeModel*)> onSelected;
std::function<void (LibraryTreeModel*, const juce::Array<juce::int64>&)> onTracksDropped;
std::function<void (LibraryTreeModel*, const juce::Point<int>&)> onContextMenu;
```

`mightContainSubItems()` deixa de ser sempre `true`: `true` para `collection`, `playlists`, `playlistFolder`, `explorer`, `diskFolder`; `false` para `playlist`, `devices`, `histories`, `recordings`.

`paintItem()` ganha ícones por `NodeType` (pastas em amarelo sinal, playlists em `Accent`, disco em `Tertiary`) mantendo o desenho atual de quadrado arredondado + texto, e usando `isSelected()` para a cor do texto. **Nenhum literal não-ASCII em `String(const char*)`: usar `juce::String::fromUTF8 (u8"...")`** (armadilha da v0.6.4).

`itemClicked()` continua disparando `onSelected`; passa a abrir o menu de contexto no botão direito (`event.mods.isRightButtonDown()`), delegando a `onContextMenu` (callback definido abaixo).

### 5.4 Explorer assíncrono

`LibraryComponent` possui:

```cpp
juce::TimeSliceThread directoryThread { "djdeck-disk-scanner" };
```

Iniciada no construtor (`directoryThread.startThread()`) e parada no destrutor (`stopThread (2000)`) — o `DirectoryContentsList` exige que a thread já esteja rodando, senão não entrega arquivos.

`LibraryTreeModel` passa a herdar também `juce::ChangeListener` e, quando `nodeType == diskFolder`, possui:

```cpp
std::unique_ptr<juce::DirectoryContentsList> directoryList;
```

O construtor recebe `juce::TimeSliceThread&` apenas para nós de disco, através do parâmetro `threadToUse`. Em `itemOpennessChanged (bool isNowOpen)`:

- `true` e `directoryList == nullptr`: criar `std::make_unique<juce::DirectoryContentsList>(nullptr, *threadToUse)`, registrar `addChangeListener(this)` e chamar `setDirectory(directory, true, false)`.
- `false`: `directoryList->clear()` e `removeChangeListener(this)` (mantém o objeto para reabrir sem realocar).

`changeListCallback()` (já na message thread) reconstrói os filhos: `clearSubItems()`, percorre `getNumFiles()` com `getFileInfo(i, info)`, cria um `LibraryTreeModel(info.filename, diskFolder, -1, directory.getChildFile(info.filename), threadToUse)` para cada diretório (repassando a thread, senão o filho nunca lista) e `addSubItem`. Enquanto `isStillLoading()`, o primeiro callback pode trazer lista parcial — isso é aceito, e novos callbacks completam a árvore. No destrutor do nó, `removeChangeListener` + `clear()` antes de soltar o `unique_ptr`.

Raiz do `Explorer`: um nó `LibraryTreeModel("Explorer", explorer)` com filhos:
- `LibraryTreeModel("Músicas", diskFolder, -1, File::getSpecialLocation(File::userMusicDirectory), &directoryThread)`, apenas se `isDirectory()`;
- uma entrada por `File::findFileSystemRoots()` (no Windows devolve `C:\`, `D:\`, ...), cada uma `LibraryTreeModel(root.getFileName(), diskFolder, -1, root, &directoryThread)`.

### 5.5 Árvore — `LibraryComponent.h/.cpp`

`buildTree()` passa a montar as três raízes **como filhos de um root invisível** ou como três roots reais — decidimos manter o root `Collection` atual como pai, substituindo os filhos estáticos:

```
Collection
├─ Biblioteca        (collection)
├─ Playlists         (playlists)  → pastas do banco → playlists do banco
├─ Explorer          (explorer)   → Músicas + unidades (preguiçoso)
├─ Devices
├─ Histories
└─ Recordings
```

Métodos privados novos:

```cpp
void rebuildPlaylistTree();
void onTreeSelected (LibraryTreeModel* node);
void onTracksDropped (LibraryTreeModel* node, const juce::Array<juce::int64>& ids);
void onTreeContextMenu (LibraryTreeModel* node, const juce::Point<int>& screenPos);
```

`rebuildPlaylistTree()` reconstrói **apenas** o subárvore `Playlists`: `clearSubItems()` no nó, monta um mapa `parentId → LibraryTreeModel*` a partir de `loadPlaylistFolders()` (criando primeiro as pastas de nível 0, depois as filhas em ordem de `id`), e adiciona as playlists de `loadPlaylists()` na pasta correspondente ou direto em `Playlists` quando `folderId == 0`. Guarda o ponteiro do nó `Playlists` como membro (`playlistsNode`) para não ter que procurá-lo.

`onTreeSelected` mapeia:

| `NodeType` | Ação na tabela |
|---|---|
| `collection` (Biblioteca) | `setView(ViewMode::all)` |
| `playlist` | `setView(ViewMode::playlist, id)` |
| `diskFolder` | `setView(ViewMode::path, -1, diretório)` |
| `playlistFolder` | `setView(ViewMode::playlistFolderUnion, id)` — união deduplicada das playlists descendentes (emenda v1.1) |
| `explorer`, `devices`, `histories`, `recordings` | não altera a tabela; `devices`/`histories`/`recordings` são nós inertes, não selecionáveis (emenda v1.1) |

`onTracksDropped`: se `node->getNodeType() == playlist`, chama `guiDb.addTracksToPlaylist(id, ids)`, emite `DBG` com o erro em falha, e recarrega a tabela se ela estiver no modo `playlist` do mesmo `id`.

`onTreeContextMenu`: `juce::PopupMenu` com as ações aplicáveis ao nó:

- `Playlists`: "Nova pasta…", "Nova playlist…"
- `playlistFolder`: "Nova pasta…", "Nova playlist…", "Renomear…", "Excluir"
- `playlist`: "Renomear…", "Excluir"

Renomear/criar usa `juce::AlertWindow::showAsync` com um `TextEditor` (configuração `AlertWindow::showOkCancelBox` com `TextEditor` adicionado via `addTextEditor`); excluir usa caixa de confirmação. Depois de qualquer mutação: `rebuildPlaylistTree()` e `trackList->refresh()`.

### 5.6 Tabela — `PlaylistComponent.h/.cpp`

Novo estado e API pública:

```cpp
enum class ViewMode { all, playlist, playlistFolderUnion, path };

void setView (ViewMode mode, juce::int64 playlistId = -1,
              const juce::File& directory = {});
void refresh();   // recarrega songs do banco e reaplica o filtro
```

Novos campos privados:

```cpp
ViewMode viewMode = ViewMode::all;
juce::int64 activePlaylistId = -1;
juce::String pathPrefix;                 // normalizado, com separador no fim
juce::Array<int> visibleRows;            // linha visível → índice em songs
```

`getNumRows()` passa a devolver `visibleRows.size()`. Todos os pontos que hoje indexam `songs` diretamente — `paintCell`, `paintRowBackground`, `refreshComponentForCell`, `selectedRowsChanged`, `getSelectedSong`, `loadSongAtRow`, `mouseDoubleClick`, `mouseDown`, `showVerificationMenu`, `submitVerificationFor` e `getDragSourceDescription` — passam a resolver `songs[visibleRows[row]]`, com guarda `isPositiveAndBelow(row, visibleRows.size())`.

`rebuildVisibleRows()` (privado):

- `all`: índices `0..songs.size()-1`.
- `playlist`: ids de `loadPlaylistTrackIds(activePlaylistId)`; para cada id, acha o índice correspondente em `songs` por `trackId` e acrescenta; ids sem faixa na biblioteca são ignorados.
- `playlistFolderUnion`: ids de `loadPlaylistFolderTrackIds(activeFolderId)` — CTE recursiva que desce `playlist_folders.parent_id`, junta as playlists de todos os níveis e devolve os `track_id` distintos em ordem determinística (`ORDER BY track_id`); o mapeamento para `songs` é o mesmo do modo `playlist`.
- `path`: normaliza `file.getFullPathName()` com `replaceCharacter('\\','/')` e `toLowerCase()`; inclui a faixa se o path normalizado começa com `pathPrefix` normalizado (que termina com `/`), **ou** se for exatamente o diretório sem a barra. Case-insensitive, cobre subpastas. O prefixo exige limite de separador: `D:\Music` não pode casar `D:\Music2`.

`sortOrderChanged()` continua ordenando `songs` em `all`/`path`; em `playlist` e `playlistFolderUnion` não ordena (a ordem de inserção é a da playlist).

O menu de contexto da linha ganha o submenu "Adicionar à playlist", preenchido com `libraryDb.loadPlaylists()`; a ação chama `libraryDb.addTracksToPlaylist(playlistId, { song.trackId })`. O menu antigo de verificação permanece.

Extração do filtro de path para `Source/LibraryPathFilter.h` (função `inline bool pathIsUnder (const juce::File& file, const juce::File& directory)`), para poder ser testada sem GUI.

### 5.7 Drag-and-drop

- `PlaylistComponent::getDragSourceDescription` continua devolvendo o `var` com `PlaylistDragPayload` (já traz `trackId`), mas usando `visibleRows` para resolver a linha.
- `LibraryTreeModel::isInterestedInDragSource(const juce::DragAndDropTarget::SourceDetails&)` devolve `true` somente se `PlaylistDragPayload::isPayload(details.description)` e o nó for `playlist`.
- `itemDropped()` extrai os `trackId` com `PlaylistDragPayload::getFrom` e dispara `onTracksDropped`.
- `itemDragEnter`/`itemDragExit`: destacar o nó (repintar com cor de destino) para feedback visual.
- Nenhum drag de pasta para decks; nenhuma reordenação de faixas dentro da playlist (fora de escopo).

## 6. Tratamento de erros

- Toda falha de SQLite é registrada em `getLastError()`; as funções `bool` devolvem `false` em vez de lançar.
- Mutação de banco em falha não altera a árvore: `rebuildPlaylistTree()` só é chamado no sucesso.
- `setDirectory` com diretório inexistente simplesmente não produz filhos; `isStillLoading()` volta a `false`.
- Nomes vazios são rejeitados no diálogo antes de chamar o banco.

## 7. Testes

Novos casos em `tests/test_library_database.cpp`:

1. Banco novo: `getUserVersion() == 3` e as três tabelas existem (`prepare("SELECT ...")`).
2. Migração v2→v3: criar banco v2 com uma faixa, abrir com o código novo, verificar `user_version == 3`, tabelas criadas e faixa preservada; reabrir e confirmar idempotência.
3. Pastas: criar raiz, criar filha, renomear, excluir raiz → filha removida (CASCADE).
4. Playlists: criar dentro de pasta, renomear, excluir pasta → playlist sobrevive com `folder_id = 0` (SET NULL).
5. Ordem: adicionar faixas `[a,b,c]`, `loadPlaylistTrackIds` devolve exatamente `[a,b,c]`; remover `b` e readicionar → `[a,c,b]`.
6. `addTracksToPlaylist` com duplicata não cria linha repetida.
7. Excluir faixa da biblioteca → linha correspondente em `playlist_tracks` removida (CASCADE).
8. Nome duplicado no mesmo pai falha; mesmo nome em pais diferentes funciona.

Novo arquivo `tests/test_library_path_filter.cpp` (registrado no `add_executable(djdeck_tests ...)` do `CMakeLists.txt`) com casos para `pathIsUnder`: mesmo diretório, subpasta, pasta irmã, case-insensitive, separadores `/` e `\`.

Verificação final: suíte completa `djdeck_tests` (Debug e Release), `git diff --check`, árvore limpa.

## 8. Documentação

- `CHANGELOG.md`: entrada da `v0.7.0` (concluída).
- `docs/ROADMAP.md`: marcar a navegação de pastas/playlists como entregue; atualizar a versão/release atual se aplicável.
- `docs/DOCUMENTACAO_LAYOUT_UI.md` §8 e §8.5: documentar as três raízes, o comportamento de seleção, o filtro de path, o drag para playlist e a armadilha do `FileTreeComponent` (por que não foi usado) e a do `TimeSliceThread` iniciado antes do `setDirectory`.
- `README.md`: se houver pendência relacionada à biblioteca, marcar como resolvida.

## 9. Restrições globais

- Não importar/migrar coleções de Rekordbox, Serato, Traktor ou Engine DJ. A única migração é `library.xml` legado → `library.sqlite` do próprio djdeck (memória canônica).
- Nenhum literal não-ASCII em `juce::String(const char*)`: usar `u8"..."` com `String::fromUTF8` ou `L"..."`.
- `juce::Component::toFront()` no JUCE 9 exige argumento `bool` — não usar sem argumento.
- `juce::SplitterComponent` não existe no JUCE 9; o divisor usa `StretchableLayoutManager` (já implementado).
- O `TreeView` não possui o root item; quem cria guarda em member.
- Nada de I/O de disco na message thread: `File::findFileSystemRoots()` é chamado uma vez na construção (lista curta); o conteúdo de cada pasta vem do `DirectoryContentsList`.
- Sem `WildcardFileFilter` no Explorer — `setDirectory(dir, true, false)`.

## 10. Fora de escopo

- Reordenar faixas dentro da playlist por arrastar.
- Tornar `Devices`/`Histories`/`Recordings` funcionais.
- Leitura de metadados via `AudioFormatReader` (TagLib já cobre).
- Usar `FileTreeComponent` como árvore visual.
- Arrastar pastas do Explorer para os decks.
- Migrar bibliotecas de outros softwares de DJ.

## 11. Riscos conhecidos

- `DirectoryContentsList` entrega `sendChangeMessage()` na message thread, então reconstruir os filhos no callback é seguro; o contrário (ler do disco no callback) não é.
- O callback pode chegar com lista parcial; reconciliar em callbacks subsequentes é obrigatório.
- Índices `UNIQUE` com `COALESCE(parent_id, 0)` dependem de expressões em índice, suportadas pelo SQLite 3.54.1 incluído no projeto.
- Mudar `mightContainSubItems()` de `true` constante pode esconder o botão de expandir da pasta `Explorer` se os filhos não forem criados antes do primeiro `repaint()`; criar as raízes do Explorer no `buildTree()` resolve.

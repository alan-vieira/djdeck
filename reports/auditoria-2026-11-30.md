# Auditoria completa — djdeck

**Data:** 2026-11-30 (Brasília) · **Revisão:** `main` @ `c038b55` · **Tag/release:** `v0.7.0`

> **Nota de estado:** este relatório é a fotografia de `c038b55` (`v0.7.0`); as
> contagens de testes citadas aqui valem para aquele commit. Os achados **A1, A2 e A6**
> foram corrigidos na `v0.7.1` (commit `dd96b1f`) — ver `CHANGELOG.md`.
>
> **Actualizado em 2026-12-03 (v0.7.8).** Todos os achados estão fechados desde a
> `v0.7.7`; a v0.7.8 entregou o Key Lock e o SYNC funcional. A **secção 7** foi
> revista (duas linhas estavam erradas, uma delas — as colunas BPM/Tom da playlist —
> já errada no snapshot) e a **secção 19** traz o estado actual. O documento vivo é
> o `docs/ROADMAP.md`; o que resta aberto são funcionalidades novas, não correcções.
>
> A `v0.7.1` também removeu a **higiene** apontada na seção 2 (os 26 `.log` da
> raiz), os **relatórios por tarefa** em `reports/` (com os achados ainda abertos
> preservados na seção 11) e as **tags de tarefa legadas** da suíte.
>
> A **seção 14** traz o estado de cada achado depois da v0.7.1, re-verificado
> contra o código atual (`69c9b7a`) em vez do snapshot `c038b55` auditado.
>
> A **seção 15** traz o estado depois da **v0.7.4**, que fechou **M4, M7, M9 e
> M10** — e corrigiu a descrição de M7: o achado não era "linha indecodificável
> persistida", era **análise inteira não persistida** (ver lá).
**Escopo:** estado real do código, gates de build/teste, planos, funcionalidades implantadas e ausentes, qualidade e riscos.

> Metodologia: o código-fonte e os testes executados valem mais que checklists de plano e
> texto de README. Todo item abaixo foi verificado contra o working tree; onde a
> documentação diverge do código, o código prevalece e a divergência é registrada.

---

## 1. Resumo executivo

O projeto está **funcionalmente estruturado e publicado**: `v0.7.0` com tag e Release no
GitHub, árvore limpa, `main` sincronizada com `origin/main`, build de produção e suíte de
200 testes verdes em Debug e Release. A base de código (≈16,2 mil linhas em 40 `.cpp` +
52 headers) cobre dois decks, mixer, análise offline com ONNX, SQLite v3 e navegação de
biblioteca — um escopo grande entregue em ~1 mês de commits.

A auditoria encontrou, porém, um conjunto de defeitos que a documentação e os testes não
revelam:

- **1 caminho de perda irreversível de dados** (falha transitória de leitura do banco →
  biblioteca inteira apagada no fechamento do app).
- **1 defeito de áudio que afeta toda reprodução com EQ** (filtros IIR com estado
  compartilhado entre os canais esquerdo e direito).
- **3 controles anunciados como funcionais que não funcionam**: filtro passa-baixa/alta,
  botão MASTER e PFL/CUE.
- **2 recursos centrais desligados na prática**: cancelamento de análise e cache de análise.
- **1 opção de build documentada que quebra a configuração** (`DJDECK_ENABLE_TESTS=OFF`).
- **Cobertura ilusória**: 16 dos 40 `.cpp` do produto não são compilados no target de
  testes — justamente a camada de integração (UI, TagLib, mixer) onde estão vários dos
  defeitos acima — e 7 testes viram `SKIP` verde quando a faixa de áudio externa não
  existe na máquina.

A prioridade não é a próxima feature do roadmap: é fechar os buracos de correção e
alinhar a documentação com o que o binário realmente faz.

---

## 2. Estado do repositório

| Item | Estado | Evidência |
|---|---|---|
| Branch / sincronia | ✅ `main` = `origin/main` = `c038b55` | `git rev-parse` e `git ls-remote origin refs/heads/main` |
| Tag / Release | ✅ `v0.7.0` anotada em `c038b55`; Release publicado em 2026-11-30, sem assets binários | `git show v0.7.0`, GitHub API `releases/tags/v0.7.0` (id 462832792) |
| Versão no código | ✅ `0.7.0` consistente | `CMakeLists.txt:3`, `Source/Main.cpp:24-25` (`versionNumber = 700`) |
| Árvore de trabalho | ✅ limpa, `git diff --check` limpo | `git status --short` vazio |
| Histórico | 106 commits, todos em 2026-11 | `git log --format=%ad` |
| Higiene | ⚠️ 26 arquivos `.log` soltos na raiz (ignorados pelo git, mas poluem o checkout) | `ls *.log \| wc -l` |
| Documentação | ⚠️ README diz CMake ≥ 3.22 e "Windows, macOS ou Linux"; o projeto exige CMake 3.25 e falha em `FATAL_ERROR` fora do Windows | `README.md:90,93` vs `CMakeLists.txt:1,89-94` |

---

## 3. Gates executados nesta auditoria

| Gate | Comando | Resultado |
|---|---|---|
| Build do produto (Release) | `cmake --build Builds --config Release --target djdeck` | ✅ exit 0, `djdeck.exe` 11.223.040 bytes |
| Build da suíte (Debug) | `cmake --build Builds --config Debug --target djdeck_tests` | ✅ exit 0 |
| Suíte Debug | `Builds/Debug/djdeck_tests.exe` | ✅ exit 0 — **200 casos / 130.515 asserções**, zero SKIP |
| Suíte Release | `Builds/Release/djdeck_tests.exe` | ✅ exit 0 — **200 casos / 130.515 asserções**, zero SKIP |
| Configuração com testes desligados | `cmake -U DJDECK_ENABLE_TESTS -D DJDECK_ENABLE_TESTS=OFF ...` | ❌ exit 1 — `No TARGET 'djdeck_tests' has been created` (ver §6.1, A6) |
| `git diff --check` | — | ✅ limpo |

**Avisos de compilação do produto (não bloqueiam, mas merecem limpeza):**

| Aviso | Local |
|---|---|
| `C4458` — declaração de `id` oculta membro da classe | `Source/DeckComponent.h:115` vs `:191` |
| `C4834` — retorno `[[nodiscard]]` descartado | `Source/PlaylistComponent.cpp:718` e `:725` |
| `C4189` — variável local `playlistId` nunca usada | `Source/PlaylistComponent.cpp:699` |

> **Ressalva sobre "zero SKIPs":** o resultado acima vale nesta máquina, onde a faixa
> externa `D:\Músicas\Dance 90\1. Freed From Desire (full vocals mixx).mp3` existe. Em
> outro ambiente, 7 casos viram `SKIP` e a suíte continua reportando sucesso (ver M16).
>
> O aviso `C4834` não é apenas cosmético: `removeTrackFromPlaylist` e
> `addTracksToPlaylist` devolvem `bool`, e o menu de contexto descarta o resultado —
> uma falha de escrita no banco passa despercebida ao usuário.

---

## 4. Planos de record × código real

| Plano | Checkboxes | Situação real |
|---|---|---|
| `docs/superpowers/plans/2026-11-30_biblioteca-navegacao-plano.md` | 56/56 ✔ | **Entregue** na v0.7.0; código e testes confirmam |
| `.hermes/plans/2026-11-10-layout-reformulation.md` | 52/52 ✔ | **Entregue**; `layout.json` → `LayoutConfig.hpp` no build |
| `.hermes/plans/2026-11-21_143343-offline-ml-beat-grid-sqlite.md` | 7 marcados / 65 vazios | **Enganoso**: as caixas nunca foram atualizadas, mas Beat This!, SQLite, BeatGrid e AnalysisService existem e têm testes. O plano está **desatualizado**, não a implementação |
| `.hermes/plans/2026-11-21_201500-key-lock-and-deck-sync.md` | 0/42 | **Não iniciado**: nenhum `TimeStretchAudioSource`, nenhum `DeckSyncController`, nenhum `signalsmith` no CMake ou no código |
| `.hermes/plans/2026-11-21-lightweight-analysis.md` | sem checkboxes | Documento de análise, não plano executável |

**Lição de auditoria:** os checkboxes do plano offline-ml mentem; o inventário foi feito
por presença de símbolos e call sites, não por marcação.

---

## 5. O que já foi implantado

| Item | Estado | Verificação |
|---|---|---|
| Dois decks independentes (Play/Pause + seek) | ✅ | `DeckPlayer.cpp`, slider de posição em `DeckComponent.cpp:50` |
| Mixer, crossfade, gain, EQ de 3 bandas | ✅ | `MixerComponent.cpp`, `ChannelStripComponent.cpp:16-36`, `DeckPlayer.cpp:103-140` |
| Pitch ±16% com resampling | ✅ (com ressalva) | `DeckComponent.cpp:39,444-457`; pitch altera a duração — ver §7 |
| Waveforms mini e big com playhead sincronizado ao áudio audível | ✅ | `test_deck_sync.cpp`, `getAudiblePositionInSeconds()` |
| Jog wheel com anel girando na batida, marcador vermelho e anel azul | ✅ | `JogWheelComponent.cpp`, `test_jog_wheel.cpp` |
| Detecção de BPM (TagLib → DSP → `--.--`) e grade Linear/Dynamic editável | ✅ | `BpmDetector.cpp`, `BeatGrid.cpp`, `BeatGridEditor.cpp`, `test_beat_grid.cpp` |
| Análise offline: Beat This! `small0`, tonalidade KeyNet, picos, persistência transacional | ✅ | `AnalysisService.cpp`, `TrackAnalysisPipeline.cpp`, `KeyAnalyzer.cpp`; 200 testes verdes |
| Tabela Camelot canônica | ✅ | `MusicalKey.cpp`, `CamelotKeyComponent.cpp`, `test_key_analyzer.cpp` |
| Biblioteca SQLite v3 com pastas/playlists, migração e CRUD virtual | ✅ | `LibraryDatabase.cpp` (1498 linhas), `test_library_database.cpp` |
| Árvore Biblioteca/Playlists/Explorer com varredura assíncrona | ✅ | `LibraryTreeModel.cpp`, `TimeSliceThread` em `LibraryComponent.cpp` |
| Filtro por nó (4 modos) e arraste multi-faixa | ✅ | `LibraryVisibleRows.h`, `test_view_mode.cpp`, `test_playlist_drag.cpp` |
| Metadados via TagLib + adaptador Unicode no Windows | ✅ (Unicode não validado com faixa acentuada) | `TagLibReader.cpp`, `TagLibFileStream.cpp`; pendência em `ROADMAP.md:134` |
| Regressão de acentuação da UI | ✅ | `test_ui_utf8.cpp` varre literais não-ASCII em `Source/` |
| Config centralizada por JSON com codegen no build | ✅ | `tools/layout_codegen.py`, `cmake/LayoutCodegen.cmake` |
| Release pública com screenshot atualizada | ✅ | GitHub API, `docs/screenshots/main-window.png` commitado em `c038b55` |

---

## 6. O que falta ou está quebrado

### 6.1 Alto impacto

| # | Achado | Evidência |
|---|---|---|
| A1 | **Risco de apagar toda a biblioteca.** Se `loadLibrary()` lança, o `catch(...)` faz `songs.clear()` (`PlaylistComponent.cpp:128-134`); o destrutor chama `saveLibrary()` (`:98-102`) → `replaceTracks(songs)` (`:190`) → `DELETE FROM tracks WHERE path = ?` para cada caminho do banco (`LibraryDatabase.cpp:783-805`). Um erro transitório de leitura na inicialização vira perda permanente das faixas ao fechar o app. | `PlaylistComponent.cpp:88-95,98-102,128-134,190`; `LibraryDatabase.cpp:771-819` |
| A2 | **Crosstalk estéreo no EQ/filtro.** As mesmas instâncias `lowFilter`/`midFilter`/`highFilter`/`filterLowPass`/`filterHighPass` processam o canal 0 e depois o canal 1 dentro do mesmo bloco. `juce::IIRFilter` guarda `v1`/`v2` no objeto, então o canal direito herda o estado final do esquerdo. | `DeckPlayer.cpp:54-68`; JUCE `juce_IIRFilter.h:217` e `juce_IIRFilter.cpp:323-350` |
| A3 | **Filtro passa-baixa/passa-alta não existe na UI.** `ChannelStripComponent.cpp:15-36` cria só TRIM, HIGH, MID e LOW; nenhum knob chama `DeckPlayer::setFilterAmount()`. O estágio LP/HP é código morto. README (`README.md:36`) e ROADMAP (`docs/ROADMAP.md:70`) afirmam que está funcionando. O diagrama no próprio header (`ChannelStripComponent.h:18`) desenha um knob FILTER que não é instanciado. | `ChannelStripComponent.cpp:15-36`; `DeckPlayer.cpp:259-262`; `README.md:3,36,81` |
| A4 | **Cancelamento da análise não funciona.** `runJobFor()` copia o flag compartilhado para um `std::atomic` **local uma única vez** (`:165-168`) e passa essa cópia ao pipeline. `cancel()` escreve no flag compartilhado (`:114-115`), que ninguém volta a ler. Além disso `cancel()` não tem nenhum chamador no produto e nenhum teste o cobre. | `AnalysisService.cpp:104-116,165-177`; `TrackAnalysisPipeline.cpp:145,193,307` |
| A5 | **Cache de análise nunca é consultado.** `LibraryDatabase::hasReusableAnalysis()` existe mas não tem call sites; toda verificação repetida redecodifica o arquivo. O ROADMAP afirma que "reabrir o app não repete análise válida" — o código não faz isso. A própria chave também está incompleta: `AnalysisCacheKey` guarda `modelId`, mas a comparação só checa `analyzer_version`, `model_version`, `file_size` e `file_mtime_ms` — **`content_hash` não participa**, apesar da decisão de arquitetura "Cache por conteúdo" (`ROADMAP.md:37`), então trocar o modelo ou alterar o arquivo mantendo tamanho/mtime reaproveita um resultado velho. | `LibraryDatabase.cpp:1165-1191`, `.h:28-35,186-189`; `AnalysisService.cpp:284-294`; `ROADMAP.md:37` |
| A6 | **`-DJDECK_ENABLE_TESTS=OFF` quebra a configuração.** O `add_custom_command(TARGET djdeck_tests POST_BUILD ...)` está fora do `if (DJDECK_ENABLE_TESTS)` (que fecha na linha 421). **Reproduzido no projeto real:** `cmake -U DJDECK_ENABLE_TESTS -D DJDECK_ENABLE_TESTS=OFF` → `CMake Error at CMakeLists.txt:425 (add_custom_command): No TARGET 'djdeck_tests' has been created in this directory.` / `Configuring incomplete` / exit 1. O mesmo padrão reproduz em projeto mínimo independente. | `CMakeLists.txt:284,293,421,425` |

### 6.2 Impacto médio

| # | Achado | Evidência |
|---|---|---|
| M1 | **Botão MASTER é decorativo.** `onMasterToggled` é disparado pelo header, mas nunca recebe handler; nenhum código lê `isMasterActive()`. O SYNC usa sempre o outro deck como referência, sem noção de master. | `DeckHeaderComponent.cpp:97-101`, `.h:56-61`; `MainComponent.cpp:164-193` (só liga `onSyncToggled`) |
| M2 | **PFL/CUE não roteia áudio.** No mixer, `cueButton` nunca recebe `addListener` e `setCueActive()` não tem chamadores; no deck, `setCue()` só escreve `cueActive`, que `getNextAudioBlock()` nunca lê. Não há segunda saída de áudio. | `ChannelStripComponent.cpp:38-44,63-66`; `DeckPlayer.cpp:229-231`, `:37-81`; `DeckPlayer.h:200` |
| M3 | **Falhas de abertura do banco da worker são ignoradas**; todos os `updateAnalysisStatus` são descartados com `(void)`. Se a conexão falhar, a faixa fica presa em `queued`/`analyzing` sem erro na UI. | `AnalysisService.cpp:63-71,173,183,192,205` |
| M4 | **Falha de abertura do banco da GUI só vai para o log**: a aplicação continua com `libraryDb` fechado e a biblioteca aparece vazia, sem aviso. | `MainComponent.cpp:44-50`; `LibraryDatabase.cpp:150-196,434-444` |
| M5 | **`key_camelot` gravado mas nunca lido de volta.** `loadTracks()` seleciona `tagged_key`, não `analysis_results.key_camelot`; após reabrir, `Song::keyCamelot` fica vazio e a coluna Tonalidade cai no fallback. | `LibraryDatabase.cpp:439-443` vs `:978-1003`; `PlaylistColumns.cpp:42-43` |
| M6 | **Importação não atualiza `visibleRows`.** Os caminhos do botão e do drag chamam `playlistTable.updateContent()` mas não `rebuildVisibleRows()`; como `getNumRows()` retorna `visibleRows.size()`, faixas novas não aparecem até troca de vista/refresh. | `PlaylistComponent.cpp:433-449,461-474,223-225,152-172` |
| M7 | **Grades vazias persistidas no fallback DSP.** `persistAnalysisResult` grava `MemoryBlock`s de tamanho zero em `detected_grid`/`active_grid` quando não há beats; a linha existe mas é indecodificável. | `LibraryDatabase.cpp:1024-1026,1049-1060`; `:302-303`; `:588-616` |
| M8 | **`sortOrderChanged()` é inerte:** ignora coluna e direção e só redesenha. As colunas são criadas com flags de ordenação, então o usuário vê o indicador mas a ordem nunca muda. | `PlaylistComponent.cpp:410-413`; `PlaylistColumns.cpp:9-16` |
| M9 | **Resultados de escrita do banco descartados no menu de contexto**, além dos `catch(...)` vazios em carregamento/salvamento. **Parcialmente resolvido na v0.7.1**: `saveLibrary()` agora loga a falha (`DBG`) em vez de `ignoreUnused(replaced)`; o `catch(...)` do construtor e o descarte no menu de contexto continuam. | `PlaylistComponent.cpp:88-95,130-136,190-197`; avisos `C4834` |
| M10 | **Plataformas anunciadas não funcionam.** `CMakeLists.txt:89-94` emite `FATAL_ERROR` fora de Windows x64/MSVC, mas o README ensina a compilar no Linux/macOS e lista `libasound2-dev` etc. | `README.md:93,116-140` vs `CMakeLists.txt:89-94` |
| M11 | **Aviso `C4458`** em `DeckComponent.h:115` (parâmetro `id` sombreia o membro `DeckComponent::id` em `:191`). | Build Release |
| M12 | **Curva constant-power do crossfader não vale na partida.** O construtor de `CrossfaderComponent` calcula os ganhos (`:21`) mas não dispara `onGainsChanged`; `MixerComponent` registra o callback só depois (`:21-27`). Até o primeiro movimento do fader, os dois decks ficam com `crossfadeGain = 1.0` em vez de ≈0,707 no centro — risco de clipping na saída. | `CrossfaderComponent.cpp:21,38-49`; `MixerComponent.cpp:21-27`; `DeckPlayer.h:206` |
| M13 | **Data race no ganho:** `applyGain()` escreve `transportSource.setGain()` na thread da GUI; no JUCE 9 `setGain` faz `gain = newGain;` **sem lock**, e a thread de áudio lê esse mesmo float a cada bloco. | `DeckPlayer.cpp:144-155`; JUCE `juce_AudioTransportSource.cpp` (`setGain` sem `ScopedLock` vs. leitura em `applyGainRamp`) |
| M14 | **O target de testes não depende do codegen.** `djdeck_layout_codegen()` é chamada em `CMakeLists.txt:191`, antes de `djdeck_tests` existir (`:301`); o `if (TARGET djdeck_tests)` em `LayoutCodegen.cmake:55` avalia falso — a dependência pretendida pelo comentário das linhas 50-54 nunca é criada. Testes podem compilar contra `LayoutConfig.hpp` obsoleto. | `CMakeLists.txt:191,301`; `cmake/LayoutCodegen.cmake:50-57` |
| M15 | **16 `.cpp` do produto não entram no target de testes** — `PlaylistComponent`, `MainComponent`, `DeckComponent`, `MixerComponent`, `ChannelStripComponent`, `LibraryComponent`, `TagLibReader`, `TagLibFileStream`, `VUMeterComponent`, `HotCuePadsComponent`, `BeatJumpComponent`, `BigWaveformsComponent`, `GlobalHeaderComponent`, `KnobComponent`, `RekordboxLookAndFeel`, `Main`. É exatamente a camada de integração que concentra os defeitos acima. | Comparação `Source/*.cpp` × `CMakeLists.txt:301-365` |
| M16 | **Testes degradam para SKIP verde fora desta máquina.** `test_waveform.cpp` tem 6 pontos de `SKIP(...)` quando não encontra a faixa real em `D:/Músicas/...`; `test_analysis_pipeline.cpp` tem mais um. Numa máquina sem esse arquivo a suíte continua "verde" com 7 casos sem cobertura real. | `tests/test_waveform.cpp:114,135,171,197,221,250`; `tests/test_analysis_pipeline.cpp:181-220` |
| M17 | **Arquivos de teste são listados à mão** (20 entradas), enquanto os fontes do produto usam glob: um `tests/test_*.cpp` novo entra no repositório e nunca na suíte, sem aviso. | `CMakeLists.txt:193-196` (glob) vs `:301-365` (lista manual) |

### 6.3 Baixo impacto / dívida técnica

- `BpmDetector::detectAsync()` roda a FFT dentro de `MessageManager::callAsync` — bloqueia a UI apesar do nome; além disso não tem chamadores no produto (`BpmDetector.cpp:413-429`).
- **VU mede pico, mas o código e os comentários dizem RMS**: a leitura em dB usa `buffer.getMagnitude()`, não RMS (`DeckPlayer.cpp:74-80` vs `:74` e `DeckPlayer.h:251`).
- ✅ **Resolvido na v0.7.1** — ao alternar passa-baixa ↔ passa-alta, o estado do filtro que fica inativo é resetado (`DeckPlayer.cpp`, `updateFilterCoefficientsIfNeeded`).
- **SYNC é one-shot e limitado a ±16%**: não acompanha mudanças posteriores de tempo e falha quando a diferença de BPM exige pitch acima de 16%, embora o motor aceite até 2.0× (`MainComponent.cpp:171-189`; `DeckComponent.cpp:480-484`; `DeckPlayer.cpp:272-277`).
- **O header gerado vive na árvore de fontes e é versionado** (`Source/LayoutConfig.hpp`): qualquer mudança em `layout.json` suja um arquivo rastreado (`cmake/LayoutCodegen.cmake:27`).
- ✅ **Resolvido na v0.7.1** — os 26 `.log` da raiz foram apagados (artefatos de execuções antigas, já ignorados por `.gitignore:52`).
- **A versão é duplicada manualmente em 4 lugares** (`CMakeLists.txt:3`, `Source/Main.cpp:24-25`, `README.md:222`, `CHANGELOG.md:10`) — coerentes hoje, sem fonte única.
- APIs sem uso no produto: `updateTrackMetadata`, `loadAnalysisResult`, `drawRating`, `addFolderChildren`, `moveFolder`, `AnalysisService::cancel`, `hasReusableAnalysis`, `setFilterAmount`, `getFilterAmount`, `getCrossfadeGain`, entre outras.
- Handlers vazios: `MainComponent::buttonClicked()` (`MainComponent.cpp:430-433`) e `MixerComponent::sliderValueChanged()` (`MixerComponent.cpp:39-42`).
- `absolutePath` percorre `submit → runJobFor → runPipeline` sem ser usado pelo pipeline.
- Runner de testes escreve marcadores de estágio no `stderr` a cada execução (`tests/main.cpp:42,48,53`).

---

## 7. Funcionalidades ausentes (fora do que está quebrado)

> **Tabela revista em 2026-12-03 (v0.7.8).** A coluna do meio é a situação do
> snapshot `c038b55` (`v0.7.0`); a da direita é a de 2026-12-03. Uma linha
> (**colunas BPM/Tom**) estava **errada quando foi escrita** — não é
> envelhecimento; a nota abaixo explica. O estado completo e actual está na
> **secção 19** e no `ROADMAP.md`, que é o documento vivo. Esta secção fica
> como registo histórico, não como lista de TODO.

| Item | Situação em `c038b55` | Situação em 2026-12-03 |
|---|---|---|
| **Key Lock / Master Tempo** (tempo muda, tom preservado) | ❌ Ausente. Plano completo (42 passos) sem execução; nenhum `signalsmith` no build | ✅ **Entregue na v0.7.8** — `TimeStretchAudioSource` sobre o Signalsmith Stretch 1.4.0. O botão KEY segue ausente: **não há nó no Figma** e o modo é activável por API |
| **Sincronização de fase e sync contínuo** | ❌ Ausente. O SYNC atual só iguala o tempo uma vez, no clique | ⚠️ **Metade.** O tempo das faixas iguala-se em key lock, sem o limite de ±16% (`DeckSyncController`); o **acompanhamento contínuo** e o **alinhamento de fase** seguem abertos (ciclo B) |
| **Interpolação de pitch com duração constante** | ❌ Ausente — hoje é resampling simples | ✅ **Entregue na v0.7.8** — é a mesma entrega do Key Lock; o pitch fica intacto com a duração constante |
| **Fonte customizada (open source)** | ❌ Ausente. Código pede "Inter" pelo nome, mas nenhum `.ttf`/`.otf` é distribuído | ❌ Ainda ausente |
| **Espectro / power spectrum em tempo real** | ❌ Ausente | ❌ Ainda ausente |
| **Segunda saída de áudio (PFL/fone)** | ❌ Ausente | ❌ Ainda ausente |
| **Hot cue persistente** | ❌ Ausente — posições vivem só em memória | ❌ Ainda ausente |
| **Colunas BPM e Tom na tabela da playlist** | ❌ Ausentes — BPM/Key aparecem só no deck e no payload de drag | ✅ **A afirmação estava ERRADA.** `PlaylistColumns.cpp:14,16` define `BPM` e `Tonalidade` **no próprio commit auditado** `c038b55`, com `CamelotKeyComponent::musicalKeyToCamelot` a formatar o tom. Não era envelhecimento: era alegação falsa, e repetiu-se na secção 18 |
| **Validação de caminhos Unicode no Windows** | ⚠️ Adaptador `_wfopen` existe, mas não há teste com faixa em caminho acentuado | ⚠️ Ainda sem o teste com caminho acentuado |
| **DVS / vinyl control / timecode** | ⛔ Decisão explícita de fora do escopo | ⛔ Mantém-se fora por decisão |

**O que a correcção das duas linhas ensina:** a alegação "ausente" não foi
verificada contra o ficheiro que a própria coluna "Origem" citava
(`PlaylistColumns.cpp:9-16` — as linhas que a citavam eram as que declaravam as
colunas). Um relatório que manda o leitor ao código tem de ser lido pelo
próprio autor antes de ser publicado.

---

## 8. Próximo incremento recomendado (um item)

> **Secção histórica — superada.** O bloco A3+A4+A5 recomendado aqui foi
> entregue na **v0.7.2** (`feded45`), tal como M12 e M16 na mesma leva; o que
> seguia (M4, M7, M9, M10) fechou na v0.7.4, M14/M17/H1/H2 na v0.7.5, D1–D4 na
> v0.7.6 e D5/M15 na v0.7.7. **Nenhum achado da auditoria resta em aberto** —
> ver `docs/ROADMAP.md` e a secção 19 para o que falta (só funcionalidades
> novas, não correcções).

**A1 foi corrigido na v0.7.1** (`LibraryDatabase::replaceTracks(allowRemovals)` +
`loadTracks(out)` + guard `libraryReadSucceeded` no `PlaylistComponent`, com teste de
regressão em `tests/test_hotfix.cpp`).

**Próximo bloco recomendado: A3 + A4 + A5.** São os três que ainda contradizem
diretamente o README/ROADMAP e afetam comportamento visível ao usuário:

1. **A3** — criar o knob de filtro passa-baixa/alta na UI (o estágio LP/HP já existe no
   `DeckPlayer` e está pronto para ser conectado) ou remover as promessas da documentação.
2. **A4** — fazer `cancel()` chegar ao pipeline (o flag precisa ser lido no loop, não
   copiado uma vez) e ligar o cancelamento a um caminho do produto.
3. **A5** — consultar `hasReusableAnalysis()` antes de reprocessar e completar a chave de
   cache com `content_hash`.

**Depois:** M12 (disparar `onGainsChanged` na inicialização do crossfader — correção de uma
linha) e M16 (os 7 testes que viram SKIP verde sem o MP3 externo).

---

## 9. O que NÃO foi verificado

- **Confirmação visual na tela.** Não houve inspeção da janela em execução nesta sessão;
  a verificação foi em nível de código, build, testes e bytes entregues à UI. Itens como o
  botão FILTER e o MASTER foram classificados por ausência de call sites, não por captura
  de tela.
- **Comportamento de áudio ao ouvido.** O crosstalk (A2) foi medido numericamente num probe
  (§10), mas não ouvido em alto-falantes/fones — a diferença L–R de 0,357 é na amplitude do
  sinal processado, não uma medição acústica.
- **Licença dos dados de treino** dos modelos, assinalada como pendente no ROADMAP.

---

## 10. Verificação independente por execução (probes)

Para responder "o código está realmente com esses problemas?", os achados verificáveis em
runtime foram **reprovados com um arquivo temporário de testes** ligado ao target
`djdeck_tests`. Os probes rodaram, imprimiram medições e foram removidos em seguida —
o repositório foi restaurado ao estado original (apenas este relatório permanece novo).

| Achado | Método | Resultado executado | Veredito |
|---|---|---|---|
| **A1** | Banco com 3 faixas → `replaceTracks({})`, exatamente o que o destrutor faz | `replaceTracks(vazio) -> true \| tracks antes=3 depois=0` | ✅ **Confirmado** — a lista vazia apaga as faixas |
| **A2** | Mesmo sinal em L e R, EQ `-6 dB`, coeficientes e loop copiados de `DeckPlayer.cpp:54-68,111-118` | instância compartilhada: **diff L–R = 0,357169**; uma instância por canal: **0**; controle com EQ 0 dB: **0** | ✅ **Confirmado e quantificado** — o defeito só aparece com EQ ativo |
| **A4** | Pipeline de teste faz polling do `shouldCancel`; `cancel()` chamado com o job já rodando | `polls antes=37 depois=92`; pipeline **NUNCA** viu o cancelamento | ✅ **Confirmado** |
| **M12** | Dois `DeckPlayer` + `CrossfaderComponent`, callback registrado como em `MixerComponent`, sem mover o fader | componente = **0,707107 / 0,707107**; decks = **1,0 / 1,0** | ✅ **Confirmado** |
| **A6** | Configure real com `-U DJDECK_ENABLE_TESTS -D DJDECK_ENABLE_TESTS=OFF` | exit 1, `No TARGET 'djdeck_tests' has been created` | ✅ **Confirmado** |
| **A3** | Todas as ocorrências de `setFilterAmount` | 2 (declaração + definição), **zero chamadas** | ✅ Confirmado |
| **A5** | Todas as ocorrências de `hasReusableAnalysis` | 2 (declaração + definição), **zero chamadas** | ✅ Confirmado |
| **M1** | Todas as ocorrências de `onMasterToggled` | 3 (declaração + disparo protegido); **zero atribuições de handler** | ✅ Confirmado |
| **M2** | Leituras de `cueActive` | 1 (`isCue()`), usado só em `test_deckplayer.cpp`; **zero no caminho de áudio** | ✅ Confirmado |
| **M6** | Call sites de `rebuildVisibleRows()` | só `loadLibrary`, `catch`, `setView` e `refresh`; **nenhum na importação** | ✅ Confirmado |
| **M8** | Corpo de `sortOrderChanged()` | parâmetros descartados, só `updateContent()` | ✅ Confirmado |
| — | Suspeita levantada durante a verificação: as factories de shelf/peak esperariam dB | `IIRCoefficients::makeLowShelf` recebe `gainFactor` **linear**; `decibelsToGain()` do `DeckPlayer` está **correto** | ❌ **Falso positivo descartado** |

**Ressalva importante sobre o A1 (precisão do gatilho):** o *mecanismo* destrutivo está provado,
mas o gatilho é mais estreito do que a frase original do relatório sugeria. O JUCE raramente
lança exceções, então o `catch(...)` de `loadLibrary()` dificilmente dispara; o caminho
realista é `LibraryDatabase::loadTracks()` devolver um array vazio porque o `SELECT` falhou
em uma conexão já aberta (sem lançar), seguido de `saveLibrary()` no destrutor. Quando a
abertura do banco falha, `saveLibrary()` sai cedo (`isOpen() == false`) e **não** apaga nada.
A severidade alta se mantém pela consequência irreversível, mas a descrição correta é
"falha de leitura em banco aberto", não "qualquer exceção".

**Correção de contagem (M16):** existem **12** pontos de `SKIP` na suíte; **7** dependem da
faixa de áudio externa (6 em `test_waveform.cpp` + 1 em `test_analysis_pipeline.cpp`) —
que é o número que o relatório cita. Os outros 5 dependem de modelos ONNX, copiados pelo
post-build, e não disparam num build normal.

**Estado após a verificação:** `git status` mostra apenas `reports/auditoria-2026-11-30.md`
como novo; `CMakeLists.txt` e `tests/` foram restaurados; a suíte reconstruída voltou a
**200 casos / 130.515 asserções, exit 0**.
---

## 11. Achados herdados dos relatórios por tarefa (removidos na v0.7.1)

Os relatórios de implementação por tarefa (`reports/task-*.md`) foram removidos na `v0.7.1`
por serem logs de execução de etapas antigas, já cobertos pelo `CHANGELOG.md`. Antes de
removê-los, os **achados ainda abertos** neles foram verificados no código atual e
preservados aqui:

| # | Achado herdado | Verificado em 2026-11-30 | Situação |
|---|---|---|---|
| H1 | O docstring de `tools/verify_keynet_parity.py` promete um gate que o código não executa: anuncia "C major → índice 19 (8B)" e "A minor → índice 7 (8A)", mas o script só checa paridade `PT == ONNX` (e a própria referência erra a tônica nesse sinal sintético) | `tools/verify_keynet_parity.py:9-12` — texto do docstring intacto | **Aberto** — corrigir o docstring (o gate real é paridade de implementação, não rótulo) |
| H2 | Reprodutibilidade do toolchain Python: `tools/export_keynet_onnx.py` exige `torch 2.15.0+cpu`, mas `models/openkeyscan3_manifest.json` declara `torch 2.8.0`; não há `requirements.txt`, lock nem instrução de setup no repositório | `tools/export_keynet_onnx.py:67-72` vs `models/openkeyscan3_manifest.json:104`; nenhum `requirements.txt`/`lock` versionado | **Aberto** — alinhar a versão do torch e versionar o lock do toolchain |

O terceiro achado do relatório original (o `.onnx` tem `sha256` no manifesto e o `.pt` de
18,8 MB fica fora do git) foi verificado como **conforme** ao desenho atual e não exige ação.

---

## 12. Segundo bloco de correções (v0.7.2)

| Achado | Estado | Evidência |
|---|---|---|
| **A4** | ✅ Resolvido | `AnalysisService::runJobFor()` passa a flag partilhada por referência ao pipeline; `cancel()` usa `operator[]` (sem criar entradas). Teste `tests/test_hotfix.cpp`: o pipeline vê o cancelamento. |
| **A5** | ✅ Resolvido | `hasReusableAnalysis()` consultada antes da análise; `AnalysisCacheKey.contentHash` (SHA-256) e `model_id` comparados; hash calculado uma vez por job. Dois testes: chave por conteúdo e cache hit sem chamar o pipeline. |
| **M12** | ✅ Resolvido | `CrossfaderComponent::setGainsCallback()` publica os ganhos atuais ao registrar; `MixerComponent` usa o setter. Teste: decks em 0,707/0,707 na partida. |
| **M16** | ✅ Resolvido | `test_waveform.cpp` gera WAV sintético; `test_analysis_pipeline.cpp` usa `writeClickWav`. Verificado com `DJDECK_TEST_FORCE_SYNTHETIC=1`: 209 casos / 130.570 asserções, zero SKIPs, em Debug e Release. |
| **A3** | ✅ Resolvido como divergência de documentação | README, ROADMAP, guia de layout e diagrama do `ChannelStripComponent` passam a declarar que o estágio LP/HP do motor não está exposto na UI (o Figma não tem nó nem espaço para um quinto knob). Decisão do usuário em 2026-11-30. |



---

## 13. Terceiro bloco de correções (v0.7.3)

| Achado | Estado | Evidência |
|---|---|---|
| **M1** | ✅ Resolvido | `onMasterToggled` agora tem handler: `DeckMasterState` (regra testada sem GUI) + `MainComponent::applyMasterState()`. O escravo segue o tempo do master. |
| **M2** | ✅ Resolvido | `ChannelStripComponent` implementa `Button::Listener`: o clique no CUE chega ao `DeckPlayer::setCue()`. `setCueActive()` também propaga. |
| **M3** | ✅ Resolvido | `AnalysisService` guarda a falha de abertura e `submit()` recusa os jobs. Teste com um caminho de banco impossibility. |
| **M5** | ✅ Resolvido | `loadTracks` faz LEFT JOIN a `analysis_results` e prefere BPM/tonalidade analisados. `tagged_bpm`/`tagged_key` deixaram de ser reescritos (RED provado: sem o fix, 128.0 sobrepunha a tag 100.0). |
| **M6** | ✅ Resolvido | Os caminhos de importação reconstroem o mapa de linhas visíveis (`rebuildVisibleRows()`). |
| **M8** | ✅ Resolvido | `sortOrderChanged` ordena as linhas visíveis por coluna e direção; desconhecidos (BPM/duração) no fim. A ordem persistida não é alterada. |
| **M11** | ✅ Resolvido | C4458 (`DeckComponent.h`, `KeyModelSession.cpp`) e C4244 (`CamelotKeyComponent.cpp`, `DeckPlayer.cpp`) eliminados. |
| **M13** | ✅ Resolvido | O ganho é publicado em `juce::Atomic<float>` e aplicado na thread de áudio (`getNextAudioBlock`). A escrita no transporte a partir da GUI deixou de existir. |
| **M15** | 🟡 Parcial | `PlaylistComponent`, `ChannelStripComponent`, `KnobComponent`, `VUMeterComponent` e `TagLibReader` agora são compilados no target de testes. Continuam fora: `MainComponent`, `DeckComponent`, `MixerComponent`, `LibraryComponent`, `GlobalHeaderComponent`, `BigWaveformsComponent`, `HotCuePadsComponent`, `BeatJumpComponent`, `TagLibReader` (restante), `VUMeterComponent` (restante) e outros. |

---

## 14. Estado dos achados após a v0.7.1 (re-verificado em `69c9b7a`)

Todos os achados abertos foram **re-verificados contra o código atual** — não contra o
snapshot `c038b55` auditado — por contagem de call sites e releitura dos trechos citados.

### Resolvidos

| Achado | Como | Verificação |
|---|---|---|
| **A1** | `replaceTracks(allowRemovals)` + `loadTracks(out)` + guard `libraryReadSucceeded` | `tests/test_hotfix.cpp` — banco com 3 faixas sobrevive à lista vazia |
| **A2** | `ChannelEq eqFilters[2]` — um conjunto de `IIRFilter` por canal | diff L–R com sinal idêntico: **0,01616 → < 1e-5** |
| **A6** | `POST_BUILD` movido para dentro de `if(DJDECK_ENABLE_TESTS)` | configure **e** build com testes OFF: exit 0 |
| Estado `v1/v2` do filtro inativo (§6.3) | reset ao trocar LP↔HP | `DeckPlayer.cpp`, `updateFilterCoefficientsIfNeeded()` |
| 26 `.log` na raiz (§6.3) | apagados | `ls *.log` → 0 |
| Tags de tarefa legadas na suíte | removidas (42 substituições) | `--list-tags` → nenhuma tag `Task*` |

### Parcialmente resolvido

- **M9** — `saveLibrary()` agora loga a falha (`DBG`) em vez de `ignoreUnused(replaced)`;
  o `catch(...)` do construtor e o descarte no menu de contexto continuam.

### Confirmados ainda abertos (evidência atual)

| Achado | Evidência em `69c9b7a` |
|---|---|
| **A3** | `setFilterAmount` → só `DeckPlayer.cpp:285` (definição) e `DeckPlayer.h:73` (declaração). **Zero chamadas.** |
| **A4** | `AnalysisService::cancel` → só `AnalysisService.cpp:104` e `.h:45`. **Zero chamadores**; o flag ainda é copiado uma única vez. |
| **A5** | `hasReusableAnalysis` → só `LibraryDatabase.cpp:1175` e `.h:201`. **Zero chamadas**; `content_hash` segue fora da chave. |
| **M1** | `onMasterToggled` → disparado em `DeckHeaderComponent.cpp:99-100`, declarado em `.h:61`. **Nunca recebe handler.** |
| **M2** | `cueActive` escrito em `DeckPlayer.cpp:255` e lido só por `isCue()`; `setCueActive` (`ChannelStripComponent.cpp:63`) **sem chamadores**. |
| **M3** | `workerDb.open (databaseFile);` (`AnalysisService.cpp:70`) — **retorno ignorado**. |
| **M4** | `MainComponent.cpp:44-46` — falha de abertura **só vai para o log**, o app segue com a biblioteca vazia. |
| **M5** | `loadTracks` seleciona `tagged_key` (`LibraryDatabase.cpp:439`), nunca `analysis_results.key_camelot`. |
| **M6** | `rebuildVisibleRows()` em 128, 135, 146, 151 — **nenhum** nos caminhos de importação (450, 476 só chamam `updateContent()`). |
| **M7** | `detected_grid`/`active_grid` continuam `BLOB NOT NULL` com escrita de bloco vazio. |
| **M8** | `PlaylistComponent.cpp:416-419` — `sortOrderChanged` ignora coluna e direção. |
| **M10** | `CMakeLists.txt:89-94` = `FATAL_ERROR` fora de Windows; `README.md:98,121,139-142` ainda ensina Linux/macOS. |
| **M11** | `warning C4458` em `DeckComponent.h:115` continua no build Release. |
| **M12** | `setCrossfaderPosition` (`MixerComponent.cpp:33`) **sem chamadores**; o construtor do `CrossfaderComponent` calcula os ganhos (`:21`) sem disparar `onGainsChanged`. |
| **M13** | `applyGain()` → `transportSource.setGain()` na thread da GUI; o JUCE 9 escreve o float sem lock. |
| **M14** | `djdeck_layout_codegen()` em `CMakeLists.txt:191`, `djdeck_tests` criado em `:301`; o `if (TARGET djdeck_tests)` em `LayoutCodegen.cmake:55` nunca é verdadeiro. |
| **M15** | Comparação `Source/*.cpp` × target: **40 fontes, 16 fora** (`PlaylistComponent`, `MainComponent`, `DeckComponent`, `MixerComponent`, `ChannelStripComponent`, `LibraryComponent`, `TagLibReader`, `TagLibFileStream`, `VUMeterComponent`, `HotCuePadsComponent`, `BeatJumpComponent`, `BigWaveformsComponent`, `GlobalHeaderComponent`, `KnobComponent`, `RekordboxLookAndFeel`, `Main`). |
| **M16** | 12 pontos de `SKIP`, dos quais **7** dependem do MP3 externo (`test_waveform.cpp` ×6, `test_analysis_pipeline.cpp` ×1). |
| **M17** | 21 entradas manuais em `tests/test_*.cpp` (o glob `file(GLOB_RECURSE ...)` da linha 193 é só para `Source/`). |
| **H1** | `tools/verify_keynet_parity.py:9-12` — docstring ainda promete `C major → 8B` / `A minor → 8A`. |
| **H2** | `tools/export_keynet_onnx.py:67-72` (torch 2.15.0) vs `models/openkeyscan3_manifest.json:104` (torch 2.8.0); sem `requirements.txt`/lock versionado. |

---

## 15. Estado depois da v0.7.4 (quarto bloco, 2026-12-01)

| Achado | Estado | Como foi resolvido |
|---|---|---|
| **M4** | ✅ Resolvido | `MainComponent` constrói um `LibraryOpenReport` (regra testada sem GUI, em `tests/test_library_open_report.cpp`, 6 casos) e publica o aviso na fila de mensagens — com a consequência (biblioteca vazia, nada gravado) e a causa técnica. |
| **M7** | ✅ Resolvido — **com descrição corrigida** | Relatado como "linha indecodificável persistida". A medição executada mostrou coisa pior: `juce::MemoryBlock` vazio tem `getData() == nullptr`; `sqlite3_bind_blob` com ponteiro NULL liga **SQL NULL**; `detected_grid`/`active_grid` são `BLOB NOT NULL`, logo o STEP devolvia `SQLITE_CONSTRAINT (19)` e a **transação inteira era desfeita** — no fallback DSP a análise completa (BPM, tonalidade, picos) nunca era persistida. Corrigido: sem grade detectada não se escreve nada em `beat_grids`. |
| **M9** | ✅ Resolvido | Os dois `catch (...)` do `PlaylistComponent` (construtor e `loadLibrary`) passaram a registar no log em vez de engolirem em silêncio. |
| **M10** | ✅ Resolvido | README passa a declarar **apenas Windows x64/MSVC** (CMake ≥ 3.25) e as instruções inválidas de Linux/macOS foram substituídas por uma nota explicando o `FATAL_ERROR`. |

### Ainda em aberto depois da v0.7.4

| # | Achado | Situação |
|---|---|---|
| M14 | O target de testes não depende do codegen (`if (TARGET djdeck_tests)` nunca é verdadeiro) | aberto |
| M15 (parcial) | 11 `.cpp` do produto fora do target de testes (`MainComponent`, `DeckComponent`, `MixerComponent`, `LibraryComponent`, `GlobalHeaderComponent`, `BigWaveformsComponent`, `HotCuePadsComponent`, `BeatJumpComponent`, `VUMeterComponent` restante, `TagLibReader` restante, `Main`) | aberto |
| M17 | `tests/test_*.cpp` listados à mão | aberto |
| H1 | docstring de `verify_keynet_parity.py` promete gate que não executa | aberto |
| H2 | toolchain Python sem pins; divergência de `torch` exportador vs manifesto | aberto |
| §6.3 | VU mede pico mas o código/comentários dizem RMS | aberto |

**Nota sobre a verificação de M4:** como `MainComponent` não está no target de
testes, a ligação do aviso à janela foi verificada por inspeção e pela suite
completa (o gate de compilação prova que `LibraryOpenReport` liga); a REGRA do
aviso — quando avisar e o que dizer — é coberta pelos 6 casos de
`[hotfix][M4]`.

---

## 16. Estado depois da v0.7.5 (quinto bloco, 2026-12-01)

| Achado | Estado | Como foi resolvido |
|---|---|---|
| **M14** | ✅ Resolvido | `djdeck_layout_codegen()` passou para o fim do bloco de testes, em `CMakeLists.txt`. **RED provado por execução:** tocar em `Source/layout.json` e compilar apenas `djdeck_tests` **não** regenerava o `LayoutConfig.hpp` (mtime do header inalterado); depois do fix, o mtime avança — a dependência existe. |
| **M17** | ✅ Resolvido | Os 22 ficheiros de teste passam a ser apanhados por `file(GLOB ... CONFIGURE_DEPENDS)` (como os fontes do produto). **RED provado por execução:** um `tests/test_zz_probe_m17.cpp` novo não aparecia em `--list-tests`; depois do fix, aparece — e o probe temporário foi removido. |
| **H1** | ✅ Resolvido | O docstring de `tools/verify_keynet_parity.py` passou a descrever o gate real (paridade de implementação PT == ONNX + confiança baixa no ruído), em vez de prometer "C major → 8B" / "A minor → 8A" — que o script nunca exigiu. |
| **H2** | ✅ Resolvido | Pins versionados (`tools/requirements-keynet.txt`, `tools/requirements-beat_this.txt`); os dois exportadores gravam no manifesto as versões do **ambiente** (`torch.__version__` etc.) em vez de literais; `check_versions()` compara sem a tag local PEP 440; manifestos alinhados com a verdade de campo (`producer_version` dos próprios ONNX: keynet **2.15.0**, beat_this **2.8.0**). Gate novo `tools/verify_toolchain_contract.py`: **RED = 14 violações, GREEN = exit 0**. |

### Ainda em aberto depois da v0.7.5

| # | Achado | Situação |
|---|---|---|
| M15 (parcial) | 11 `.cpp` do produto fora do target de testes (`MainComponent`, `DeckComponent`, `MixerComponent`, `LibraryComponent`, `GlobalHeaderComponent`, `BigWaveformsComponent`, `HotCuePadsComponent`, `BeatJumpComponent`, `VUMeterComponent` restante, `TagLibReader` restante, `Main`) | aberto |
| §6.3 | VU mede pico mas o código/comentários dizem RMS | aberto |
| §6.3 | 19 avisos de compilação pré-existentes (C4267/C4189/C4127/C4100/C4996/C4457) em `BeatThisDetector`, `KeyAnalyzer`, `BeatThisFeatureExtractor`, `TagLibFileStream` e `ort_bridge` — **nenhum** introduzido pelas correções | aberto (dívida técnica) |
| §6.3 | `BpmDetector::detectAsync()` corre a FFT na message thread e não tem chamadores | aberto |
| §7 | Key Lock / Master Tempo (✅ v0.7.8), sync contínuo de fase (⚠️ metade — a matemática está, a ligação não), hot cue persistente, BPM/Tom na tabela (**a linha era falsa** — as colunas existiam em `c038b55`; ver secção 7), fonte customizada, segunda saída de áudio | ausentes (funcionalidades) |

**Nota sobre os avisos de compilação:** a v0.7.4 documentava "zero warnings" —
verificação feita na altura sobre os ficheiros que essa leva tocou. A medição
completa de 2026-12-01 (comparação com o baseline por `git stash` +
recompilação) mostra **19 avisos no Debug e 20 no Release**, todos em ficheiros
que nenhuma das duas últimas releases alterou. A afirmação "zero warnings" da
v0.7.4 era exata para o seu âmbito e não para o projeto inteiro; este bloco
corrige o registo.

---

## 17. Estado depois da v0.7.6 (sexto bloco, 2026-12-01)

| Achado | Estado | Como foi resolvido |
|---|---|---|
| **§6.3 — VU pico vs RMS** | ✅ Resolvido (descrição corrigida) | `getMagnitude()` devolve o máximo absoluto do trecho (`findMinMax`, confirmado em `juce_AudioSampleBuffer.h:1092`), **não** RMS. A medição está certa — o LED de clip assume pico —, pelo que se corrigiu a descrição (código, header e guia de layout §5.7) e se fixou a semântica em `tests/test_level_semantics.cpp` (3 casos). |
| **§6.3 — `BpmDetector::detectAsync()`** | ✅ Resolvido | A estimativa corria dentro de `MessageManager::callAsync`, ou seja, na message thread: a FFT bloqueava a UI apesar do nome. Passa a usar um `ThreadPoolJob` (mesmo padrão de `DeckPlayer::detectBpm`); só o callback volta para a message thread. **RED provado** por um `AudioFormatReader` de teste que regista a thread da leitura. |
| **D4 — teste de SHA-256 não idempotente** (achado novo deste bloco) | ✅ Resolvido | `writeBytes` usava `createOutputStream()`, que **não trunca** (o `FileOutputStream` do JUCE abre com `OPEN_ALWAYS` + `FILE_END`). A partir da segunda execução, a escrita anexava no fim, a posição não batia e o `REQUIRE` abortava sem apagar o ficheiro — que crescia 50.000 bytes por execução. O helper apaga o ficheiro antes de escrever. |
| **§6.3 — 19 avisos de compilação** | ✅ Resolvido | Zero avisos em Debug e Release. Cada aviso corrigido pela causa real (índices `int` em `juce::Array`, guardas mortas em `KeyAnalyzer`, shadowing, `_wfopen_s` em vez de `_wfopen`). Dois eram bugs reais: o `replace` de `insert()` era ignorado (o TagLib pede para **substituir** bytes) e a constante `q` do CQT estava documentada como usada quando não é. |

### Ainda em aberto depois da v0.7.6

| # | Achado | Situação |
|---|---|---|
| M15 (parcial) | 11 `.cpp` do produto fora do target de testes (`MainComponent`, `DeckComponent`, `MixerComponent`, `LibraryComponent`, `GlobalHeaderComponent`, `BigWaveformsComponent`, `HotCuePadsComponent`, `BeatJumpComponent`, `VUMeterComponent` restante, `TagLibReader` restante, `Main`) | aberto |
| §6.3 | `BpmDetector::detectAsync()` continua sem chamadores no produto (o caminho ativo é `DeckPlayer::detectBpm`) | aberto (✅ removido na v0.7.7) |
| §7 | Key Lock / Master Tempo (✅ v0.7.8), sync contínuo de fase (⚠️ metade — a matemática está, a ligação não), hot cue persistente, BPM/Tom na tabela (**a linha era falsa** — as colunas existiam em `c038b55`; ver secção 7), fonte customizada, segunda saída de áudio | ausentes (funcionalidades) |

---

## 18. Estado depois da v0.7.7 (sétimo bloco, 2026-12-02)

| Achado | Estado | Como foi resolvido |
|---|---|---|
| **M15 — 16 `.cpp` fora do target** | ✅ Resolvido | Todos os 41 ficheiros de `Source/` compilam no target de testes. `Main.cpp` fica fora de propósito: define `main()`, que colidiria com o do Catch2 em `tests/main.cpp`. |
| **§6.3 — `BpmDetector::detectAsync()` sem chamadores** | ✅ Resolvido | Removido, junto com `DeckPlayer::detectBpm()` (o outro caminho, também sem call-site). O plano de 2026-11-21 já o mandava remover. |
| **D5 — a documentação dizia duas coisas opostas sobre a deteção de BPM** (achado novo) | ✅ Resolvido | O `CHANGELOG` prometia "disparando a detecção ao carregar uma faixa sem BPM conhecido"; o comentário da Task 9 dizia "o deck NAO deteta BPM ao carregar"; o `ROADMAP` só prometia restaurar o persistido. A verdade é a segunda — fixada agora por teste (`tests/test_deck_bpm_policy.cpp`), com o comentário contraditório de `loadFile` corrigido. |

### Ainda em aberto depois da v0.7.7

Nenhum item da auditoria de 2026-11-30 resta em aberto. O que segue são
funcionalidades do §7 (não eram correções):

| # | Item | Situação |
|---|---|---|
| §7 | Key Lock / Master Tempo | ~~ausente~~ — **entregue na v0.7.8** (ver secção 19) |
| §7 | Sync contínuo de fase | ✅ **Fechado na v0.7.11** — matemática testada **e** ligada ao acompanhamento contínuo (ver secção 21 e 22) |
| §7 | Hot cue persistente | ausente — os pads guardam posição em memória; depende de escolher onde gravar (ainda aberto em 2026-12-03) |
| §7 | BPM/Tom na tabela da playlist | ~~ausente~~ — **alegação errada**: as colunas existiam em `c038b55` (ver secção 7) |
| §7 | Fonte customizada na UI | ausente |
| §7 | Segunda saída de áudio | ausente |

---

## 19. Estado depois da v0.7.8 (primeiro incremento de funcionalidade, 2026-12-03)

Primeira entrega que **não** é uma correcção: o spec
`docs/superpowers/specs/2026-12-02-key-lock-sync-design.md` (aprovado pelo
utilizador, âmbito **API-only**) e o plano
`.hermes/plans/2026-12-02_112950-key-lock-sync.md`, em seis passos
(`ef6e67e` A0, `2e32531` A1+A2, `aac3f9d` A3, `93a8da7` A4, `2e081a0` A5,
`86018fa` A6 + release `v0.7.8`).

### Fechado

| Item | Estado | Como |
|---|---|---|
| **Key Lock / Master Tempo** (§7) | ✅ Entregue | `TimeStretchAudioSource.{h,cpp}` sobre o Signalsmith Stretch 1.4.0 (MIT, `FetchContent` com tag versionada) e `DeckPlayer::SpeedMode { vinyl, keyLock }`, com os dois motores como fontes **paralelas** do mesmo transporte — só uma corre por bloco, nunca encadeadas |
| **Interpolação com duração constante** (§7) | ✅ Entregue | a mesma entrega: taxa muda, pitch intacto, medido por contagem de passagens por zero (440 Hz a 1,16× e a 0,86×) |
| **§6.3 — SYNC truncado a ±16% em silêncio** | ✅ Entregue | `DeckComponent::applySpeedRatio(ratio, keyLock)` comanda o player; o truncamento aos limites do motor passa a ser **registado no log** (`DeckSyncController::matchBpm` devolve `clamped`) |
| **BPM efectivo com fonte de verdade única** | ✅ Entregue | `DeckPlayer::getEffectiveBpm()`; o slider passa a trim **relativo** à base — um toque nele já não cancela o comando externo |
| **§7 — colunas BPM/Tom na playlist** | ✅ Alegação errada | existiam em `c038b55`; ver secção 7 |

### Ainda em aberto depois da v0.7.8 (só funcionalidades novas)

| # | Item | Situação |
|---|---|---|
| 1 | **Sync contínuo + alinhamento de fase** | o SYNC iguala o tempo **uma vez**, no clique do MASTER; `alignPhaseSeconds` está testado mas **sem chamador em produção** (código morto) — fechado na v0.7.11 (ver secção 22) |
| 2 | **Botão KEY físico** | sem nó no Figma — o modo é activável por API (`setSpeedMode` + `setSpeed`) |
| 3 | **Filtro na UI** (knob LP/HP) | o estágio DSP existe no `DeckPlayer`; falta o controlo |
| 4 | **Espectro / feedback visual de amplitude** | ausente |
| 5 | **Hot cue persistente** | posições só em memória; falta decidir onde gravar |
| 6 | **Segunda saída de áudio** (PFL/fone) | ausente |
| 7 | **Fonte customizada** | o código pede "Inter" pelo nome; nenhum `.ttf`/`.otf` é distribuído |
| 8 | **Validação de caminhos Unicode** | adaptador `_wfopen` existe; falta o teste com caminho acentuado |
| 9 | **DVS / timecode** | ⛔ fora de escopo por decisão explícita |

### Nenhum achado da auditoria resta em aberto

O último lote de correcções fechou na v0.7.7 (D5, M15). O que resta na tabela
acima são **funcionalidades novas**, não dívida da auditoria de 2026-11-30.

### O que a execução ensinou e nenhum plano previa

- **O motor precisa de um `outputSeek` inicial** — sem ele o pitch saía a 23 Hz
  em vez de 440 (descoberto por probe contra o motor directo; o `outputSeek`
  também é o que lhe permite inferir a taxa).
- **A FIFO tem de aguentar o pré-roll do `outputSeek`** (~7250 samples a
  1,16×): com a dimensão original a suite **ficou travada** num laço infinito.
- **A FIFO é linear, não circular** — o motor lê a partir de um único ponteiro
  por canal.
- **`juce::Slider::setValue()` notifica assincronamente** (`sendNotificationAsync`):
  o listener corre na message thread, e um teste que mexe no slider tem de a
  deixar correr antes de afirmar.


---

## 20. Estado depois da v0.7.9 (botão do Key Lock, 2026-12-03)

| Item | Estado | Como |
|---|---|---|
| **Botão do Key Lock** (§7, "API-only") | ✅ Entregue | `Source/KeyLockButton.{h,cpp}` — o cadeado ao lado do slider de pitch, como no Serato: cinzento → cor de destaque, sem moldura. Geometria nos nós `keyLock1`/`keyLock2` do Figma → `layout.json` → codegen. O botão comanda o **modo**; um comando externo (o SYNC) acende-o sem o utilizador tocar. |
| **§7 — "Feedback visual de amplitude ou power spectrum"** | ✅ Descartado | Não é uso comum em software de DJ (decisão do utilizador, 2026-12-03). O VU meter por canal já dá o nível de que o DJ precisa. Retirado do ROADMAP. |
| **Tranco ao desligar o Key Lock** | ✅ Corrigido | O motor de tempo tem latência própria (~150 ms) e o buffer é descartado na troca: o áudio saltava para a frente. O transporte passa a andar pelo que a latência mudou. **Medido**: salto de 0,1096 → 0,0078; posição audível idêntica. |
| **Tranco ao ligar o Key Lock** | ✅ Corrigido | Ao arrancar, o motor consome o **pré-roll** (`outputSeek` = `inputLatency + taxa × outputLatency` — a *mesma* expressão da latência), o que avança o transporte sem o conteúdo avançar. Como os dois se cancelam, o shift desconta o pré-roll. **Medido**: deslocamento 0,000 s. |
| **Latência do motor convertida pela taxa errada** | ✅ Corrigido | Os samples do motor são do **dispositivo**; o código dividia pela taxa do **ficheiro**. **Medido**: a latência real é 150,0 ms (igual a 44100 e a 48000 — o STFT é temporal) e a app declarava 163,4 ms: 13,4 ms de playhead errado, em silêncio. |
| **Playhead recua ~150 ms durante um frame** ao ligar | ✅ Corrigido | O wrapper publica o **pré-roll pendente**; a posição audível desconta-o até o motor arrancar. |

### Lição do bloco (a que mais custou)

**A sonda tem de ser inequívoca.** A primeira medição usou uma **rampa** (o
valor do sample = a posição no ficheiro) e deu "81 ms de deslocamento" — mas
o phase-vocoder embaralha a fase de uma serra, e a posição implícita que dela
se lê é lixo. O teste da rampa foi **removido**, não afrouxado, e substituído
por uma sonda de **impulso**: inequívoca, e com ela o deslocamento mediu-se
0,000 s.

E: **o salto entre samples não apanha um buraco de silêncio** (silêncio →
silêncio dá um salto de zero). A suite mede também o **nível por bloco**.

### Ainda em aberto depois da v0.7.9 (só funcionalidades novas)

| # | Item | Situação |
|---|---|---|
| 1 | **Sync contínuo + alinhamento de fase** | ✅ **Fechado na v0.7.11** — contínuo no `timerCallback()` (30 Hz) e fase por deriva (`phaseCorrectionRatio`, testado) |
| 2 | **Hot cue persistente** | posições só em memória; falta decidir o formato de gravação |
| 3 | **Caminhos Unicode** | ✅ **Fechado na v0.7.10** — o teste com uma faixa em caminho acentuado existe e passa |
| 4 | **Fonte customizada** | o código pede "Inter" pelo nome; nenhum `.ttf` é distribuído |
| 5 | **Filtro (knob de UI)** | o estágio LP/HP existe; falta o controlo e a decisão de layout |
| 6 | **Segunda saída de áudio (PFL/fone)** | ausente |
| 7 | **DVS / timecode** | ⛔ fora de escopo por decisão explícita |

**Nenhum achado da auditoria de 2026-11-30 continua em aberto** — este bloco
é funcionalidade nova e correcções do que a própria v0.7.8 deixou por medir.

## 21. Estado depois da v0.7.10 (caminhos Unicode, 2026-12-04)

O item 3 da tabela anterior — **validação dos caminhos Unicode** — estava em
aberto desde o relatório inicial: o adaptador `_wfopen` existia desde o
começo, mas **ninguém teste o exercitava**. Um adaptador que nunca corre não
é um adaptador: pode estar errado na mão, no nome, ou na codepage.

### O que o teste prova

`tests/test_unicode_paths.cpp` cria uma faixa WAV real (1 s) num directório
com acentos (`Musicas_Acucar_Ç_ü_日本`) e num ficheiro acentuado
(`Faixa_Áéíóú_Ç_日本.wav`) — e um título com acentos e japonês
(`Ç_ü — Café 日本`). Depois:

1. **Lê** as tags pelo caminho acentuado → intactas.
2. **Lê a duração** pelo mesmo caminho → 1,000 s.
3. **Reescreve** as tags no mesmo caminho e relê → o novo título volta.
4. **Guarda no SQLite e relê** → o caminho volta byte a byte (`Á` e `日本`
   intactos), e o ficheiro continua a ser encontrado pelo caminho que o banco
   devolve — que é o que acontece quando a app reabre a biblioteca.

Passa em Debug e em Release, e também com
`DJDECK_TEST_FORCE_SYNTHETIC=1`.

### O bug que o teste quase não encontrou

O primeiro título com acentos voltou em **mojibake** (`Ãlbum Ã_Ã¼`). A causa
não era o produto: era o **teste**, que escrevia o álbum com um literal cru.
O MSVC lê um literal `const char*` na codepage do sistema — o mesmo motivo
pelo qual a guarda de UTF-8 do projecto existe para `Source/`.

**E aqui estava a lacuna: a guarda só varria `Source/`.** Um literal cru num
teste não estraga a aplicação — estraga a **expectativa**, e uma expectativa
em mojibake fabrica bugs que não existem e mascara bugs que existem.

Por isso a guarda passou a varrer também `tests/`, com duas distinções:

- O **nome** de um caso de teste pode ter acentos (vai para o relatório do
  Catch2, nunca para a tela) — o nome não é um valor.
- O **relatório** da falha passou a dizer *qual* ficheiro e *qual* literal: o
  `INFO` dentro do `for` fechava o escopo antes do `CHECK`, e uma guarda que
  não diz o que apanhou obriga a ir procurar à la.

O que a guarda estendida apanhou logo a seguir: em `tests/test_hotfix.cpp`, o
ficheiro temporário `djdeck_hotfix_a2_estéreo.wav` era criado com um literal
cru — **em disco chamava-se `djdeck_hotfix_a2_estÃ©reo.wav`**. Era inofensivo
(ninguém abre esse ficheiro pelo nome), mas era um bug real à espreita.

### Fica em aberto

Nada foi fechado por via deste bloco que não estivesse provado. Continua em
aberto, e **inalterado**:

| # | Item | Situação |
|---|---|---|
| 1 | **Sync contínuo + alinhamento de fase** | o SYNC iguala o tempo **uma vez**; `alignPhaseSeconds` está testado mas sem chamador em produção |
| 2 | **Hot cue persistente** | posições só em memória; falta decidir o formato de gravação |
| 4 | **Fonte customizada** | o código pede "Inter" pelo nome; nenhum `.ttf` é distribuído |
| 5 | **Filtro (knob de UI)** | o estágio LP/HP existe; falta o controlo e a decisão de layout |
| 6 | **Segunda saída de áudio (PFL/fone)** | ausente |
| 7 | **DVS / timecode** | ⛔ fora de escopo por decisão explícita |

### Gates da v0.7.10

- Suite completa: **275 casos / 130 976 asserções**, zero falhas, em Debug e em
  Release, e também com `DJDECK_TEST_FORCE_SYNTHETIC=1`.
- Suite executada duas vezes seguidas (mesmo resultado).
- Zero avisos nos dois builds; configure com testes OFF a sair com 0.
- `git diff --check` limpo.

## 22. Estado depois da v0.7.11 (SYNC contínuo + fase, 2026-12-04)

O item 1 da tabela anterior fecha aqui. E, como em todas as verificações contra
o código de hoje, apareceu mais do que o previsto.

### O que foi encontrado ao verificar o plano contra o código

**O botão SYNC do cabeçalho ainda usava o caminho antigo.** A v0.7.8 substituiu
o *one-shot* do sync pela máquina de estado do MASTER — mas só no caminho do
MASTER. O `onSyncToggled` continuava a chamar `setPitchPercent`, que truncava a
±16% **em silêncio** e deixava a faixa do escravo desafinada (sem key lock).
Dois caminhos para a mesma intenção, um deles errado — o sintoma de que uma
mudança ficou a meio.

### O que se entrega

- **Um caminho só** — `DeckMasterState::setSyncFollower` ("este deck segue o
  outro"; quem é seguido passa a master). Regra pura, testada sem GUI.
- **Contínuo** — o `timerCallback()` (30 Hz) repete o que o clique faz, pelo
  que o escravo segue o mestre quando ele muda de faixa.
- **Fase por deriva** — `DeckSyncController::phaseCorrectionRatio`: velocidade
  relativa somada à razão, banda morta de 10 ms, saturação em ±2%, catch-up em
  8 batidas. **A decisão do utilizador foi a deriva, não o salto**: o salto é a
  mesma classe de defeito de que se queixou no key lock.
- **O SYNC manda no tempo** (decisão do utilizador, como no Serato/Rekordbox) —
  o trim do escravo é compensado na base e o slider de pitch fica
  **desactivado** enquanto o sync está ligado, com a etiqueta a dizer porquê. O
  LookAndFeel diminuía os botões desactivados mas **não o slider**: um controlo
  morto com ar de vivo.
- **Sem tranco ao desligar** — `freezeAudibleSpeedIntoBase()` congela o tempo
  audível na base; o trim continua onde o utilizador o deixou.

### Os dois defeitos que o teste da etapa apanhou

1. **A fase empurrava a razão para além do limite do motor** (2,0 + 0,02 =
   2,02) e o motor truncava em silêncio — o defeito que a v0.7.8 corrigiu,
   reaberto por esta feature. A razão total volta a ser limitada e o `clamped`
   reporta a truncatura **final**.
2. **A fase vira a meia batida**: o `alignPhaseSeconds` reduz o deslocamento a
   ±meio beat, e um teste meu leu as posições sem a redução — afirmaria o
   contrário do que a matemática faz.

### Fica em aberto (e o que ficou conhecido)

| # | Item | Situação |
|---|---|---|
| 1 | **Hot cue persistente** | posições só em memória; falta decidir o formato de gravação |
| 2 | **Fonte customizada** | o código pede "Inter" pelo nome; nenhum `.ttf` é distribuído |
| 3 | **Filtro (knob de UI)** | o estágio LP/HP existe; falta o controlo e a decisão de layout |
| 4 | **Segunda saída de áudio (PFL/fone)** | ausente |
| 5 | **DVS / timecode** | ⛔ fora de escopo por decisão explícita |

**Limitação conhecida do que se fecha:** a fase é alinhada pelas **posições**,
o que pressupõe que ambas as grades começam em 0. Não há marcador de *downbeat*
persistido — a entrega alinha "batida contra batida", não "compasso contra
compasso".

**Corrigido na v0.7.12 — a lição desta secção estava errada.** A fase *não* se
alinha por deriva. Um erro de POSIÇÃO nunca se fecha com VELOCIDADE, e a
diferença permanente da latência entre o motor do escravo (key lock, ~150 ms) e
a do mestre (vinyl, ~13 ms) aparecia sempre no erro de posição. A correcção
saturava nos seus ±2% e afastava o BPM do escravo do mestre em vez de
aproximar — medido no ecrã do utilizador: mestre a 128,48, escravo a 125,95, e
a aritmética a confirmar (`128,48/126,40 = 1,01646`; `1,01646 − 0,02 =
0,99646`; `126,40 × 0,99646 = 125,95`). **A correcção de fase por velocidade foi
removida**: a fase alinha-se agora com um seek único, e a razão é aplicada por
evento, não a cada quadro.

**Os números da fase não são medidos.** Banda morta, saturação e catch-up são
constantes nomeadas num único sítio, propostas como ponto de partida: a previsão
é a fórmula (fechar `d` segundos a uma velocidade relativa `c` leva `d / c`
segundos; meio beat a 120 BPM fecha-se em ~12,5 s a 2%).

## 23. Estado depois da v0.7.12 (correcção do SYNC contínuo, 2026-12-04)

O utilizador reportou: "o sync está a recalcular em relação ao master toda a
hora, quando deveria apenas setar o mesmo número de BPM".

### O que a captura de ecrã provou

| | Header (BPM da faixa) | Jog (BPM efectivo) | Pitch |
|---|---|---|---|
| Deck 1 (MASTER) | 130.86 | **128.48** | +2.20% |
| Deck 2 (SYNC) | 126.40 | **125.95** | 0.00% |

O escravo devia estar a 128,48. A aritmética fechou o diagnóstico sem precisar
de hipótese: `128,48 / 126,40 = 1,01646` (a razão do match), e `126,40 ×
(1,01646 − 0,02) = 125,95` — ou seja, a correcção de fase da v0.7.11 estava
**saturada nos seus ±2%** e a empurrar para baixo, permanentemente.

### A causa raiz

A correcção de fase corrigia a VELOCIDADE com base num erro de POSIÇÃO, e uma
diferença de posição não se fecha com velocidade. O erro era permanente, não
acidental: comparar as posições **audíveis** de dois decks cujos motores têm
latências diferentes (escravo em key lock ~150 ms, mestre em vinyl ~13 ms) dá
uma diferença constante de ~137 ms — que a correcção perseguia sem a poder
fechar, saturada para sempre.

### O que ficou

- A razão aplica-se **por evento** (BPM do mestre ou do escravo mudou), não 30
  vezes por segundo.
- A fase alinha-se com um **seek único** no clique do SYNC, e só com os dois
  decks a tocar — com o escravo parado (o fluxo de cuear), o SYNC acerta o tempo
  e a fase alinha-se na mão.
- `phaseCorrectionRatio` foi **removida** (verde nos testes, zero chamadores,
  matematicamente incapaz do que prometia).

Fica em aberto o mesmo da secção 22: hot cue persistente, fonte customizada,
filtro e segunda saída PFL.

## 24. Estado depois da v0.7.13 (fase pelo primeiro pico + snap da grade, 2026-12-04)

Duas correcções, ambas a partir da mesma investigação: **medir** nas faixas
reais em vez de raciocinar sobre o código.

### Como se mediu

17 faixas da biblioteca, decodificando o blob da grade (codec DJBG v1) e o blob
dos picos (formato "jatm" do `AudioThumbnail`: pares `int8 min/max` por canal e
por ponto) e comparando cada batida da grade com o pico mais próximo do
envelope. A tabela completa está no commit; a soma é esta:

| | |
|---|---|
| âncora da grade (primeiro pico) | 0,045 s … **4,5 s** — **só 1 das 17 a tem em 0** |
| desvio sistemático grade↔picos | **−12,4 ms** (a mediana; a gama −47 ms a +12 ms) |
| dispersão por batida | ~40 ms — **a quantização** do envelope (1024 samples/ponto = 23,2 ms) |

### O que o utilizador reportou e o que a medição confirmou

Com Out Of Control como master e Pump Up The Jam como sync, "alinhei os beats e
as grades não permaneceram alinhadas". A âncora da primeira é **0,120 s** e a da
segunda **0,289 s** — a diferença de **169 ms** é o erro que o alinhamento pelas
posições comete. E "não permaneceram" tem a segunda causa, já corrigida na
v0.7.12: a correcção por deriva empurrava sem parar.

Fica resolvida a limitação que o ROADMAP registava desde a v0.7.11 ("a fase é
alinhada pelas posições, o que pressupõe que ambas as grades começam em 0").

### O que ficou (a proposta do Qwen, revista)

A proposta (snap ao envelope pela mediana, ataque vs. pico, o caminho de
persistência existente) foi verificada contra o código antes de ser aceite, e
duas premissas não se sustentavam:

- **os picos persistidos não são um envelope** — são os pares `int8 min/max` do
  "jatm". O envelope deriva-se (`max(|min|,|max|)` por ponto) e a contagem de
  pontos vem do blob (`point_count`). E 1 dos 17 blobs tem o último ponto
  incompleto, o que o descodificador tem de tolerar.
- **o envelope de nível 1024 não dá milissegundos** — 23,2 ms por ponto. O snap
  alinha o desvio **sistemático** (os −12 ms, que estão acima do ruído); para
  ±1 ms é preciso um nível mais fino (256 → 5,8 ms) ou o áudio.

E o arrasto contínuo do grid na waveform **não cabe** na big waveform: ela
mostra a faixa inteira (~200 ms por px) e `setWindowSeconds` nunca é chamado (o
default é 30 s → ~20 ms por px). O arrasto pertence à mini waveform, que é a
vista ampliada do deck.

### Fica em aberto

O mesmo da secção 23 (hot cue, fonte, filtro, PFL) mais:

- **o arrasto/fino na mini waveform** — o ajuste em tempo real e a roda para
  ±1 ms, no sitio onde a resolução permite (a mini, não a big);
- **um nível de picos mais fino** (256) se se quiser snap ao milímetro;
- **o `BPM×2`/`÷2` e o downbeat persistem**, mas a fase ainda pressupõe que o
  primeiro pico detectado é o pico musical — um downbeat errado continua a
  desalinhar tudo com a precisão certa.

## 25. Estado depois da v0.7.14 (o escravo não deriva do mestre, 2026-12-05)

### O que a captura provou

O utilizador fechou a v0.7.13 com uma captura: Deck 1 (mestre) a 130,86 BPM
e Deck 2 (escravo) a **130,60 com pitch −0,20%**. A conta fecha exactamente:

```
130,60 ÷ 130,86 = 0,998          ← o trim de −0,20% por cima da razão do sync
match.ratio puro = 1,035285      ← o que a base tinha
× 0,998 → 1,033214 → 126,40 × 1,033214 = 130,60   ✓ a captura
```

0,2% de erro de tempo = **0,119 s por minuto** = **1,06 batidas** numa faixa
de 4 minutos. Era o "as grades não permaneceram alinhadas" — uma deriva, não
um offset.

### Os três defeitos (e como se provaram)

| # | Defeito | Como se provou |
|---|---|---|
| 1 | O timer re-activava o slider de pitch do **escravo** 30×/s (a cauda do `timerCallback` re-activava qualquer slider desactivado, sem perguntar quem era o dono) — o sync desactivava-o e o timer re-activava-o logo a seguir | `DeckSyncController::pitchOwnedByUser` (função pura) + teste |
| 2 | A razão era escrita **uma vez**: a compensação do trim era uma fotografia, e o trim (multiplicador livre da base) podia mudar depois sem que o gatilho do sync dés pelo | `DeckSyncController::needsRatioUpdate` (função pura) + teste |
| 3 | O pitch do **jog** era aplicado **duas vezes** (o slider punha o trim, o jog punha a base): +1% no jog tocava a +2,01%, e com o sync ligado destruía a razão | `DeckComponent::applyJogPitch` + dois testes ao nível do deck |

**RED provado**: com o código antigo restaurado, 4 asserções falham (a
re-derivação da razão, a propriedade do slider, e as duas do pitch do jog).

### O que o Mixxx faz (e o que fica de fora)

- `synccontrol.cpp:271` — o `rate_ratio` do seguidor é reposto sempre que o
  líder muda: **derivado**, não escrito uma vez (é o defeito 2, corrigido).
- `bpmcontrol.cpp:574-650` — o servo de fase (`calcSyncAdjustment`): erro em
  **fração de batida**, banda morta de 1%, proporcional 0,7, tecto ±5%.
- `bpmcontrol.cpp:481` — `shortestPercentageChange`: o erro nunca luta através
  de meia batida.
- `bpmcontrol.cpp:600-607` — o toque do utilizador no pitch vira
  `m_dUserOffset` (um **alvo de fase**), não uma quebra do sync.

O servo de fase **fica de fora** desta release, e a razão está escrita no
ROADMAP: no djdeck a fase alinha-se com um seek único e, com os BPMs iguais,
o erro de fase é **constante** (não cresce) — o servo só é preciso para
*recuperar* a fase depois de um seek, sem um salto audível. É o próximo passo.

### Gates

299 casos / 131 051 asserções, zero falhas, Debug duas vezes + sintético;
Release (testes) verde; zero avisos nos dois builds; `git diff --check` limpo.
O link do binário Release do app ficou bloqueado pelo `djdeck.exe` que o
utilizador tinha aberto — todo o código Release compilou e linkou (o target
dos testes linka todo o `Source/` excepto `Main.cpp`, que não mudou).

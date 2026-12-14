# Auditoria completa — djdeck v0.9.0

**Data:** 2026-12-13
**Alvo:** repositório `djdeck`
**Commit auditado:** `d3781ebd755b225257cbf67e82998181e4d863e6` (`main`, tag `v0.9.0`)
**Release pública verificada:** `v0.9.0`, id `479817574`, `draft=false`, `prerelease=false`, sem assets
**Perfil:** auditoria de engenharia + qualidade + segurança aplicada
**Linguagem:** pt-BR

---

## 1. Resumo executivo

O `djdeck` está **maduro, funcional e tecnicamente saudável** para um app desktop de uma instalação. A v0.9.0 está publicada, o código fecha o ciclo prometido de análise offline, biblioteca SQLite, grade/beat grid, sync, key lock, waveform e CRUD de playlists.

Os **gates de build/teste passaram integralmente** nesta máquina:

| Gate | Resultado |
|---|---|
| Build app Debug | ✅ exit 0 |
| Build suíte Debug | ✅ exit 0 |
| Build app Release | ✅ exit 0 |
| Build suíte Release | ✅ exit 0 |
| Suíte Debug | ✅ 382 casos / 226.779 asserções / exit 0 / zero falhas |
| Suíte Release | ✅ 382 casos / 226.779 asserções / exit 0 / zero falhas |
| Suíte sintética | ✅ `DJDECK_TEST_FORCE_SYNTHETIC=1` / 382 casos / 226.779 asserções / exit 0 |
| App Release | ✅ boot, janela visível, WM_CLOSE, exit 0, stdout/stderr vazios |
| Toolchain Python | ✅ `tools/verify_toolchain_contract.py` exit 0 |

A auditoria **não encontrou backdoor, segredo versionado, execução remota, endpoint de shell, SQL concatenação vinda de utilizador nem destruição acidental de ficheiros de áudio**. O app não tem autenticação, multiutilizador, serviço de rede ou superfície de protocolo: o problema de segurança não é "controlo de acesso", é **integridade de memória/concurrency local e ciclo de vida**.

**Há 4 achados de engenharia relevantes.** O de maior valor é o da persistência mista:

1. **A5 — Descodificação parcial aceite como análise completa** — `TrackAnalysisPipeline` trata qualquer `reader->read()==false` depois do primeiro bloco como fim de stream e prossegue sobre o prefixo descodificado; `waveformTotalSamples` é o que foi lido, mas `result.error` fica vazio e `LibraryDatabase::persistAnalysisResult` grava `analysis_status='done'`. **RED reproduzido** com reader sintético: 1.327.104 de 2.646.000 samples, `error=''`, BPM 127,998705, `fallback_dsp`. A reachability foi depois reproduzida com MP3 truncados reais (5%, 10%, 25% e 50%): o prefixo suficiente produziu `error=''`, BPM fallback e waveform não vazia.
2. **`DeckPlayer::currentSpeed` é escrito na GUI e lido na thread de áudio sem sincronização** — data race formal, embora não tenha sido reproduzido sintoma audível nesta máquina.
3. **Submissão de análise rejeitada deixa a faixa visualmente "queued" para sempre** — o resultado de `AnalysisService::submit()` é descartado.
4. **Reanálise de ficheiro alterado sem grade válida pode deixar uma linha mista** — o hash novo e a waveform nova convivem com BPM/grade antigos preservados; depois da escrita, a própria linha mista passa a ser reutilizável pela cache.

Nota sobre A1 da primeira redação: **não foi descartada**. O caminho de submissão recusa uma worker sem base e o destrutor tenta remover jobs antes de fechar a base, mas `removeAllJobs()` pode expirar, o retorno é ignorado e o job não observa `shouldExit()`. Classifica-se como **hardening médio de encerramento**, não como UAF confirmado.

---

## 2. Estado do repositório no início da auditoria

| Item | Estado | Evidência |
|---|---|---|
| Branch | ✅ `main` | `git branch --show-current` |
| Sincronia remota | ✅ `main == origin/main == d3781eb` | `git rev-parse`, `git ls-remote` |
| Tag | ✅ `v0.9.0` em `d3781eb` | `git show -s`, `git ls-remote --tags` |
| Release GitHub | ✅ `v0.9.0` publicada | API `releases/tags/v0.9.0` |
| Versão no código | ✅ `0.9.0` / `versionNumber=900` | `CMakeLists.txt:3`, `Source/Main.cpp:24-25` |
| Árvore versionada | ✅ limpa de alterações tracked | `git diff --stat` vazio |
| Higiene git | ⚠️ um ficheiro novo não versionado: `docs/references/key-detection-modern-methods.md` | `git status --short` |
| Árvore de fontes | ⚠️ diretórios ignorados contêm material antigo/local: `reports/`, `Builds/`, `Scratch/`, `scratch_models/`, `scratch_review/`, `.superpowers/` | `git status --short --ignored` |
| Submódulos | ✅ nenhum | `git submodule status` vazio |
| Worktrees | ✅ nenhum registado | `git worktree list` |

**Nota:** o ficheiro `docs/references/key-detection-modern-methods.md` estava fora do commit da release no início da auditoria. É um levantamento deliberado e foi versionado num commit documental separado; este relatório de auditoria foi versionado noutro commit.

---

## 3. Gates executados

Todos os comandos abaixo foram executados nesta auditoria, não são herança do CHANGELOG.

| Gate | Comando | Resultado |
|---|---|---|
| Build suíte Debug | `cmake --build Builds --config Debug --target djdeck_tests -j 2` | exit 0 |
| Suíte Debug | `./Builds/Debug/djdeck_tests.exe` | exit 0 |
| Build app Release | `cmake --build Builds --config Release --target djdeck -j 2` | exit 0 |
| Build suíte Release | `cmake --build Builds --config Release --target djdeck_tests -j 2` | exit 0 |
| Suíte Release | `./Builds/Release/djdeck_tests.exe` | exit 0 |
| Suíte sintética | `DJDECK_TEST_FORCE_SYNTHETIC=1 ./Builds/Debug/djdeck_tests.exe` | exit 0 |
| Guarda UTF-8 | `./Builds/Debug/djdeck_tests.exe '[utf8]'` | exit 0 |
| Toolchain Python | `python tools/verify_toolchain_contract.py` | exit 0 |
| Configure com testes OFF | `cmake -S ... -B <scratch> -U DJDECK_ENABLE_TESTS -D DJDECK_ENABLE_TESTS=OFF` | exit 0 |
| Boot do app Release | `djdeck.exe` com stdout/stderr separados, janela enumerada e `WM_CLOSE` | exit 0 |
| Diff check | `git diff --check` | limpo |

**Contagens observadas nesta auditoria:** `382` casos e `226779` asserções em Debug e Release. O README ainda declara `220 casos / 130.646 asserções`, o que está desatualizado (ver achado D5).

**Reexecução final fresca (13:01–13:30, 2026-12-14):** build Debug da suíte exit 0; suíte Debug exit 0; build Release da suíte + app exit 0; suíte Release exit 0; suíte sintética `DJDECK_TEST_FORCE_SYNTHETIC=1` exit 0. Debug, Release e sintético: `All tests passed (226779 assertions in 382 test cases)`. Zero warnings; a única ocorrência textual de "error" nos logs é a saída esperada do negative gate `[beat-this negative gate]`. Logs locais: directório scratch temporário do runner de auditoria (não versionado).

---

## 4. Tamanho e composição

Medido com `pygount` sobre `Source/`, `tests/` e `tools/`, excluindo `Builds/`, `BuildsNoTests/`, `Scratch/`, `Source/Scratch/`, `third_party/`, `scratch_models/`, `scratch_review/`, `.git/`, `.superpowers/`:

| Linguagem | Ficheiros | Linhas de código | Comentários |
|---|---:|---:|---:|
| C++ | 113 | 16.733 | 6.332 |
| C | 49 | 1.439 | 1.394 |
| Python | 12 | 1.539 | 347 |
| **Total** | **174** | **19.711** | **8.073** |

A suíte Catch2 cobre 56 ficheiros `test_*.cpp` e reports de teste entram por glob em CMake, pelo que um teste novo não fica silenciosamente fora do binário.

---

## 5. O que já foi implantado

| Item | Estado | Verificação |
|---|---|---|
| App desktop Windows x64 MSVC / JUCE 9 | ✅ | build e boot no host |
| Dois decks, mixer, crossfader, gain, EQ 3 bandas, filtro LP/HP no motor | ✅ | `Source/DeckPlayer.cpp`, `Source/MixerComponent.cpp`, suite |
| Waveforms mini/big com posição audível e taxa do motor | ✅ | `Source/WaveformDrawScale.h`, `Source/MainComponent.cpp`, testes |
| Transporte por deck, seek com compensação de latência | ✅ | `tests/test_deck_sync.cpp`, `tests/test_deckplayer_*.cpp` |
| Key Lock / time-stretch Signalsmith | ✅ | `Source/TimeStretchAudioSource.cpp`, suite de qualidade |
| SYNC/MASTER contínuo, watchdog de fase e servo | ✅ | `Source/MainComponent.cpp`, `Source/DeckSyncController.cpp`, testes |
| Beat detection Beat This! + ONNX Runtime | ✅ | `Source/BeatThisDetector.cpp`, testes com modelo |
| Deteção de tonalidade KeyNet/ONNX | ✅ | `Source/KeyAnalyzer.cpp`, `Source/KeyModelSession.cpp`, testes |
| Fallback DSP quando o ONNX não está disponível | ✅ | `tests/test_analysis_pipeline.cpp` |
| Biblioteca SQLite v3 com pastas/playlists e migração XML | ✅ | `Source/LibraryDatabase.cpp`, `tests/test_library_database.cpp` |
| CRUD de playlists: remover de qualquer vista, mover entre pastas | ✅ | `Source/PlaylistComponent.cpp`, `Source/LibraryComponent.cpp`, testes novos |
| Integridade de tags: análise não sobrescreve `tagged_bpm`/`tagged_key` | ✅ | `tests/test_analysis_tag_integrity.cpp` |
| Grade Linear/Dynamic, editor, persistência, snap | ✅ | `Source/BeatGrid.cpp`, `Source/BeatGridEditor.cpp`, testes |
| Camelot canónico e partilha UI/analisador | ✅ | `Source/MusicalKey.cpp`, `Source/CamelotKeyComponent.cpp` |
| Caminhos Unicode | ✅ | `tests/test_unicode_paths.cpp` |
| Configuração JSON → header em build | ✅ | `tools/layout_codegen.py`, `cmake/LayoutCodegen.cmake` |
| Cache de análise por conteúdo + versão de analisador | ✅ | `Source/AnalysisCacheKey.h`, `tests/test_hotfix.cpp` |
| Áudio não é apagado por exclusão de playlist | ✅ | trilhas de `LibraryComponent`, `LibraryStore` |

---

## 6. Achados

Legenda: **Alta** = corrigir antes da próxima release; **Média** = corrigir na próxima leva; **Baixa** = dívida pequena; **Info/Hardening** = sem exploração local confirmada, mas convém fechar.

### 6.1 A5 — Descodificação parcial aceite como análise completa

**Estado:** **confirmado**
**Severidade:** Média (integridade de resultado persistido; efeito local)
**Confiança:** alta — reproduzido por reader injetado e por ficheiros MP3 truncados reais.

**O que é:** `TrackAnalysisPipeline::analyse` percorre o ficheiro em blocos de 8192 samples. Se `reader->read()` devolver `false` **depois do primeiro bloco**, o ramo de fim de stream limita-se a `break`. A análise continua sobre o prefixo descodificado: `currentOffset` fica menor que `lengthInSamples`, mas não há nenhum erro que indique truncamento. `result.waveformTotalSamples` passa a ser esse total parcial, e o resultado segue para a persistência com `result.error` vazio.

O `AnalysisService` trata um resultado sem `error` como sucesso e persiste com estado `done`, e a chave de cache (incluindo `content_hash`) depois reutiliza a mesma análise para os mesmos bytes.

**Impacto:** a waveform e, quando o prefixo é suficiente, o BPM descrevem apenas parte da faixa, enquanto a linha da biblioteca pode afirmar que a análise está completa. O resultado parcial só é persistido se também tiver waveform não vazia e o fallback DSP produzir BPM; uma truncagem demasiado curta para estimar BPM é corretamente recusada. A grade e a tonalidade não são garantidas em todos os prefixos — o resultado fallback-only não inventa grade.

**Evidência de código**

- `Source/TrackAnalysisPipeline.cpp:214-234` — `reader->read()==false` depois do primeiro bloco é tratado como fim normal; só o primeiro bloco vazio gera `"erro na leitura do audio"`.
- `Source/TrackAnalysisPipeline.cpp:272` — `result.waveformTotalSamples = currentOffset` (total real descodificado, possivelmente parcial).
- `Source/AnalysisService.cpp:225-260` — resultado sem erro/cancelamento persiste e publica como sucesso.
- `Source/LibraryDatabase.cpp:1422-1445` — estado `done` e `content_hash` gravados.

**Reproduções observadas**

1. **Reader sintético com falha a meio** (`setReaderFactory`):
   - ficheiro WAV de 60 s a 128 BPM;
   - wrapper devolveu `false` depois de 163 leituras;
   - observado: `declared=2646000`, `decoded=1327104`, `error=''`, `bpm=127.998705`, `source='fallback_dsp'`, `peaks=2644`;
   - o invariante `REQUIRE(result.error.isNotEmpty())` falhou como esperado.

2. **MP3 real truncado** (`1. Freed From Desire (full vocals mixx).mp3`, 4.206.877 bytes), processado pelo pipeline real:
   - 5% (210.343 bytes; 9,03 s) → `error=''`, BPM 129,971 fallback, waveform 1612 bytes;
   - 10% (420.687 bytes; 22,17 s) → `error=''`, BPM 129,006, waveform 3876 bytes;
   - 25% e 50% → `error=''`, BPM 128,999, waveform não vazia;
   - 2% (84.137 bytes; 1,14 s) → fallback sem BPM, erro explícito e persistência evitada.

O harness e os logs foram preservados fora do repositório; o teste temporário foi removido da árvore depois do RED.

**Correção mínima sugerida**

- Distinguir fim natural de leitura incompleta usando a relação entre `lengthInSamples` e `currentOffset`; quando a diferença exceder a tolerância conhecida do EOF JUCE, marcar `result.error` (por exemplo `"descodificacao truncada"`).
- Persistir truncamento como estado próprio (`truncated`/`failed`), não `done`.
- Regressão: manter o ReaderFactory que falha a meio e adicionar um fixture MP3 truncado real; exigir erro e não-persistência nos dois casos.

---

### 6.2 A2 — `currentSpeed` é partilhado entre GUI e áudio sem sincronização

**Severidade:** Média/Alta (data race formal)
**Confiança:** alta por leitura do uso; não provado por TSan nesta auditoria.

**O que é:** `currentSpeed` é um `double` comum. A GUI escreve-o em `applyCurrentSpeed()`; a thread de áudio lê-o em `getNextAudioBlock()` e usa-o para comutar/comandar o motor. Não é atómico nem protegido por lock. Formalmente é data race. Na prática, em x64 alinhado, a operação pode não rasgar, mas continua indefinido e pode causar leitura transitória estranha durante pitch rampa.

**Evidência**

- `Source/DeckPlayer.h:296` — `double currentSpeed = 1.0;`
- `Source/DeckPlayer.cpp:64` — leitura em `getNextAudioBlock()`
- `Source/DeckPlayer.cpp:348,353,357` — escrita em `applyCurrentSpeed()`

**Correção mínima sugerida**

Trocar `currentSpeed` por `std::atomic<double>` (ou publicar a pedido num atômico e deixar a thread de áudio usar apenas esse valor). Atualizar `getSpeed()`, `freezeAudibleSpeedIntoBase()`, `engineLatencySeconds...`, `getPlaybackRateForDraw()` e a rampa interna. Fechar com teste de speed-mode/pitch já existente.

---

### 6.3 A3 — Submissão de análise rejeitada deixa a UI presa em "queued"

**Severidade:** Média
**Confiança:** alta por leitura do caminho; facilmente demonstrável com a base da worker fechada.

**O que é:** `submitVerificationFor()` grava `analysis_status='queued'` na conexão GUI e no modelo, liga o indicador, mas ignora o booleano de `analysisService.submit()`. Se o serviço recusar porque o worker SQLite não abriu, não existe caminho de erro: a faixa fica visualmente em verificação para sempre.

**Evidência**

- `Source/PlaylistComponent.cpp:925-938` — update para `queued` e depois descarte do retorno de `submit()`
- `Source/AnalysisService.cpp:94-118` — `submit()` devolve `false` se `databaseUnavailable` ou `!workerDb.isOpen()`

**Correção mínima sugerida**

Capturar o retorno:

```cpp
if (! analysisService.submit (...))
{
    song.analysisStatus = "failed";
    song.analysisError = "servico de analise indisponivel";
    libraryDb.updateAnalysisStatus (song.trackId, "failed", song.analysisError);
    playlistTable.updateContent();
    return;
}
```

Adicionar teste de UI/serviço: worker recusado ⇒ status termina em `failed`, não em `queued`.

---

### 6.4 A4 — Reanálise de ficheiro alterado sem grade pode deixar linha mista

**Estado:** **confirmado por trace de código**; o cenário de bytes alterados ainda não tem teste end-to-end dedicado.
**Severidade:** Média
**Confiança:** alta para o mecanismo; o teste actual só fixa o caso de mesmo ficheiro.

**O que é:** quando uma análise nova não devolve grade válida mas existe uma grade ativa anterior, `persistAnalysisResult()` preserva o par BPM/confiança/source anterior para não combinar BPM novo com grade antiga. No mesmo ficheiro, isso é coerente. Se os bytes do ficheiro mudaram, a lógica continua a preservar o BPM/grade antigos ao mesmo tempo que grava `content_hash` novo, waveform nova e keys novas.

A distinção importa entre persistência e UI:

- a linha persistida fica com BPM/grade antigos, hash/waveform/key novos;
- `loadTracks()` pode mostrar o BPM antigo com a key nova;
- o callback tardio do `MainComponent` pode aplicar ao deck o **BPM novo** e, logo a seguir, a **grade antiga** carregada da base.

A cache não protege esta linha depois de escrita. Antes da reanálise, o hash novo força reanalisar a linha antiga; depois da persistência mista, `tracks.content_hash` passa a ser o hash novo e `hasReusableAnalysis()` considera a linha mista reutilizável para os mesmos bytes, tamanho e mtime. A afirmação anterior de que a cache impedia reutilizar a análise mista estava invertida.

**Evidência**

- `Source/LibraryDatabase.cpp:1239-1261` — ramo sem grade nova preserva BPM/anterior sem comparar o hash anterior.
- `Source/LibraryDatabase.cpp:1322-1374` — sem grade nova, a linha antiga de `beat_grids` fica intacta.
- `Source/LibraryDatabase.cpp:1376-1443` — waveform/keys novas e `content_hash`/`done` novos são gravados.
- `Source/LibraryDatabase.cpp:1456-1489` — `hasReusableAnalysis()` compara o hash atual e reutiliza a linha mista após a escrita.
- `Source/MainComponent.cpp:319-359` — o callback aplica BPM do resultado e grade ativa persistida.
- `tests/test_library_database.cpp:1600-1654` — cobre o cenário desejado de mesma análise, mas não cenário de ficheiro alterado.

**Correção mínima sugerida**

No ramo sem grade nova, só preservar BPM/grade anterior se a linha persistida ainda corresponde ao mesmo `content_hash`. Se o hash mudou, persistir BPM novo/sem grade e não combinar com grade antiga, ou neutralizar explicitamente a grade antiga e sinalizar a incoerência.

Fechar com teste: faixa analisada A, substituir bytes, reanálise sem grade, exigir coerência entre hash, waveform, BPM e grid persistidos; cobrir também o callback do deck para impedir BPM novo + grade antiga.

---

### 6.5 D5 — Documentação desatualizada vs binary e gates

**Severidade:** Baixa
**Confiança:** alta.

| Onde | Afirmação | Realidade |
|---|---|---|
| `README.md:68` | `220 casos / 130.646 asserções` | `382` casos / `226.779` asserções |
| `README.md:236` | versão definida como `0.8.1` / `versionNumber=801` | `0.9.0` / `versionNumber=900` |
| `README.md:259` | foca na correção da `v0.8.1` como última nota de implementação | já existe `v0.9.0` com correções novas |

**Correção:** sincronizar README com o estado real; idealmente gerar contagens por script a partir do output do Catch2 ou remover números estáticos do README.

---

### 6.6 D6 — Modelo ONNX tem fallback de diretório de trabalho atual

**Severidade:** Info/Hardening (segurança de deploy)
**Confiança:** alta por leitura; não é explorável no build normal porque o POST_BUILD copia o modelo ao lado do executável.

Tanto `BeatThisDetector` como `KeyModelSession` procuram primeiro o modelo ao lado do executável e, em seguida, no `getCurrentWorkingDirectory()`. Se uma instalação estiver incompleta e o utilizador lançar o app de um diretório com `beat_this_small0.onnx`/`openkeyscan3.onnx` e manifestos correspondentes, o modelo é carregado desse diretório.

O caminho verifica SHA-256/tamanho contra o manifesto ao lado do modelo. Isso reduz muito o risco, mas acopla confiança ao diretório atual, não a uma raiz de instalação fixa.

**Evidência**

- `Source/AnalysisService.cpp:38-49` — `locateBeatThisModel()` aceita o CWD quando o modelo ao lado do executável não existe.
- `Source/KeyModelSession.cpp:53-69` — `locateModelFile()` faz o mesmo fallback para `openkeyscan3.onnx`.
- `CMakeLists.txt:292-303` e `CMakeLists.txt:495-508` — o CMake copia modelo/manifesto/DLL ao lado do executável e da suíte.
- `python tools/verify_toolchain_contract.py` → exit 0 nesta auditoria; a comparação ONNX opcional foi ignorada porque o pacote `onnx` está ausente.

**Correção mínima:** manter apenas o diretório do executável; se o modelo não existir, falhar com erro claro e permitir caminho de override só em build de teste. Para uma auditoria formal, isto seria validado com a política de instalação real, fora do repo.

---

### 6.7 D7 — Validação incompleta dos outputs ONNX e âncora de confiança do modelo

**Estado:** **hardening confirmado** para a validação de tensor; **needs-validation** para a alcançabilidade de uma substituição de modelo no deployment real.
**Confiança:** alta para a ausência de validação e para a reprodução em harness; confiança de deploy limitada pela ACL/instalador ausente.

**O que é:** o contrato do Beat This valida o ficheiro do modelo por SHA-256 contra um manifesto irmão e valida nomes/rank. No entanto:

- o manifesto é autocontido: não há assinatura, atestado ou âncora independente no repositório; substituir o par `beat_this_small0.onnx` + `manifest.json` é suficiente para o hash passar;
- `ort_bridge_validate_signature` verifica rank de output (2), mas **não** verifica o tipo do tensor, nem garante que o output beat/downbeat tem `totalChunk` elementos;
- `ort_bridge_run_chunk` copia `totalChunk` floats do output para buffers de `chunkSize` sem comparar a forma/tipo real do tensor de saída;
- `ort_bridge_validate_key_signature` só confirma nomes e contagens; `ort_bridge_run_key` copia `numClasses` floats sem validar a forma/tipo real.

A mesma estrutura de manifesto aplica-se a KeyNet. A aritmética de chunking em `BeatThisDetector.cpp:280-305` mantém `totalChunk <= 1500`, igual ao tamanho dos destinos `chunkBeat`/`chunkDownbeat`; portanto, com um tensor malformado de um elemento, o problema proveniente da cópia é um **OOB read** do tensor de origem, não uma escrita além do buffer de destino.

**Reprodução independente**

Um harness compilou `Source/ort_bridge.c` contra ORT 1.32 e substituiu os outputs por tensors `[1,1]`:

| Modelo | Output malformado | Validação | Execução |
|---|---|---:|---:|
| Beat This float | `[1,1]` contra destino de 1500 floats | `validate_signature=1` | `run_chunk=0`, seguido de `memcpy` de 1500 floats a partir de tensor de 1 float |
| Beat This int64 | `[1,1]` | `validate_signature=1` | `run_chunk=0`; caminho de tipo incompatível, semeteer a cópia float |
| KeyNet float | `[1,1]` contra logits de 24 floats | `validate_key_signature=1` | `run_key=0`, seguido de `memcpy` de 24 floats a partir de tensor de 1 float |

O harness não crashou. A fonte estabelece que a cópia excede a alocação do tensor quando o output tem um elemento, mas **não houve confirmação sanitizer** do OOB read: os binários do harness não estavam instrumentados com ASan e não existe log sanitizer retido. O par modelo+manifesto continua a ser a única âncora de confiança; não existe assinatura independente do artefacto.

**Impacto:** não é bypass remoto nem cross-utilizador. É uma defesa de integridade de inferência enfraquecida: um modelo/manifesto substituído e com output malformado pode alcançar uma cópia out-of-bounds. A alcançabilidade depende de quem consegue alterar a instalação/artefactos.

**Validação de deploy pendente**

O facto que decide a severidade prática é a ACL/instalador real. A build local concede leitura aos utilizadores normais, mas o repositório não contém o instalador nem uma política de ACL do pacote final. Se a instalação for Program Files e não permitir escrita, o caminho não é praticável por outro utilizador; se for portátil ou tiver uma pasta gravável, pode ser.

**Correção mínima sugerida**

- exigir output `tensor_type == FLOAT`, `rank == 2`, `batch == 1` e `timeDim == totalChunk` em `ort_bridge_run_chunk`; exigir `numClasses` e tipo float em `ort_bridge_run_key`;
- fechar o gate com modelos malformados compilados com ASan (ou guard page), observando um OOB **read** em `run_chunk`/`run_key`;
- manter a validação e a criação da sessão associadas ao mesmo caminho de modelo, sem depender apenas do hash autocontido no manifesto;
- assinar ou atestar o par modelo/manifesto, ou fixar um digest independente no instalador.

---

### 6.8 D8 — O gate isolado dos modelos de tom salta mesmo quando o modelo existe

**Estado:** **confirmado, severidade baixa**
**Confiança:** alta; reproduzido nesta auditoria e confirmado independentemente.

Os testes `[KeyAnalyzer][Model]` saltam com a mensagem `modelo openkeyscan3.onnx nao disponivel` **apesar de o ficheiro existir ao lado do executável de testes**. A causa é que `KeyModelSession::isReady()` devolve `modelEnabledForTest && ready`, mas `ready` só passa a `true` depois de `loadModel()` correr. `loadModel()` é chamado dentro de `detect()`, não dentro de `isReady()`. Antes da primeira inferência o estado é “modelo ainda não carregado”, não “modelo ausente”, e o gate não distingue os dois.

Este skip é dependente do filtro/ordem: a suite completa `[KeyAnalyzer]` passa porque um teste anterior carregou o singleton por lazy-loading. O problema real é o filtro isolado `[KeyAnalyzer][Model]`, que salta os dois casos e devolve exit 4.

**Evidência observada**

- `Builds/Debug/djdeck_tests.exe '[KeyAnalyzer][Model]'` → `test cases: 2 | 2 skipped`, exit 4.
- `Builds/Debug/djdeck_tests.exe '[KeyAnalyzer]'` → 22 casos / 56.072 asserções, exit 0, porque um caso anterior primeira a sessão.
- `Builds/Debug/openkeyscan3.onnx` existe, com 18.794.759 bytes.
- SHA-256 do ficheiro confere com `models/openkeyscan3_manifest.json` (`4c73d99d…086`).
- `Source/KeyModelSession.cpp:154-156` — `isReady()` é `modelEnabledForTest && ready`.
- `Source/KeyModelSession.cpp:169-240` — `ready = true` só dentro de `loadModel()`.
- `Source/KeyModelSession.cpp:242-282` — `detect()` é quem chama `loadModel()` na primeira inferência.

**Impacto:** não quebra produção, porque `detect()` carrega o modelo sob demanda. É uma lacuna de gate: se o CI correr o filtro `[Model]` isolado, shufflar a ordem ou tratar esse filtro como obrigatório, a garantia real do KeyNet é silenciosamente perdida; Catch2 considera skips como não-falhas.

**Correção mínima:** separar os estados — por exemplo `isAvailable()`, `isLoaded()` e `isReady()` — ou expor `loadModel()`/`getLastError()` para o gate de teste. Assim o teste skip só quando o ficheiro/manifesto realmente não existirem.

---

## 7. Segurança e superfícies

### 7.1 O que foi verificado e está bem

| Controlo | Estado |
|---|---|
| SQL injection | ✅ a esmagadora maioria usa `prepare()` + `bind*()`. A única concatenação é `PRAGMA table_info("..." )` em `LibraryDatabase::tableHasColumn`, com nomes de tabela literais e comentário explícito de que não vêm de input |
| Execução de comandos/sistema | ✅ zero `system()`, `popen()`, `CreateProcess`, shell ou eval em produto |
| Segredos versionados | ✅ nenhum `password/secret/token/Bearer/private key` encontrado no código versionado |
| Scripts remotos | ✅ nenhum `eval`, endpoint HTTP, socket, RPC ou callback remoto |
| Ficheiros do utilizador | ✅ importar não apaga áudio; remover faixa de playlist apaga apenas relações no SQLite; `library.xml` legado é renomeado após migração, não apagado |
| Parsers binários críticos | ✅ `decodeBeatGrid` valida magic/version/campos e exige tamanho exato do blob; `WaveformEnvelope` limita pontos pelo espaço disponível |
| Modelos | ⚠️ valida hash + tamanho + nomes/rank antes de usar sessão ONNX, mas o manifesto é autocontido e o tipo/dimensões de output não são válidos (ver D7) |
| Threads de análise | ✅ flag de cancelamento é partilhada por referência e observada pela pipeline; correção antiga já testada |
| Ganho de áudio | ✅ publicado em atómico e aplicado na thread de áudio |
| EQ estéreo | ✅ cada canal tem o seu conjunto de filtros; regressão já existe |
| TagLib | ✅ fecha `FILE*`; adaptador de caminho largo cobre Unicode |

### 7.2 O que exige correção

Os achados A5, A2, A3 e A4 acima são, nesta auditoria, os pontos com impacto real de integridade/concorrência/disponibilidade local. D7 é um risco de integridade de modelo/deploy, bloqueado por ACL de instalação. Não há autenticação, multi-inquilário, sessão HTTP ou superfície remota, pelo que não se aplicam as classes de auth bypass, CSRF, IDOR, SSRF, SQLi multiutilizador, etc.

**Candidato rejeitado desta ronda:** a afirmação de que `ort_bridge_run_key` passa dois nomes de output a um grafo com um output e, por isso, quebram a inferência KeyNet está **incorrecta na prática** — `ort_bridge_run_key` pede `outputNames[0]` como único nome e um único `OrtValue`; `outputNames[1]` é um membro do array que não é consumido. O que permanece válido é a falta de validação do output tensor (D7), não a quebra da sessão.

### 7.2.1 A1 antigo — risco de encerramento de job parcialmente mitigado

A primeira redação dizia que o destrutor do `AnalysisService` podia fechar a base com um job a correr. A revisão independente mostra que a mitigação existe mas não fecha todos os casos:

- `AnalysisService::submit` recusa submeter se `databaseUnavailable || ! workerDb.isOpen()` (`Source/AnalysisService.cpp:99-105`);
- o destrutor chama `removeAllJobs(true,5000,nullptr)` **antes** de `workerDb.close()` (`Source/AnalysisService.cpp:85-91`);
- mas `removeAllJobs()` pode devolver `false` por timeout e o destrutor ignora esse retorno;
- `AnalysisService::Job::runJob()` (`Source/AnalysisService.cpp:174-177`) não consulta `ThreadPoolJob::shouldExit()`;
- o `removeAllJobs(true,...)` sinaliza a interrupção do job JUCE, mas não põe a flag de cancelamento do pipeline.

**Veredito:** hardening **médio** para robustez de encerramento/UAF potencial, não um exploit confirmado. Falta validar se jobs reais podem exceder 5 s e qual é o comportamento de `SQLite::close_v2()` com statements ainda activos. A correcção mínima é fazer o job observar `shouldExit()`, drenar/cancelar o pipeline, tratar a falha de `removeAllJobs()` e não fechar a base enquanto o job puder ainda usar os seus members.

### 7.2.2 Scanner da biblioteca — hardening de shutdown

A classificação inicial — "ignorar `stopThread(2000)` provoca espera indefinida" — estava errada. No Windows, um timeout de `stopThread` executa `killThread()` e `closeThreadHandle()`; os destrutores seguintes não esperam indefinidamente sobre esse handle já fechado.

O risco real está **antes** do stop: `LibraryComponent::~LibraryComponent` liberta `treeRoot` na linha 69, cada `LibraryTreeModel` destrói o seu `DirectoryContentsList`, e `DirectoryContentsList::stopSearching()` remove sincronizamente o `TimeSliceClient`. Se `useTimeSlice()` já estiver a executar e ficar bloqueado em I/O de directório, essa remoção espera pelo callback sem timeout. Só depois é alcançado `directoryThread.stopThread(2000)`.

Não foi encontrado UAF: a árvore é desligada antes da thread e o `TimeSliceThread` sincroniza a remoção do cliente. Severidade baixa, disponibilidade local; falta um fixture determinístico com callback bloqueado para confirmar reachability e tempo de espera.

### 7.3 Riscos de supply-chain e release

| Risco | Estado | Nota |
|---|---|---|
| SQLite e ONNX Runtime | ✅ URLs e SHA-256 fixadas em `CMakeLists.txt` | boa prática |
| JUCE, TagLib, utfcpp, Signalsmith, Catch2 | ⚠️ `GIT_REPOSITORY` + `GIT_TAG` versionada, sem hash imutável Além disso, tags Git não são autenticadas por fetch |
| Assinatura de binários | ❌ não há assinatura/atestado no repo | adequado para build local; bloqueia confiança de update |
| CI | ❌ sem workflow versionado no repo | gates passaram aqui, mas sem proteção por pull request |
|| Toolchain Python | ✅ contract gate exit 0 | `onnx` ausente no host, comparação opcional com `producer_version` foi ignorada |
|| Modelo ONNX ao lado do exe de testes | ⚠️ `[KeyAnalyzer][Model]` → 2 casos skipped | ver D8: o ficheiro existe, mas o gate confunde “não carregado” com “ausente” |

Isso não é uma vulnerabilidade explorável por si só. É uma lacuna de supply-chain: se o projeto passar a distribuir binários, precisa de hash imutável, CI e assinatura.

---

## 8. Cobertura da auditoria

Esta auditoria cobriu, por leitura de fonte e execução de gates:

- App shell, timers, sync, waveform, decks e mixer
- Pipeline de análise, DSP, BPM, key, beat grid
- Persistência SQLite, migrações, CRUD, análise e cache
- Modelos ONNX e ponte C
- UI, biblioteca, playlists, explorer, dialogs e ciclo de vida
- Build, codegen, toolchain Python, documentação e gates
- Segredos, execução remota, destruição de ficheiros e injeção de SQL
- App boot e WM_CLOSE no host

A camada paralela de "security ledger" foi preparada num diretório externo. A onda inicial de 9 caçadores foi interrompida por limite de taxa externo do modelo; uma segunda bateria de **3 revisores independentes** concluiu a validação de A4/A5, D7/D8 e lifecycle/audio-thread. O coordenador revalidou directamente os veredictos contra a árvore e os artefactos de execução.

**Nota sobre os 9 caçadores:** o fan-out inicial não produziu saídas completas e não conta como cobertura. Os resultados independentes posteriores confirmaram A5 (pipeline e MP3 truncado real), A4 (trace de código), D7 (harness de outputs ONNX malformados; ACL ainda bloqueada), D8 (skip dependente de filtro/ordem) e o hardening A1. A sugestão de "KeyNet quebrada por `outputNames`" foi rejeitada: a função passa um único output; o problema real é a ausência de validação da forma/tipo do tensor.

**Artefactos formais externos:** o directório externo do run de auditoria contém `architecture.md`, `coverage-ledger.json`, `findings.json`, `REPORT.md`, `FINDINGS-DETAIL.md`, `NEEDS-VALIDATION.md` e `run-metadata.json`. O run de segurança está **incompleto**: sem sandbox OS-enforced, com nove unidades deferred e sem os dois critics finais. O `findings.json` retém 5 `needs_validation` e 1 `rejected`; o registo do scanner e o registo de output ONNX foram ambos verificados em revisão independente final e estão retidos. No ONNX, `GetDimensions` é consultado mas os valores, tipo e contagem não são validados; o caminho malformado é read-side e a execução ASan em sandbox permanece bloqueada.

**Limite explícito:** os binários da suite e do app correram no host Windows, que é a plataforma suportada pelo projecto. Não existia neste host um sandbox OS-enforced com ambiente vazio/rede isolada para a auditoria de segurança. Assim, não se pode afirmar "fuzz completo" nem "sanitizer completo". A reprodução de A5 e o harness D7 ocorreram no host, fora do sandbox formal exigido pelo workflow; os seus resultados são evidência de engenharia, mas o run de segurança formal permanece incompleto. Nenhum achado de corrupção de memória foi apresentado como vulnerabilidade confirmada sem reprodução e sem o blocker de deployment explicitado.

---

## 9. O que falta — funcionalidades abertas

| Item | Estado | Observação |
|---|---|---|
| Campo de busca na biblioteca | ❌ | sem `TextEditor` no bloco de faixas |
| Reordenar faixas numa playlist | ❌ | ordem é de vista, não persistida |
| Botão `+` para criar playlist | ❌ | depende de geometria nova no Figma |
| Segunda saída de áudio PFL/fone | ❌ | ausente |
| Hot cue persistente | ❌ | posições em memória |
| Fonte personalizada | ❌ | usa fonte do sistema |
| DVS/timecode | ⛔ | decisão explícita de fora do escopo |
| Teste da fase com taxa ≠ 1 | ❌ | aritmética pronta, sem teste na v0.9.0 |
| BPM do editor vs `analysis_results.bpm` | ❌ | divergência registrada na nota de verificação |
| Snap ao milímetro | ❌ | envelope persistido ainda é nível 1024 |

---

## 10. Próximo incremento recomendado — um item

**Fechar a tolerância à descodificação truncada no `TrackAnalysisPipeline` (A5).**

É o achado de maior valor porque afecta o dado que fica persistido e que a cache reutiliza. A correção é pequena e testável:

1. comparar `currentOffset` com `reader->lengthInSamples`;
2. quando a diferença exceder um bloco de tolerância, definir `result.error`;
3. propagar esse erro até `AnalysisService` para não persistir `done`;
4. fechar com fixture truncado via `setReaderFactory`.

Na mesma leva pequena: A2 (`currentSpeed` atómico), A3 (retorno de `submit()`), A4 (hash coerente no ramo sem grade), D6/D7 (fonte única e validação do tensor ONNX) e D8 (separar “modelo disponível” de “modelo carregado” no gate de teste). A1 antigo fica como hardening: validar retorno de `removeAllJobs()` e honrar `shouldExit()`.

---

## 11. Apêndice — evidência resumida

| Evidência | Valor |
|---|---|
| Suíte | `All tests passed (226779 assertions in 382 test cases)` — Debug, Release e sintético |
| App Release boot | janela visível `djdeck`; `stdout=0 bytes`, `stderr=0 bytes`; `WM_CLOSE` → exit 0 |
| App Release tamanho | `11373056` bytes |
| Toolchain | `verify_toolchain_contract.py` → `OK: contrato do toolchain intacto` |
| Git | `main == origin/main == d3781eb`, `v0.9.0` publicada |
| LOC | `19711` código, `8073` comentários, `174` ficheiros fonte/teste/ferramenta |
| Release remota | `id=479817574`, `target_commitish=main`, sem assets |

**Fim do relatório.**

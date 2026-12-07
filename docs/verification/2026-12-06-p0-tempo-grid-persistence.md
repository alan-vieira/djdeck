# P0 — Reparação de BPM e persistência da grade de batidas

**Data:** 2026-12-06
**Branch:** `feature/p0-beat-grid-persistence` (worktree isolada)
**Plano:** `.hermes/plans/2026-12-06_202500-p0-beat-grid-persistence.md`
**Spec:** `docs/superpowers/specs/2026-12-06-p0-beat-grid-persistence-design.md`

---

## 1. Os três defeitos reparados

| # | Defeito | Onde | Como se manifestava |
|---|---------|------|----------------------|
| D1 | O BPM vinha do **centro de uma bin de histograma log2** | `Source/BeatThisDetector.cpp` (caminho antigo) | 126,403 BPM em vez de 124,766 BPM numa faixa de ~125 BPM (erro de 1,3 %) |
| D2 | A persistência **substituía a grade Dynamic detectada por uma reconstrução Linear** | `Source/LibraryDatabase.cpp` (`persistAnalysisResult`, `replaceDetectedBeatGrid`) | A grade activa deixava de ter os timestamps ML; a fase e o readout divergiam |
| D3 | Uma reanálise **sem grade nova** escrevia um BPM fallback por cima da grade antiga | `Source/LibraryDatabase.cpp` (`persistAnalysisResult`) | Biblioteca com BPM de origem diferente dos timestamps que a grade continha |

## 2. Commits

| Commit | Tarefa | Conteúdo |
|--------|--------|----------|
| `d8458fa` | 1 | `Source/TempoEstimator.{h,cpp}` + `tests/test_tempo_estimator.cpp` — estimador puro sobre timestamps (mediana, tolerância `max(0,030; 0,05·mediana)`, núcleo com maioria estrita, média do núcleo, `60/período`). Sem clamp `[70,180]`. |
| `74e46f0` | 2 | `Source/BeatThisDetector.{h,cpp}` — o detector passa a chamar `estimateTempo()`; o caminho do histograma desapareceu. |
| `dce3bf2` | 3 | `Source/LibraryDatabase.{h,cpp}` + `tests/test_library_database.cpp` — a grade Dynamic detectada passa a ser a activa; a `userEdited` é preservada byte a byte; reanálise sem grade preserva o par BPM/confiança. |
| `9da82e1` | 4 | `Source/AnalysisVersion.h` (novo), `Source/AnalysisService.cpp`, `Source/LibraryDatabase.{h,cpp}`, `tests/test_analysis_backfill.cpp` (novo), `tests/test_hotfix.cpp` — versão do analisador = 2 e backfill idempotente das grades. |

## 3. Evidência RED → GREEN

| Tarefa | RED observado | GREEN |
|--------|---------------|-------|
| 1 | `TempoEstimator` inexistente (falha de compilação) | `[TempoEstimator]` — 66 asserções / 7 casos |
| 2 | Detector devolvia o centro da bin | `[BeatThis]` + `[TempoEstimator]` verdes |
| 3 | **7 casos, 6 falhas** — `detected.bpm` continuava Linear e o BPM fallback misturava-se com a grade antiga | `[BeatGridPersistence]` — 227 asserções / 7 casos |
| 4 | **6 casos, 4 falhas** — BPM continuava `126.4033` e `currentAnalysisVersion` era `1` | `[Backfill]` — 133 asserções / 6 casos |

## 4. Gates

| Gate | Comando | Resultado |
|------|---------|-----------|
| Debug (build + suite) | `cmake --build Builds --config Debug --target djdeck_tests -j 4` + `Builds/Debug/djdeck_tests.exe` | **All tests passed (131488 assertions in 319 test cases)** — exit 0 |
| Filtro base de dados | `Builds/Debug/djdeck_tests.exe "[Database]"` | 874 asserções / 48 casos — exit 0 |
| Filtro M7 | `Builds/Debug/djdeck_tests.exe "[hotfix][M7]"` | 17 asserções / 2 casos — exit 0 |
| Filtro backfill | `Builds/Debug/djdeck_tests.exe "[Backfill]"` | 133 asserções / 6 casos — exit 0 |
| Filtro estimador | `Builds/Debug/djdeck_tests.exe "[TempoEstimator]"` | 66 asserções / 7 casos — exit 0 |
| Release (build + suite) | `cmake --build Builds --config Release --target djdeck_tests -j 4` + `Builds/Release/djdeck_tests.exe` | **All tests passed (131488 assertions in 319 test cases)** — exit 0; **0 warnings** no log do build |
| Testes OFF | `cmake -B BuildsNoTests -DJDECK_ENABLE_TESTS=OFF` + `cmake --build BuildsNoTests --config Debug --target djdeck -j 4` | **exit 0** — `BuildsNoTests/djdeck_artefacts/Debug/djdeck.exe` (40,4 MB); **0 erros, 0 warnings** |
| Árvore | `git diff --check` / `git status --short` | `git diff --check` sem erros; untracked: `BuildsNoTests/` (adicionado ao `.gitignore`) |

## 5. Medição read-only da biblioteca real

`%APPDATA%/djdeck/library.sqlite` aberto em `mode=ro` (nenhuma escrita possível).
Codificação DJBG v1 descodificada com o mesmo layout de `Source/BeatGrid.cpp`;
o estimador é o mesmo de `Source/TempoEstimator.cpp`.

**Prova de não-mutação:**

```
sha256 antes : 505691fbfeb6efa999959775ec1d148ea71497ccffe4fef6f62b2e7c64e7ffa3
sha256 depois: 505691fbfeb6efa999959775ec1d148ea71497ccffe4fef6f62b2e7c64e7ffa3
inalterado   : True     mtime igual: True     tamanho 1073152 -> 1073152
```

### Os três alvos do plano

| Faixa | BPM gravado (estimador antigo) | BPM recomputado dos timestamps | Referência do plano | Desvio |
|-------|--------------------------------|--------------------------------|----------------------|--------|
| Pump Up The Jam — Technotronic | 126,403324 | **124,766355** | 124,766355 | +0,000000 |
| Chemical Brothers - Out Of Control | 130,860928 | **131,945463** | 131,945463 | −0,000000 |
| Hey Boy Hey Girl — The Chemical Brothers | 126,403324 | **127,022215** | 127,022215 | +0,000000 |

### As 17 faixas da biblioteca

| # | Faixa | detectada | activa | BPM gravado | BPM recomputado | delta | gaps |
|---|-------|-----------|--------|-------------|------------------|-------|------|
| 1 | Freed From Desire — Gala | dynamic/detected | linear/userEdited | 130,860928 | 128,981269 | −1,879659 | 0 |
| 2 | It's My Life — Dr. Alban | dynamic/detected | linear/detected | 130,860928 | 128,743985 | −2,116943 | 1 |
| 3 | Oh La La La — 2 Eivissa | dynamic/detected | linear/detected | 130,860928 | 130,472601 | −0,388327 | 0 |
| 4 | More and More — Captain Hollywood Project | dynamic/detected | linear/detected | 126,403324 | 125,854740 | −0,548584 | 5 |
| 5 | Don't Fear The Reaper — Apollo 440 | dynamic/detected | linear/detected | 135,475729 | 135,049876 | −0,425852 | 2 |
| 6 | One More Time — Daft Punk | dynamic/detected | linear/userEdited | 126,403324 | 122,992893 | −3,410431 | 1 |
| 7 | You Gonna Want Me — Tiga | dynamic/detected | linear/detected | 126,403324 | 126,927214 | +0,523890 | 4 |
| 8 | Can't Stop The Rock — Apollo 440 | dynamic/detected | linear/detected | 150,319733 | 150,014369 | −0,305363 | 0 |
| 9 | Charlie's Angels 2000 — Apollo 440 | dynamic/detected | linear/userEdited | 72,599645 | 139,982754 | **+67,383108** | 5 |
| 10 | Hey Boy Hey Girl — The Chemical Brothers | dynamic/detected | dynamic/userEdited | 126,403324 | 127,022215 | +0,618891 | 1 |
| 11 | Out Of Control — The Chemical Brothers | dynamic/detected | dynamic/userEdited | 130,860928 | 131,945463 | +1,084535 | 4 |
| 12 | Pump Up The Jam — Technotronic | dynamic/detected | dynamic/userEdited | 126,403324 | 124,766355 | −1,636969 | 0 |
| 13 | Domino Dancing — Pet Shop Boys | dynamic/detected | linear/detected | 110,040485 | 110,006363 | −0,034122 | 1 |
| 14 | Never Gonna Give You Up — Rick Astley | dynamic/detected | linear/detected | 113,921055 | 113,347257 | −0,573798 | 0 |
| 15 | Bigmouth Strikes Again — The Smiths | dynamic/detected | linear/detected | 135,475729 | 135,092181 | −0,383548 | 0 |
| 16 | She Sells Sanctuary — The Cult | dynamic/detected | linear/detected | 135,475729 | 139,609062 | +4,133333 | 0 |
| 17 | Show Me (The Nest Mix) — The Cover Girls | dynamic/detected | dynamic/userEdited | 113,921055 | 114,937518 | +1,016464 | 1 |

Leitura da tabela:

- **Todas as 17 grades detectadas são `dynamic`/`detected`** — o conteúdo ML está lá; era a persistência que o deitava fora.
- **10 das 17 grades activas estão em modo `linear`** com origem `detected` — são reconstruções do caminho antigo e serão promovidas a Dynamic pelo backfill.
- **12 das 17 faixas têm |Δ| > 0,5 BPM** e 8 têm |Δ| > 1,0 BPM contra o valor gravado.
- **Faixa #9 é o caso extremo:** o valor gravado (72,599645) é exactamente metade da grade activa manual do utilizador (145,199291) e metade do que os timestamps suportam (mediana de 420 ms → 142,86 BPM; núcleo robusto → 139,98 BPM). O estimador antigo caiu na bin de meia oitava.

### Fixtures de 30 s reais (`scratch_review/*.npy`)

Duas janelas de 30 s de timestamps ML, medidas com o estimador robusto:

| Ficheiro | BPM do estimador robusto |
|----------|---------------------------|
| `final0_beats30.npy` (62 beats) | 124,7018 |
| `small0_beats30.npy` (62 beats) | 124,6766 |

São janelas curtas: a derivação sobre 30 s tem mais deriva do que a derivação sobre a faixa inteira (124,7664 sobre a faixa completa de Pump).

## 6. O que o backfill faz (e o que não faz)

**Faz**, em `LibraryDatabase::open()` (transaccional, idempotente por conteúdo):

1. Descodifica a grade detectada; se for corrompida ou não-Dynamic, a linha fica intacta.
2. Recalcula o BPM a partir dos timestamps detectados e reescreve o blob detectado.
3. Se a activa **não** for `userEdited`, passa a ser a Dynamic detectada reparada.
4. Actualiza `analysis_results.bpm`/`bpm_confidence` (a auditoria da detecção).

**Não faz, deliberadamente:**

- **Não toca em `tracks.tagged_bpm`** — é a tag do ficheiro e pode ser uma edição do utilizador. (A biblioteca lê `analysis_results.bpm` quando é > 0, por isso o valor mostrado na tabela passa a ser o corrigido.)
- **Não toca na activa `userEdited`** — preservada byte a byte, como manda o contrato de edição manual.
- **Não re-corre o ML.** A versão do analisador passou a 2, o que invalida o cache: as faixas voltam a ser analisadas na próxima passagem, e o backfill garante que a grade já está certa entretanto.

## 7. Limitações conhecidas

1. **Activas manuais herdadas do bug.** Nas faixas #10, #11 e #12 o utilizador editou a activa para o valor antigo (126,4033 / 130,8609), que vem do estimador defeituoso. O backfill preserva essa edição byte a byte — é o contrato — mas o deck continua a mostrar o BPM que o utilizador editou. Corrigir isso é uma decisão de produto (recalcular ou avisar), não uma reparação silenciosa.
2. **Faixa #9 muda de oitava** no BPM detectado (72,60 → 139,98). Os timestamps sustentam o valor alto; a activa manual (145,20) é preservada.
3. **`analysis_results.analyzer_version` continua a 1** nas linhas existentes: o backfill não reescreve a versão (a chave de cache usa a versão para invalidar, e reescrevê-la tornaria as linhas antigas reutilizáveis sem re-análise). O bump para 2 é o que força a re-análise.
4. **O `.npy` real não é lido pela suíte.** As janelas de 30 s acima foram medidas por script; a suíte C++ fixa os valores derivados das faixas inteiras em `tests/test_tempo_estimator.cpp` (intervalos codificados, não ficheiros).

## 8. Matriz de aceitação — verificada por comando

| Requisito | Verificação | Resultado |
|-----------|-------------|-----------|
| Sem BPM de centro-de-bin de histograma | `grep -rn -i 'histogram\|log2\|computeBpmConfidence' Source/` | **Só comentários** (a nota de `AnalysisVersion.h` e os comentários do backfill). Nenhum caminho de código. O `std::log2` que resta está em `Source/BpmDetector.cpp:245` — é o **prior do fallback DSP** (faixas sem batidas ML), um componente diferente e fora do âmbito do P0. |
| Sem clamp `[70,180]` no estimador | `grep -n '70\|180\|jlimit\|clamp' Source/TempoEstimator.cpp` | Só `clamp01` para confiança/ambiguidade em `[0,1]`. Nenhum clamp de BPM. |
| Detector usa o estimador robusto | `grep -n 'estimateTempo' Source/BeatThisDetector.cpp` | `Source/BeatThisDetector.cpp:477` — `estimateTempo (beatTimes, downbeatTimes)` |
| Persistência nunca deriva uma Linear | `grep -c 'makeLinearGrid' Source/LibraryDatabase.cpp` | **0** |
| BPM/missing/extra beat/gaps robustos | `[TempoEstimator]` | 66 asserções / 7 casos |
| Pump ≈ 124,766 · Out ≈ 131,945 · Hey Boy ≈ 127,022 | medição read-only | ver secção 5 |
| Dynamic detectada continua activa | `[BeatGridPersistence]`, `[Database]` | 227 / 874 asserções |
| Activa manual preservada byte a byte | `[BeatGridPersistence]`, `[Backfill]` | incluam um byte reservado alterado no blob cru |
| Reanálise sem grade não mistura BPM/grade | `[BeatGridPersistence]`, `[hotfix][M7]` | |
| Cache antigo invalidado | `[Backfill]` (caso `AnalysisVersion`) | |
| Linhas existentes reparadas idempotentemente | `[Backfill]` (caso de idempotência) | |
| Suite completa verde | Debug + Release | 131 488 / 319 casos, exit 0 nos dois |
| Build com testes OFF verde | `BuildsNoTests` | exit 0, 0 erros, 0 warnings |

## 9. Comandos de reprodução

```bash
# gates
cmake --build Builds --config Debug --target djdeck_tests -j 4
Builds/Debug/djdeck_tests.exe
Builds/Debug/djdeck_tests.exe "[Backfill]"
Builds/Debug/djdeck_tests.exe "[TempoEstimator]"

# medição read-only da biblioteca real
python3 <script de medição>   # abre %APPDATA%/djdeck/library.sqlite em mode=ro
```

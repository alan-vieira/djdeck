# Plano de Testes djdeck — confiança máxima para toda a aplicação

> **Para Hermes:** usar a skill `subagent-driven-development` para implementar este plano tarefa a tarefa. Cada fase = 1 commit, independentemente testável e reversível. Disciplina RED→GREEN já estabelecida no repo (ver `plano-de-acao-correcoes-djdeck.md`).

**Objectivo:** establecer o sistema de testes de melhor prática para o djdeck — cobrir toda a aplicação (motor de áudio, detecção BPM/tom, grade/sync, biblioteca, waveform, UI, modelos ONNX, ciclo de vida) com confiança em camadas, não com uma técnica única.

**Arquitectura:** confiança em 5 camadas complementares (determinística, golden/paridade, propriedade/fuzz, sanitizadores, snapshot/perceptivo). Cada subsistema recebe a técnica certa para a sua natureza de defeito. O plano complementa o `plano-de-acao-correcoes-djdeck.md` (que corrige defeitos); este constrói a rede que os impede e cobre o resto.

**Tech stack:** Catch2, JUCE 9, MSVC x64, ONNX Runtime 1.32, Python 3 (ferramentas de verificação), GitHub Actions (CI, fase T7).

---

## Estado de progresso

- **T1 — FEITO (2026-12-28).** Corpus de regressão BPM/grade fim-a-fim
  calibrado por medição e commitado (`tests/test_audio_corpus.cpp` +
  `tests/CorpusSignals.h`, 2 casos / 33 asserções). A deteção de **tom**
  (key) fim-a-fim ficou como extensão documentada: já tem cobertura forte
  ao nível de unidade/paridade (`test_key_cqt`, `test_key_analyzer [Model]`,
  `verify_keynet_parity.py`); o corpus fim-a-fim de key exigiria ligar o
  `KeyAnalyzer` a partir de áudio e fiabilidade em acordes sintéticos —
  avaliar com faixas reais (Q1) antes de investir.
- **T2 — FEITO (2026-12-28).** Corrigida a premissa: o MSVC **não tem UBSan**
  (`/fsanitize=undefined` é só Clang/GCC) nem TSan no Windows — T2 é o gate
  **ASan** (ver secção T2). Infra (`DJDECK_ENABLE_SANITIZERS`, default OFF;
  `/fsanitize=address` no `djdeck_tests` **+ Catch2 + tag** — medido:
  instrumentação parcial falha no link com LNK2038 `annotate_string`/
  `annotate_vector`; o link NÃO leva `/fsanitize=address` (link.exe rejeita,
  LNK4044 — o runtime vem dos directivos do cl); `/INCREMENTAL:NO` silencia o
  LNK4300). **Medido:** build `Builds_asan/` limpo (0 warnings); suite
  `~[responsive]` **CLEAN sob ASan — 406 casos / 227143 asserções, 0 relatórios
  AddressSanitizer, exit 0**; mordida provada com OOB deliberado
  (heap-buffer-overflow, exit 1) → o clean é real, não sanitizador inativo.
  `/MT`+ASan funciona (compile+link+run). Build normal inalterado (reconfigure
  com OFF → exit 0, opção OFF no cache). `tools/run_sanitizers.ps1` escrito —
  passos verificados à mão; execução end-to-end do script pendente de turno
  attended/CI (powershell bloqueado em turnos unattended). Limite (§6-Q2): DLL
  do ORT não instrumentada → internals do ORT fora; OOB do djdeck em
  `ort_bridge` (D7) coberto.
- **T3–T8 — por fazer.** T3 (fuzz) é o seguinte por ordem de valor; T4/T5
  bloqueados pelo WIP do `DeckPlayer` da outra sessão.

---

## 0. Âmbito e relação com o plano de correções

- **Isto NÃO é** o plano de correções (A1–A5, D5–D8). Esse corrigiu defeitos concretos; este plano constrói o **sistema de testes** que os previne e cobre a app inteira.
- Sobreposição intencional: a fase **T7 (CI)** integra-se com o item **4.2** do plano de correções (lá fica a propriedade do workflow; aqui ficam os pontos de integração da suite). O item **3.4 (âncora de modelos)** do plano de correções é complementar (integridade de supply chain), não de testes.
- **Lacunas de produto** da auditoria §9 que NÃO são lacunas de teste e ficam fora: *snap ao milímetro* e *divergência BPM do editor vs `analysis_results.bpm`* (ambas já registadas em `reports/auditoria-completa-2026-12-13.md` §9 como limitações conhecidas).

---

## 1. Estado actual (medido em 2026-12-28, após o commit D8 `7d4bece`)

Evidência verificada nesta sessão, não memorizada:

| Facto | Evidência |
|---|---|
| **56 ficheiros de teste** | `ls tests/test_*.cpp \| wc -l` = 56 |
| **Suite Debug ~[responsive]: 404 casos / 227.106 asserções, verde** | medido após D8 (`djdeck_tests.exe "~[responsive]"`) |
| **1 vermelho conhecido:** `responsiveSpec (Full)` (9 asserções, `test_responsive_layout.cpp:499`) | pré-existente (leva `f0b54ad`), decisão de **separação simétrica** pendente — CHANGELOG `[0.10.6]` |
| **Camada determinística forte** | `test_hotfix.cpp` (A2 EQ isolamento, M12 crossfader `0.7071`, M13 ganho), `test_deckplayer_*`, `test_deck_sync_*` |
| **Golden/paridade existem** | `tests/data/beat_this_frontend_golden.json`, `keynet_parity_golden.json`, `beat_this_model_golden.json`; `tools/verify_beat_this_onnx.py`, `verify_keynet_parity.py`, `verify_toolchain_contract.py` |
| **Guardas existem** | `test_ui_utf8.cpp` (varredura de literais), `tools/check_layout_snapshots.py`, modo `--snapshot` (boot) |
| **Modo sintético existe** | `DJDECK_TEST_FORCE_SYNTHETIC=1` |
| **Ruído semeado/determinístico existe** | `makeWhiteNoise(seed)` em `test_key_analyzer.cpp`; ruído semeado em `test_key_cqt.cpp` |
| **Time-stretch já tem qualidade objectiva** | `test_time_stretch_quality.cpp`: 4 casos (pitch imóvel ±5 Hz a 1.0/0.86; taxa 1.16±0.002; latência medida vs fórmula em 1.0 **e** 1.16) |
| **Fase×taxa PARCIALMENTE coberta** | `test_deckplayer_pitch_grid.cpp` ("o pitch não desloca a fase"), `test_deck_sync_phase_seek.cpp`, `test_sync_phase_lattice_noise.cpp`, `test_deckplayer_rate_for_draw.cpp` existem |
| **SEM sanitizadores no build** | `grep -niE "sanitize\|fsanitize"` em `CMakeLists.txt`/`cmake/*.cmake` → só o header sanitizado do ORT (não é ASan) |
| **SEM fuzz** | mesmo grep → ausente |
| **SEM ruído rosa / energia por banda** | `grep -rniE "pink\|rosa"` → ausente |
| **SEM corpus de áudio real fim-a-fim** | golden é por-feature, não corpus "faixa→BPM/tom/grade dentro de tolerância" |
| **WIP de outra sessão (NÃO tocar):** rampa EQ/filtro | `Source/DeckPlayer.{cpp,h}`, `tests/test_deckplayer_filter.cpp`, `docs/DOCUMENTACAO_LAYOUT_UI.md` |

**Conclusão do diagnóstico:** as camadas determinística e golden/paridade estão **fortes**; as camadas **sanitizadores, fuzz, corpus de regressão áudio-real, resposta em frequência do mixer e CI** estão **ausentes ou parciais**. É aí que este plano investe.

---

## 2. Estratégia: confiança em 5 camadas

Um app de DJ tem naturezas de defeito distintas; cada camada apanha uma classe diferente. "Os melhores testes" = a **combinação**:

| Camada | O que apanha | Técnica | Estado |
|---|---|---|---|
| **1. Determinística/unidade** | valores errados de controlos, matemática, estados | senois/degraus com margens apertadas (`Catch::Approx`) | ✅ forte |
| **2. Golden/paridade/regressão** | deteção errada, render divergente, cadeia toda | referências medidas fora + corpus com tolerância | 🟡 por-feature; **falta corpus fim-a-fim** (T1) |
| **3. Propriedade/fuzz** | robustez, round-trips, input malformado | invariantes + geradores semeados + parsers fuzzados | 🔴 DB tem testes, **sem fuzz** (T3, T6) |
| **4. Segurança/sanitizadores** | UAF, OOB, corrida no thread de áudio | ASan/UBSan (MSVC `/fsanitize=`) | 🔴 **ausente** (T2) |
| **5. Snapshot/perceptivo** | UI partida, qualidade de áudio | imagens + métricas de similaridade | 🟡 UI snapshot sim; **áudio quality parcial** (T8) |

**Princípio norteador (da discussão ruído rosa):** para **valores exactos** (ganho dB, ponto de -3 dB, lei do crossfader) usam-se **senois/degraus determinísticos** com margens apertadas — é o estilo do repo (M12/M13). Para **resposta largo-banda realista** (EQ/filtro a material musical) entra **ruído rosa semeado + energia por banda oitavária**, com margens mais largas (é estimativa estatística, ~1/√(BT)). Para **comportamento temporal** (rampa/tau do filtro) usa-se **step + observação temporal** — ruído em regime permanente não o revela. As três técnicas complementam-se; nenhuma substitui as outras.

---

## 3. Mapa subsistema → técnica → cobertura → lacuna

| Subsistema | Controlos/superfície | Melhor técnica | Cobertura actual (evidência) | Lacuna → fase |
|---|---|---|---|---|
| **DeckPlayer áudio** | ganho, EQ 3 bandas, filtro LP/HP bipolar, crossfade, pitch | seno step (curvas exactas) + rosa (smoke banda-larga) + step (tau rampa) | `test_hotfix` A2/M12/M13; `test_deckplayer_filter.cpp` (WIP rampa) | resposta em frequência EQ/filtro → **T5** |
| **Time-stretch / key lock** | Signalsmith, taxa, latência | métricas objectivas já existem + similaridade vs referência | `test_time_stretch_quality.cpp` (4 casos), `test_time_stretch.cpp` | artefactos/dropouts, similaridade → **T8** |
| **Sync / fase / grade** | servo de fase, watchdog, seek, latência×taxa | determinístico + lattice de ruído | `test_deck_sync*`, `test_sync_phase_lattice_noise`, `test_deckplayer_pitch_grid` | **auditar** cobertura fase×taxa≠1; estresse thread-áudio → **T4** |
| **BPM (Beat This + fallback DSP)** | detector ML, fallback, truncamento | corpus com tolerância + casos-limite | `test_beat_this_feature`, golden frontend, `verify_beat_this_onnx.py`; A5 fix truncamento | corpus fim-a-fim com tolerância → **T1** |
| **Tom (KeyAnalyzer/CQT/openkeyscan3)** | CQT, modelo, reamostragem | paridade librosa + corpus chaves + reamostragem | `test_key_cqt/resample/analyzer`, `verify_keynet_parity.py` (0.99997); D6/D7/D8 fixes | corpus chaves conhecidas → **T1** |
| **Grade de batidas** | modelo, snap, jump, persistência | determinístico + fuzz decoder | `test_beat_grid*`, `test_beat_jump_grid`, `test_beat_times_filter` | fuzz `decodeBeatGrid` → **T3** |
| **Biblioteca / DB / cache** | SQLite, cache análise, playlists, migração XML | property-based (round-trips, invariantes) + fuzz | `test_library_database` (A4/A5/M5/M7), `test_playlist_*`, `test_analysis_*` | invariantes property + fuzz manifesto → **T3, T6** |
| **Waveform / render** | mini/big, picos, escala×taxa | golden imagem + envelope vs áudio conhecido | `test_waveform*`, `test_deck_bpm_display_source` | envelope de picos vs áudio → **T1** (sub-caso) |
| **UI / layout** | componentes, responsivo Full/Compact | snapshot/parity + guardas geometria/UTF-8 | `test_responsive_layout`, `test_desktop_layout`, `test_layout_parity`, `test_ui_utf8`, `check_layout_snapshots.py` | resolver `responsiveSpec` (decisão simetria) — fora deste plano |
| **Modelos ONNX (integridade)** | validação tensor, CWD, gate, âncora | sanitizadores (OOB) + fixture malformado | D7 (validação tensor), D6 (CWD), D8 (gate); fixture `beat_this_wrong_output_shape.onnx` | gate ASan → **T2**; âncora sha → plano correções 3.4 |
| **Ciclo de vida / shutdown** | destrutor AnalysisService, drain | determinístico + sanitizador | A1 fix (`b58b589`), `[A1-shutdown]` | ASan no shutdown → **T2** |

---

## 4. Backlog priorizado (fases T1–T8)

Cada fase = **1 commit**, independentemente testável e reversível (`git revert <fase>` repõe exactamente). T1–T3 têm decomposição TDD completa (são as primeiras a executar); T4–T8 têm especificação concreta — recebem a mesma granularidade TDD quando forem a sua vez.

### T1 — Corpus de regressão de áudio fim-a-fim (P0, maior valor)

**Objectivo:** um conjunto pequeno de sinais **determinísticos** (gerados no teste, ground truth exacto) a percorrer a cadeia de detecção, afirmando BPM/tom/grade dentro de tolerância. É o teste que mais se aproxima de "testar tudo", porque apanha **interacções** que os unit tests não veem (ex.: um BPM certo mas grade errada; tom certo só numa taxa de amostragem).

**Files:**
- Criar: `tests/test_audio_corpus.cpp`
- Criar (helper partilhado de síntese): `tests/CorpusSignals.h` (extracção dos geradores já existentes em `test_key_analyzer.cpp`/`test_bpm_detector.cpp`)
- Opcional (decisão aberta §6-Q1): `tests/data/corpus_manifest.json` para faixas reais

**Abordagem (esboço não compilado — validar ao implementar):**

```cpp
// CorpusSignals.h — geradores determinísticos (sem novas dependências)
namespace corpus {
    // Clique a BPM exacto: impulso de 10 ms a cada 60/BPM segundos.
    juce::AudioBuffer<float> clicksAtBpm (double bpm, double seconds, int sampleRate);
    // AcordeKnown = senoidais das notas (já existe makeChord em test_key_analyzer.cpp).
    juce::AudioBuffer<float> chord (std::initializer_list<const char*> notes, ...);
    // Ruído/ silêncio para casos-limite (já existem makeWhiteNoise).
}
```

```cpp
// test_audio_corpus.cpp — casos típicos (esboço)
TEST_CASE ("Corpus: BPM exacto recuperado a vários tempos", "[corpus][bpm]")
{
    for (double bpm : { 60.0, 90.0, 120.0, 140.0, 174.0 })
    {
        auto buf = corpus::clicksAtBpm (bpm, 8.0, 44100);
        auto det = runBpmDetection (buf);            // cadeia real (BeatThis ou fallback)
        INFO ("bpm esperado=" << bpm << " obtido=" << det.bpm);
        REQUIRE (std::abs (det.bpm - bpm) <= 1.0);   // tolerância: confirmar (§6-Q5)
    }
}
TEST_CASE ("Corpus: tom de um acorde conhecido", "[corpus][key]") { /* C maior → 8B, etc. */ }
TEST_CASE ("Corpus: grade — primeiro downbeat e intervalo de batida", "[corpus][grid]") { /* ... */ }
TEST_CASE ("Corpus: casos-limite — silêncio, ruído, 0.5 s, 10 min", "[corpus][edge]") { /* não rebentar, erro limpo */ }
```

**Passos TDD:**
1. **RED:** escrever `test_audio_corpus.cpp` com 2–3 casos (BPM 120 clicks → 120; acorde C maior → 8B). Correr → falham (ainda não há helper/cadeia exposta) ou passam trivialmente (se a cadeia já funciona — nesse caso o RED é forçar uma tolerância impossível de propósito e recuar, ou escolher um caso que a cadeia ainda não acerta, documentando).
2. **GREEN:** extrair `CorpusSignals.h`, ligar à cadeia real (`TrackAnalysisPipeline`/`BeatThisDetector`/`KeyAnalyzer`), afinar tolerâncias contra o que a cadeia **deveria** dar (ground truth sintético é exacto).
3. **Regressão inversa:** confirmar que um BPM/tom *errado* deliberado falha (o teste não é permissivo à toa).
4. **Commit:** `test: T1 corpus de regressão de áudio (BPM/tom/grade sintéticos com tolerância)`.

**Aceitação:** `djdeck_tests.exe "[corpus]"` verde; cada caso afirma contra ground truth sintético exacto; casos-limite não rebentam. **Reversível:** sim (ficheiros novos + header novo).

---

### T2 — Gate ASan (MSVC) (P0)

> **CORREÇÃO (2026-12-28, medido no toolchain):** o título original era
> ~~"UBSan primeiro, ASan depois"~~ e o esboço CMake usava
> ~~`/fsanitize=undefined`~~. **O MSVC NÃO implementa UBSan**
> (`/fsanitize=undefined` é só Clang/GCC) nem TSan no Windows. O único
> sanitizador disponível no toolchain do projeto (MSVC 14.44 / VS 2022) é o
> **ASan** (`/fsanitize=address`, VS 2019 16.9+) — e é justamente o que apanha
> as classes que importam aqui (OOB do D7, UAF do A1). Logo T2 = **gate ASan**;
> UBSan/TSan ficam fora (exigiriam `clang-cl`, troca de todo o build — não vale).
> Runtime confirmado presente: `clang_rt.asan_dynamic-x86_64.dll` em
> `VC/Tools/MSVC/14.44.35207/bin/Hostx64/x64/`. **Leitura:** toda a referência a
> "UBSan" ao longo deste plano (T3, CI, tabelas) lê-se **ASan**.

**Objectivo:** correr a suite sob ASan para apanhar UAF/OOB que hoje passam
silenciosos (o D7 reproduziu OOB **sem** sanitizer; o A1 foi uma classe UAF).

**Files:**
- Modificar: `CMakeLists.txt` (opção `DJDECK_ENABLE_SANITIZERS`, default OFF;
  `/fsanitize=address` no `djdeck_tests`) — **feito**
- Criar: `tools/run_sanitizers.ps1` — build dedicado (`Builds_asan/`) + runtime
  ASan + correr suite
- Criar: `.github/workflows/` job (integrar em T7)

**Abordagem (CMake — aplicado):**

```cmake
option (DJDECK_ENABLE_SANITIZERS "Compilar djdeck_tests com o ASan do MSVC (/fsanitize=address)" OFF)
if (DJDECK_ENABLE_SANITIZERS AND MSVC)
    # Só ASan: o MSVC não tem UBSan/TSan (correção acima). Só o djdeck_tests é
    # instrumentado; JUCE/ORT/SQLite/TagLib são targets separados e compilam SEM
    # o flag — mas o ASan intercepta o allocator global do processo, por isso o
    # OOB/UAF do código djdeck em buffers deles é apanhado. Limitação (§6-Q2):
    # bugs INTERNOS do ORT/JUCE não são cobertos (não instrumentados).
    target_compile_options (djdeck_tests PRIVATE /fsanitize=address)
    target_link_options     (djdeck_tests PRIVATE /fsanitize=address)
endif()
```

**Passos:**
1. **Medir primeiro (infra):** activar o ASan num **directório de build dedicado**
   (`Builds_asan/`, nunca sobre o `Builds/` actual; reusar `_deps` via
   `FETCHCONTENT_BASE_DIR` para não re-descarregar), compilar `djdeck_tests`,
   correr a suite. Registar o que aparece (falsos positivos do JUCE/ORT são
   esperados e documentam-se, não se "consertam" no produto). **Questão a medir:**
   o projeto usa runtime estático `/MT`; o ASan do MSVC prefere `/MD` — se o
   `/MT` bloquear o ASan, o erro de build é específico e troca-se o runtime do
   build sanitizador para `/MD` (build de diagnóstico, não de shipping).
2. **Decidir o gate:** ASan verde (ou com falsos positivos justificados) → vira
   gate. Se o JUCE/ORT rebentarem, fica como build diagnóstico opcional, não
   gate bloqueante.
3. **Script + doc:** `tools/run_sanitizers.ps1` reproduz o build; nota no
   CHANGELOG/ROADMAP.
4. **Commit:** `build: T2 gate ASan para a suite (MSVC não tem UBSan)`.

**Aceitação:** `tools/run_sanitizers.ps1` compila e corre a suite sob ASan com
exit 0 (ou falsos positivos documentados e filtrados). **Reversível:** sim
(opção OFF por defeito → build normal inalterado).

**Risco principal:** MSVC ASan + JUCE podem dar falsos positivos no allocator;
mitigação: documentar + `ASAN_OPTIONS`/supressões, e manter ASan como
diagnóstico se bloquear. **Segundo risco:** `/MT` vs `/MD` (mede-se no passo 1).

---

### T3 — Fuzz determinístico dos parsers (P1)

**Objectivo:** robustez dos parsers que leem input externo/gravado: `decodeBeatGrid` (BLOB), manifesto JSON (Beat This/KeyNet), headers WAV. Sem libFuzzer (não corre em MSVC) → **fuzz determinístico in-process** com gerador semeado (o repo já usa LCG semeado).

**Files:**
- Criar: `tests/test_parser_fuzz.cpp`
- (Reutiliza o gerador LCG de `test_key_analyzer.cpp`/`test_bpm_detector.cpp`)

**Abordagem (esboço):**

```cpp
TEST_CASE ("Fuzz: decodeBeatGrid tolera BLOBs malformados sem crash/UB", "[fuzz][grid]")
{
    unsigned int seed = 20261228;                 // semente fixa → reprodutível
    for (int i = 0; i < 5000; ++i)
    {
        auto blob = mutateSeeded (seed, i);       // flip de bytes / truncamento / blob aleatório
        BeatGrid g;
        // Contrato: ou decodifica válido, ou devolve inválido — NUNCA rebenta/UB.
        (void) decodeBeatGrid (blob, g);          // + sob UBSan (T2) o UB fica visível
        CHECK (isSaneOrInvalid (g));              // invariante: beatsmonótonos, bpm finito >0
    }
}
// Análogo para: parse do manifesto JSON (bytes aleatórios/truncados), header WAV.
```

**Passos TDD:**
1. **RED:** escrever o fuzz loop; correr **sob UBSan (T2)** — inputs malformados que hoje causam UB (leitura fora do limite, shift inválido) falham aqui. (Sem T2, o fuzz pode "passar" ao silenciar UB — por isso T3 depende de T2 para ter mordida.)
2. **GREEN:** cada falha do fuzz é um bug real → correção mínima no parser (guarda de limites), igual à disciplina dos achados.
3. **Commit por cada bug encontrado** (`fix: fuzz — guarda X em decodeBeatGrid`) + 1 commit dainfra (`test: T3 fuzz determinístico dos parsers`).

**Aceitação:** `djdeck_tests.exe "[fuzz]"` verde sob UBSan; semente fixa → reprodutível. **Reversível:** sim.

---

### T4 — Fase×taxa + estresse do thread de áudio (P1)

**Objectivo:** fechar a lacuna da auditoria §9 ("teste da fase com taxa ≠ 1") **depois de auditar** o que já existe, e adicionar estresse de concorrência GUI-write/áudio-read.

**Files:**
- Auditar: `test_deckplayer_pitch_grid.cpp`, `test_deck_sync_phase_seek.cpp`, `test_sync_phase_lattice_noise.cpp`, `test_deckplayer_rate_for_draw.cpp`
- Criar/extender: `tests/test_sync_phase_rate.cpp` (ou estender os existentes)
- Criar: `tests/test_audio_thread_stress.cpp`

**Passos:**
1. **Auditoria de cobertura (primeiro, leitura):** mapear o que cada teste já afirma sobre fase em taxa≠1. A auditoria §9 disse "aritmética pronta, sem teste na v0.9.0" — mas entretanto surgiram `test_deckplayer_rate_for_draw` e afins. **Confirmar com grep/leitura antes de escrever** (a skill proíbe facts de memória).
2. **RED (lacuna real):** se fase-em-playback a 1.16x (servo/latência a descontar a taxa **actual** do motor — fix da v0.8.0) não tem teste directo, escrever: deck a 1.16x, correr blocos de áudio, aferir que a fase/latência continua dentro da banda (o fix "recuava 635 samples = 2,9% de batida" não regressa).
3. **Estresse:** GUI escreve controlos (ganho/pitch/EQ) em loop enquanto blocos de áudio correm; assert sem crash/UB (corre sob T2/ASan). **Coordenar com o WIP do DeckPlayer** (§6-Q4) — não editar `DeckPlayer.{cpp,h}` enquanto a outra sessão lá trabalha.
4. **Commit:** `test: T4 fase×taxa + estresse thread-áudio`.

**Aceitação:** novo teste RED→GREEN para a lacuna confirmada; estresse verde sob ASan. **Reversível:** sim. **Bloqueio parcial:** a parte DeckPlayer espera o WIP (T5 também).

---

### T5 — Resposta em frequência do mixer (EQ/filtro/crossfader/gain) (P1)

**Objectivo:** aplicar a tríade da discussão ruído rosa: **seno step** (curvas exactas de EQ/filtro), **ruído rosa semeado** (smoke de energia por banda oitavária), **step** (tau da rampa do filtro).

**Files:**
- Criar: `tests/test_mixer_frequency_response.cpp`
- Criar (helper): gerador de ruído rosa semeado (Voss-McCartney ou branco filtrado) em `tests/`
- Coordenar com: `tests/test_deckplayer_filter.cpp` (WIP da outra sessão — **não colidir**)

**Abordagem:**
- **EQ por banda:** seno na frequência central de cada banda (grave/médio/agudo) → ganho exacto em dB com a banda a ±X dB; margens apertadas (`Catch::Approx`, estilo M13).
- **Filtro LP/HP:** sweep de senos (ou rosa + energia por banda) → ponto de -3 dB e atenuação de paragem; margens apertadas para o ponto de corte.
- **Rampa do filtro (tau):** step no cutoff + observação da aproximação exponencial no tempo (o que o WIP `test_deckplayer_filter.cpp` já começa a fazer — alinhar, não duplicar).
- **Ruído rosa (smoke):** energia por banda oitavária antes/depois de cada controlo, margens **largas** (é estimativa estatística ~1/√(BT)); documentar no teste porque é estatístico.
- **Crossfader/gain:** já cobertos por M12/M13 (valores exactos) — T5 só confirma que não regressam.

**Passos TDD:** RED (curva errada/ausente) → GREEN (medição exacta por seno) → smoke rosa → commit `test: T5 resposta em frequência EQ/filtro + rosa por banda`.

**Aceitação:** curvas de EQ/filtro afirmadas com margens apertadas contra valores esperados; rosa dá smoke banda-larga; rampa alinhada com o WIP. **Reversível:** sim. **Bloqueio:** depende do WIP DeckPlayer (§6-Q4).

---

### T6 — Property-based para DB/cache (P2)

**Objectivo:** invariantes de round-trip e coerência de cache para lá dos casos pontuais já corrigidos (A4/A5/M5/M7).

**Files:**
- Criar/extender: `tests/test_library_properties.cpp`

**Invariantes a afirmar (geradores semeados de faixas/ops):**
- upsert→load round-trip preserva todos os campos (título, artista, BPM tag, hash).
- chave de cache: mesmo ficheiro (mesmo tamanho/mtime/hash) → reutiliza; ficheiro alterado (hash novo) → **não** reutiliza linha mista (invariante do A4, agora property).
- truncamento (A5): prefixo nunca chega a `done`.
- playlists: adicionar/remover/reordenar → ordem persistida estável (M8).
- migração XML → SQLite idempotente.

**Passos:** gerador semeado de N faixas + sequência de ops → assert invariantes após cada op. RED (invariante violada por um gerador adversarial) → GREEN. Commit `test: T6 invariantes property DB/cache`.

**Aceitação:** verde com semente fixa; cada invariante tem pelo menos um gerador que a punte. **Reversível:** sim.

---

### T7 — CI (integra com correções 4.2) (P1)

**Objectivo:** automatizar todos os gates noutro host (senão "verde" só vale na máquina local). **Propriedade do workflow fica no item 4.2 do plano de correções**; T7 define os **pontos de integração da suite de testes**.

**Jobs (windows-latest + MSVC):**
1. configure + build app+suíte Debug/Release.
2. suite completa + filtros isolados (`[utf8]`, `[KeyAnalyzer][Model]` — agora **executa** após D8) + modo sintético.
3. `verify_toolchain_contract.py` + regeneração codegen com `git diff --exit-code`.
4. **UBSan (T2)** — gate de sanitizadores.
5. boot `--snapshot` (janela renderiza, exit 0).

**Files:** `.github/workflows/ci.yml` (coordenar com 4.2 — um só workflow, não dois).

**Aceitação:** PR corre todos os jobs verdes em host limpo. **Reversível:** sim (remove o workflow). **Depende:** T2.

---

### T8 — Qualidade do time-stretch: métricas + golden (P2)

**Objectivo:** estender `test_time_stretch_quality.cpp` (já tem pitch imóvel ±5 Hz, taxa 1.16±0.002, latência×taxa) com métricas de artefactos e similaridade vs referência.

**Files:**
- Estender: `tests/test_time_stretch_quality.cpp`

**Extensões (após auditar o que já lá está — 4 casos confirmados):**
- **Similaridade vs seco:** correlação espectral / SNR entre entrada e saída a várias taxas (1.0, 0.86, 1.16) — detecta "soa diferente" além de "pitch certo".
- **Dropouts/artefactos:** energia mínima por janela (silgos inesperados), especialmente em key-lock on/off.
- **Golden perceptivo (opcional):** hash/métrica de uma saída de referência commitada.

**Passos:** auditar existente → RED (métrica de artefacto falha num caso adversarial) → GREEN → commit `test: T8 métricas de artefacto time-stretch`.

**Aceitação:** métricas objectivas added, verdes; sem regressão nos 4 casos existentes. **Reversível:** sim.

---

## 5. Gates por camada (comandos exactos)

```bat
:: Camada 1 — determinística (sempre)
cmake --build Builds --config Debug --target djdeck_tests
Builds\djdeck_artefacts\Debug\djdeck_tests.exe "~[responsive]"   :: 404 casos verdes (1 vermelho conhecido fora)

:: Camada 2 — golden/paridade
python tools\verify_toolchain_contract.py
python tools\verify_beat_this_onnx.py        :: se o modelo estiver presente
python tools\verify_keynet_parity.py         :: paridade librosa
Builds\djdeck_artefacts\Debug\djdeck_tests.exe "[corpus]"        :: T1 (quando existir)

:: Camada 3 — propriedade/fuzz
Builds\djdeck_artefacts\Debug\djdeck_tests.exe "[fuzz]"          :: T3 (sob UBSan)
Builds\djdeck_artefacts\Debug\djdeck_tests.exe "[library][prop]" :: T6

:: Camada 4 — sanitizadores (T2, build dedicado Builds_ubsan/)
tools\run_sanitizers.ps1                     :: UBSan gate + ASan diagnóstico

:: Camada 5 — snapshot/perceptivo
Builds\djdeck_artefacts\Release\djdeck.exe --snapshot C:\...\snap.png --snapshot-size 1440x900
python tools\check_layout_snapshots.py
Builds\djdeck_artefacts\Debug\djdeck_tests.exe "[time][stretch][quality]"  :: T8

:: Filtros isolados problemáticos (já no plano de correções §8)
Builds\djdeck_artefacts\Debug\djdeck_tests.exe "[KeyAnalyzer][Model]"  :: EXECUTA (D8 corrigido)
Builds\djdeck_artefacts\Debug\djdeck_tests.exe "[utf8]"

:: Modo sintético (sem hardware/modelos)
set DJDECK_TEST_FORCE_SYNTHETIC=1
Builds\djdeck_artefacts\Debug\djdeck_tests.exe
```

**Critério de pronto por fase:** teste RED registrado → correção/implementação → GREEN → suite completa verde → zero warnings (política do repo, por leva) → commit com referência à fase (T1/T2/…) e entrada no CHANGELOG.

---

## 6. Riscos, trade-offs e questões abertas

| # | Questão | Opções / mitigação |
|---|---|---|
| **Q1** | **Corpus real vs sintético (T1).** O plano assume **sintético determinístico** (ground truth exacto, reprodutível, sem binários no repo). Faixas reais dariam realismo mas exigem ground truth manual ou confiança na análise actual (golden de regressão, não de verdade absoluta). | Decidir: (a) só sintético agora; (b) sintético + as 17 faixas da biblioteca como golden de regressão; (c) usuário fornece faixas com BPM/tom conhecidos. **Recomendo (a)→(b).** |
| **Q2** | **ASan no MSVC com ORT pré-feito (T2).** A DLL do ONNX Runtime **não é instrumentada** → ASan cobre só o código djdeck (suficiente para apanhar OOB nas cópias de `ort_bridge`, classe D7, mas não internals do ORT). | Aceitar cobertura "código djdeck"; UBSan primeiro (menos falsos positivos); ASan como diagnóstico se o JUCE rebentar. Documentar a limitação. |
| **Q3** | **Fuzz sem libFuzzer (T3).** libFuzzer/AFL++ exigem toolchain separada (Clang/WSL). | Fuzz **determinístico in-process** (LCG semeado, como o repo já faz) + T2/UBSan dá a mordida de memória. Sem dependive externa. |
| **Q4** | **WIP da outra sessão (T4/T5).** `DeckPlayer.{cpp,h}` + `test_deckplayer_filter.cpp` têm trabalho não commitado (rampa EQ/filtro). T4 (estresse) e T5 (resposta em frequência) tocam essa área. | **Não editar DeckPlayer até a outra sessão terminar** (decisão do utilizador já tomada para o plano de correções). T1/T2/T3/T6/T7/T8 **não** tocam DeckPlayer → podem avançar já. T4/T5 ficam bloqueados até liberação. |
| **Q5** | **Tolerâncias do corpus (T1).** BPM ±? tom ±? grade ±? | Proposta inicial: BPM ±1.0 (cliques exactos), tom = classe exata (acordes sintéticos), grade: downbeat ±1 frame, intervalo de batida ±0.5%. Confirmar contra o que a cadeia realmente dá antes de fixar (medir, não supor). |
| **Q6** | **`responsiveSpec (Full)` vermelho.** Não é lacuna de teste — é decisão de produto (separação simétrica dos decks) pendente. | Fora deste plano; registado no CHANGELOG `[0.10.6]`. Quando resolvido, o gate volta a verde. |
| **Q7** | **Ordem das fases.** T1/T2/T3/T6/T7/T8 não dependem do WIP; T4/T5 dependem. | Executar primeiro as desbloqueadas (T1→T2→T3→T6→T7→T8), T4/T5 quando o DeckPlayer liberar. |

---

## 7. Tabela de fases

| Fase | Entregável | Depende de | Reversível isoladamente? |
|---|---|---|---|
| **T1** | Corpus de regressão áudio (BPM/tom/grade/edge, sintético) | nada (Q1 só afina) | sim |
| **T2** | Gate UBSan + build ASan diagnóstico | nada | sim (opção OFF) |
| **T3** | Fuzz determinístico dos parsers | T2 (mordida de memória) | sim |
| **T4** | Fase×taxa + estresse thread-áudio | auditoria cobertura; **WIP DeckPlayer** | sim |
| **T5** | Resposta em frequência EQ/filtro + rosa | **WIP DeckPlayer** (alinhar rampa) | sim |
| **T6** | Invariantes property DB/cache | nada | sim |
| **T7** | CI (integra correções 4.2) | T2 | sim |
| **T8** | Métricas de artefacto time-stretch | auditar existentes | sim |

**Sequência recomendada (desbloqueadas primeiro):** T1 → T2 → T3 → T6 → T7 → T8; depois T4/T5 quando o DeckPlayer liberar.

---

## 8. Handoff de execução

Plano guardado. Para executar: **subagent-driven-development** — um subagent novo por tarefa, com revisão de conformidade-spec e depois de qualidade de código. Mas atenção às regras do repo que valem para qualquer execução:

1. **Nunca** editar `Source/DeckPlayer.{cpp,h}`, `tests/test_deckplayer_filter.cpp`, `docs/DOCUMENTACAO_LAYOUT_UI.md` (WIP da outra sessão) — T4/T5 ficam bloqueados até liberação explícita.
2. Disciplina **RED→GREEN** por fase; commits por fase com referência T#; CHANGELOG `[0.10.6]`.
3. **Zero warnings** por leva (medir por target — builds obsoletos escondem avisos).
4. Gates no host **Windows/MSVC** (único suportado pelo build); nada se marca concluído sem gate verde.
5. Cada fase termina com a suite completa verde (`~[responsive]` + o filtro da fase) e `git diff --check` limpo.

**Fim do plano.**
# SYNC contínuo + alinhamento de fase — Plano de Implementação

> **Para agentes executores:** SUB-SKILL OBRIGATÓRIA: `djdeck-feature-development`.
> Os passos usam checkbox (`- [ ]`) para acompanhamento.

**Goal:** o SYNC passa a seguir o mestre **continuamente** e a entrar **na fase** das batidas,
por deriva (sem salto de áudio).

**Architecture:** a matemática nova é uma função pura em `DeckSyncController`
(`phaseCorrectionRatio`), sem JUCE nem áudio. A aplicação vive em `MainComponent`: o botão
SYNC passa a marcar o escravo na máquina de estado do MASTER (`DeckMasterState`), que já
aplica a razão em key lock; a razão + a correcção de fase são recalculadas no
`timerCallback()` (30 Hz).

**Tech Stack:** C++17, JUCE 9.0.5, Catch2 v3.5.2, CMake/FetchContent, Windows x64/MSVC `/MT`.

**Spec:** `docs/superpowers/specs/2026-12-04-sync-continuo-fase-design.md` — lê este documento
antes; o plano argumenta a partir da spec.

---

## Restrições globais

- Uma etapa = um commit, reversível isoladamente; o teste RED escreve-se **antes** do GREEN.
- A matemática nova (B1) isola-se da *plumbing* (B2/B3) — nunca misturadas no mesmo commit.
- O `alignPhaseSeconds` **já existe** (não o reescrever).
- Literal não-ASCII com acento num `.cpp` novo → `u8"..."` + `juce::String::fromUTF8` (a
  guarda `tests/test_ui_utf8.cpp` apanha-o no build seguinte).
- Nenhuma alocação nem I/O no callback de áudio: a correcção corre na message thread.
- Gates em foreground, com timeout ≥ 600 s; nada de script de gates em background.

---

# Etapa B1 — `phaseCorrectionRatio` (matemática pura)  ✅ FEITA (05bd6de)

**Files:**
- Modify: `Source/DeckSyncController.h`, `Source/DeckSyncController.cpp`
- Modify: `tests/test_deck_sync_controller.cpp`

**Interfaces:**
- Consumes: nada.
- Produces:
  ```cpp
  // Correcção de fase por DERIVA. offsetSeconds = (escravo − mestre) já reduzida
  // a ±meia batida. Devolve a velocidade relativa a somar à razão para entrar na
  // fase em catchUpBeats batidas do mestre; 0.0 na banda morta, saturada em ±maxRatio.
  static double phaseCorrectionRatio (double offsetSeconds, double masterBpm,
                                      double catchUpBeats, double maxRatio);
  ```

- [x] **Step 1: Escrever o teste RED** ✅ (5 casos; dois vieram com o sinal ao contrário na expectativa — o RED apanhou-os)

A cobrir, com os DOIS lados de cada limite fixados (a regra do repositório: três casos por
limite — dentro, fora, exactamente no limite):

| Caso | O que fixa |
|---|---|
| sinal | escravo **adiantado** (`offset > 0`) → correcção negativa (abrandar); escravo atrasado → positiva |
| dentro da banda morta | `|offset|` abaixo de `deadbandSegundos` → **0.0**, sem mexer no que está alinhado |
| exactamente no limite da banda morta | valor pedido, não truncado |
| saturação | offset que pede mais que `maxRatio` → saturado em `maxRatio` (e o simétrico em `−maxRatio`) |
| catch-up | a fórmula: `offset / (catchUpBeats × beatSeconds)` dentro dos limites |
| degenerate | `masterBpm <= 0` → 0.0 |
| consistência | `−offset` dá exactamente `−correccao` |

```cpp
TEST_CASE ("DeckSyncController: escravo adiantado abranda, atrasado acelera",
           "[SyncMath]")
{
    // 120 BPM: batida = 0,5 s. offset +0,5 s = meia batida adiantado.
    const auto adiantado = DeckSyncController::phaseCorrectionRatio (+0.5, 120.0, 8.0, 0.02);
    const auto atrasado  = DeckSyncController::phaseCorrectionRatio (-0.5, 120.0, 8.0, 0.02);
    REQUIRE (adiantado < 0.0);
    REQUIRE (atrasado > 0.0);
    REQUIRE (atrasado == Approx (-adiantado));
}
```

- [ ] **Step 2: Implementar o mínimo para passar** — a fórmula da spec, com a banda morta e a
      saturação; constantes de deadband e de catch-up **parâmetros**, não mágicas dentro da
      função.

- [ ] **Step 3: Correr o teste e confirmar o GREEN** — `./Builds/Debug/djdeck_tests.exe '[SyncMath]'`

- [ ] **Step 4: Gate da etapa** — suite completa em Debug, zero falhas, zero avisos.

- [ ] **Step 5: Commit** — `feat: correcção de fase do sync por deriva (phaseCorrectionRatio)`

---

# Etapa B2 — um caminho só (o SYNC usa a máquina de estado do MASTER)  ✅ FEITA (95f2dde)

**Files:**
- Modify: `Source/MainComponent.cpp` (`wireSync`)
- Modify: `tests/test_deck_sync_wiring.cpp` (ou onde hoje se prova a ligação do SYNC)

**Interfaces:**
- Consumes: `DeckMasterState` (M1), `applyMasterState()`.
- Produces: o botão SYNC passa a marcar o escravo; deixa de existir o caminho `setPitchPercent`.

- [x] **Step 1: Escrever o teste RED** ✅ — provar que ligar o SYNC põe o deck escravo na
      máquina de estado do MASTER (`masterState.getMasterDeck()` passa a ser o **outro**
      deck) e que o escravo fica em **key lock**. Prov também que `setPitchPercent` **não** é
      chamado: é o bug que esta etapa fecha (o slider a truncar a ±16% em silêncio e a faixa
      desafinada).

- [ ] **Step 2: Implementar** — `onSyncToggled` marca o escravo (`masterState.setMaster`) e
      chama `applyMasterState()`; remover o ramo `setPitchPercent`.

- [ ] **Step 3: GREEN** — o teste do SYNC + os de `DeckMasterState` passam.

- [ ] **Step 4: Gate da etapa** — suite completa em Debug.

- [ ] **Step 5: Commit** — `fix: o botao SYNC segue a maquina de estado do MASTER (fim do one-shot de ±16%)`

---

# Etapa B3 — contínuo + fase no `timerCallback`  ⚠️ FEITA (04249e8), CORRIGIDA na v0.7.12 (ver B3')

# Etapa B3' — C1: a razão por evento, a fase por seek, fora a deriva  ✅ FEITA (v0.7.12)

Reportado pelo utilizador depois da v0.7.11: "o sync está a recalcular em
relação ao master toda a hora, quando deveria apenas setar o mesmo número de
BPM". A captura de ecrã (mestre a 128.48, escravo a 125.95) fechou o
diagnóstico pela aritmética.

**O que mudou:**

- `DeckSyncController::syncRatioFor` volta a receber 3 argumentos (a razão é
  só a razão); `phaseCorrectionRatio` e as suas constantes foram removidos.
- `DeckSyncController::phaseAlignedPosition` (novo): a posição audível a que o
  escravo vai — o inverso do deslocamento do `alignPhaseSeconds`.
- `MainComponent::applySyncToSlave` aplica a razão e memoriza o par de BPM
  aplicado; `MainComponent::alignPhaseWithMaster` faz o seek único, e só com os
  dois a tocar.
- O `timerCallback` aplica a razão só quando o par muda (evento, não quadro).
- Os cliques de SYNC e MASTER chamam `alignPhaseWithMaster`.

**A lição:** uma correcção de velocidade não fecha um erro de posição. Os dois
motores têm latências diferentes e a diferença aparece sempre no erro — por
isso a deriva saturada afastava em vez de aproximar. Fica no ROADMAP.

**Files:**
- Modify: `Source/MainComponent.cpp` (`timerCallback`)
- Modify: `tests/` (o caso que fecha o contínuo e a fase)

**Interfaces:**
- Consumes: `phaseCorrectionRatio` (B1), `matchBpm`, `alignPhaseSeconds`.
- Produces: a razão recalculada a cada quadro; a fase fechada por deriva.

- [x] **Step 1: Escrever o teste RED** ✅ — dois factos, cada um com o seu caso:
      1. **Contínuo:** mudar o BPM do mestre *sem* novo clique reflecte-se na razão do escravo
         no quadro seguinte.
      2. **Fase:** o escravo desalinhado recebe uma razão diferente da do `matchBpm`, do lado
        que o aproxima do mestre; alinhado, recebe exactamente a do `matchBpm`.
      3. **Parado:** com o escravo parado, a correcção de fase é zero (D5).

- [ ] **Step 2: Implementar** — extrair de `applyMasterState()` a aplicação por deck escravo e
      chamá-la também do `timerCallback()`; a fase só com os dois a tocar.

- [ ] **Step 3: GREEN** — os três casos + a suite completa em Debug.

- [ ] **Step 4: Gate da etapa** — suite completa em Debug **e** Release, com sintético, zero
      avisos, tests OFF, `git diff --check` limpo.

- [ ] **Step 5: Commit** — `feat: SYNC continuo com alinhamento de fase por deriva`

---

# Etapa D — o escravo não deriva do mestre  ✅ FEITA (v0.7.14)

A captura do utilizador (mestre 130,86 / escravo 130,60 com pitch −0,20%)
fechou o diagnóstico: 0,2% de erro de tempo = 0,119 s por minuto = 1 batida
numa faixa de 4 minutos. Três defeitos: o timer re-activava o slider de pitch
do escravo 30×/s; a razão era escrita uma vez (a compensação do trim era uma
fotografia); e o pitch do jog era aplicado duas vezes.

**Fica para depois:** o servo de fase contínuo do Mixxx (`calcSyncAdjustment`),
para recuperar a fase depois de um seek sem um salto audível — no djdeck a
fase alinha-se com um seek único e, com os BPMs iguais, o erro é constante.

# Etapa C1/C2/C3 — correcção da fase e snap da grade  ✅ FEITA (v0.7.13)

Reportado pelo utilizador: "o sync está a recalcular em relação ao master toda a
hora" (v0.7.12) e, depois, "alinhei os beats e as grades não permaneceram
alinhadas" (v0.7.13).

**C2 — a fase mede-se pelo primeiro pico da grade.** Medido em 17 faixas reais
(decodificando a grade DJBG e os picos "jatm"): a âncora vai de 0,045 s a 4,5 s
e só 1 está em 0. `beatGridAnchorSeconds` + `alignPhaseToGrid` medem o erro na
fase das BATIDAS; a limitação que o ROADMAP registava fica resolvida.

**C3 — snap da grade ao envelope.** `snapGridToEnvelope` (mediana das
diferenças, ataque ou pico) + `buildEnvelopeFromPeaks` (o envelope derivado dos
pares min/max do "jatm") + os botões `Ataque`/`Pico` no editor de grade. A
proposta (do Qwen) revista: os picos NÃO são um envelope e o nível 1024 (23,2 ms
por ponto) não dá milissegundos.

**Fica para depois:** o arrasto/fino na MINI waveform (não na big: a faixa
inteira não tem resolução) e um nível de picos mais fino (256) se se quiser snap
ao milímetro.

# Etapa B4 — Documentação e release  ✅ FEITA (v0.7.12)

**Files:**
- Modify: `CHANGELOG.md`, `README.md`, `docs/ROADMAP.md`, `docs/DOCUMENTACAO_LAYOUT_UI.md`
- Modify: `reports/auditoria-2026-11-30.md` (a tabela "ainda em aberto" e nova secção)
- Modify: `CMakeLists.txt` (`project(djdeck VERSION 0.7.11)`), `Source/Main.cpp`
  (`versionString = "0.7.11"`, `versionNumber = 711`) — **os dois, juntos**.

- [ ] **Step 1: CHANGELOG** — o que muda, as cinco decisões ASSINALADAS, o que fica **fora**
      (marcador de downbeat), os gates com os números reais.
- [ ] **Step 2: README, ROADMAP e a tabela de funcionalidades ausentes do relatório** — o item
      "Sync contínuo + alinhamento de fase" passa a entregue; a sinopse do SYNC muda.
- [ ] **Step 3: Tag, GitHub Release, e ler o estado remoto de volta.**
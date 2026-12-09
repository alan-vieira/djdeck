# Auditoria — subsistema de BPM (djdeck) vs. rekordbox 6.6.8

**Origem:** subagente de auditoria (folha), verificado contra a árvore actual.
**Âmbito:** o que falta **PORTAR** do mecanismo de detecção de BPM do rekordbox
6.6.8 para o djdeck.
**Regra de evidência:** um relatório de subagente é uma alegação. Cada item
abaixo traz `file:line` para confirmação directa na árvore.

---

## 1. Estado actual

O BPM do produto vem, quando o modelo Beat This está pronto, de
`BeatThisDetector::detect` → `estimateTempo` sobre os **timestamps ML**
(`Source/BeatThisDetector.cpp:477`, núcleo em `Source/TempoEstimator.cpp:29`), e
a grade Dynamic é construída a partir desses mesmos timestamps
(`Source/TrackAnalysisPipeline.cpp:56-90`, usado em `:271-296`). Se o ML falhar
ou o modelo não estiver pronto, cai em DSP sobre **apenas os primeiros 30 s**
(`Source/TrackAnalysisPipeline.cpp:181-183, 238-243, 299-321`), que entrega BPM
mas **nenhuma grade**.

A análise é 100% manual — o único call-site de `submit` é
`Source/PlaylistComponent.cpp:893` — e **"Verificar novamente" é *no-op* por
cache**: `AnalysisService::runJobFor` devolve o resultado persistido antes de
correr o detector (`Source/AnalysisService.cpp:195-207`), sem qualquer flag de
força.

O claim do v0.7.15 (sem clamp de oitava) é **verdadeiro para o caminho ML** —
`TempoEstimator.cpp:29-112` usa mediana→tolerância→núcleo→média, sem histograma
e sem clamp [70,180] (o `computeBpmConfidence` com log2-bin de largura 0.05 e
alias [70,180] foi apagado no `74e46f0`) — mas **o fallback DSP continua com o
prior de 120 BPM e o viés para o pico mais rápido**
(`Source/BpmDetector.cpp:52-58, 334-345`), e não há correcção de oitava em
nenhum dos dois caminhos.

---

## 2. Mecanismo do rekordbox aplicável (com os números)

- **Três detectores distintos**, não um:
  - `AutoBPMDetectorUnit` + `AutoBPMManager` (análise a pedido / re-análise por
    deck, publica em `onAutoBpmCalculatedTask` / `onJudgedPeak` /
    `setPeakInformationTask`, alimenta samplers e FX send/return);
  - `TapBPMDetector` (tap manual; `Listener@TapBPMDetector` / `@TapBPMValue`);
  - `BaseTempoRatioDetect` (ratio de tempo **durante o playback**).

- **`AutoBPMDetectorUnit::0x1794000`**:
  - sample rate por omissão **44100** (`0xAC44`);
  - buffer/FFT por omissão **512** (`0x200`);
  - hop = `sr × 8.333333333333333e-05` = **sr/12000** (8,33 ms a 44,1 kHz);
  - limiar = `sr × 0.010666666666666666` = **sr/93,75** (**470,4** a 44,1 kHz);
  - janela de pico longa **1,7 s**, média **0,32 s**;
  - processa **3 canais** em ciclo **1→2** (nunca 0); buffer duplo (`iVar10 * 2`).

- **`0x17932b0` (limiar adaptativo do onset)**: decaimento `0.9943347`; piso
  `0.003162278` (= `10^-2,5`, −25 dB); limiar **0,65** no canal 0 e **0,75** nos
  outros, aplicado ao **pico corrente decaído**; saturador `0xffff`; frame de
  16 bytes. Ou seja: o detector de onsets tem **limiar adaptativo por pico**,
  não um limiar global.

- **Não é uma FFT**: é onsets + classificação de picos (`AXHMM`) com
  `onJudgedPeak`.

- **Pipeline (`CBeatAnalyzeThread` / `0x12e2100`)**: 44100 e 48000 passam
  directos; múltiplo de 8000 → **48000**; qualquer outro → **44100**; bloco de
  análise **12000 amostras**; 4 fases (A/B/C/D, uma por filtro em `0x1793a10`);
  **3 temporizadores** numerados; duração mínima `param_5 >= 400`; progresso a
  100% ou **a cada 20 s**; modos `Dynamic`/`Normal`; saída `.EXT`; aceita
  `aif;aiff;wav;flac;fla`.

- **Rede BPM/grade (`vd_param.pb`, TF)**: 180 fps, janela **360**, **4 frames
  consecutivos** empilhados, acumulação 180 frames/s; saídas `fill_in`,
  `moriage`, `aori`, `beat_4`, `structure_name`, `pos_start` em **4/8/16
  batidas** (frases a 1/2/4 compassos). O `.pb` é Blowfish (chave
  `9B364142A06F1B3C62703D0BF5BE76CE`) — **não é portar**: o djdeck já
  substituiu por Beat This ONNX (MIT, JKU), e o que muda é a arquitectura da
  rede, não o pós-processamento.

- **Sync**: desvio medido em **batidas**, arredondar à batida mais próxima com
  *wrap* a meia batida, salto máximo `param_5` (acima não salta), limite **9**
  entre afinar e saltar, e `ms × 44.1 = amostras`.

---

## 3. Lacunas a portar

### L1 — "Verificar novamente" nunca reexecuta o detector (cache) · **ALTA**
- **Descrição:** o botão promete re-análise, mas `runJobFor` devolve o
  resultado em cache antes de chamar o pipeline; não existe parâmetro de força
  nem invalidação explícita. Consequência: após corrigir o detector, o
  utilizador **não consegue** reanalisar faixas já verificadas sem mudar o
  ficheiro (tamanho/mtime/hash) ou fazer bump de `currentAnalysisVersion`.
- **Evidência:** `Source/PlaylistComponent.cpp:790` (rótulo), `:869-893`
  (submissão, sem force), `Source/AnalysisService.cpp:195-207` (cache
  curto-circuita), `Source/LibraryDatabase.cpp:1459-1492` (`hasReusableAnalysis`
  compara versão / versão-modelo / tamanho / mtime / hash),
  `Source/AnalysisVersion.h:10` (versão 2).
- **Correção:** `submit(..., bool forceReanalysis)`; em `runJobFor`, se força,
  ignorar o cache (e opcionalmente `DELETE`/upsert sem `hasReusableAnalysis`);
  expor o force a partir do menu. Documentar que o backfill (`:1127`) corrige
  só o **BPM a partir dos timestamps guardados** — não reexecuta o ML nem
  re-deriva a grade.

### L2 — O fallback DSP reintroduz exactamente o viés de oitava removido no v0.7.15 · **ALTA**
- **Descrição:** quando o ML está indisponível (modelo/hash/manifesto/
  assinatura/ORT) ou o `TempoEstimator` rejeita, o BPM vem de
  `BpmDetector::estimateFromMono`, que usa um prior log-normal centrado em
  **120 BPM** e escolhe o **lag mais curto** (o BPM mais rápido) entre picos
  ≥ 85% do melhor — viés para o dobro — e janela de apenas **30 s**.
  Resultado: BPM possivelmente 2× e, crucialmente, **sem grade**.
- **Evidência:** `Source/BpmDetector.cpp:38-58` (60–200, `analysisSeconds=30`,
  `tempoPriorCentre=120`, `sigma=0.9`, `peakAcceptance=0.85`), `:240-248`,
  `:334-345` ("escolhe o de MENOR lag"), `:377`;
  `Source/TrackAnalysisPipeline.cpp:238-243` (limite 30 s), `:299-321` e `:315`
  (`result.beatGrid = BeatGrid{}` no fallback).
- **Correção:** no fallback, remover o prior de 120 e escolher o pico por um
  critério de oitava explícito; não publicar BPM sem grade sem o marcar como
  tal na UI; nunca degradar silenciosamente para 30 s.

### L3 — Caminho ML sem resolução de oitava nem gate de confiança; `alternatives`/`octaveAmbiguity` são código morto · **MÉDIA**
- **Descrição:** o v0.7.15 removeu o clamp mas não o substituiu por nenhuma
  decisão de nível métrico. `alternatives` (bpm/2, bpm×2) e `octaveAmbiguity` são
  calculados e **nenhum código de produção os lê**. O pipeline aceita qualquer
  `tempo.valid` com `bpm>0`, independentemente da confiança; `BeatGrid::isValid`
  só exige confiança em [0,1]. Numa ballad em metade de tempo, o BPM sai pela
  metade, sem sinal.
- **Evidência:** `Source/TempoEstimator.cpp:94-95, 108-109` (produzem) vs.
  ausência em todo o resto; `Source/TrackAnalysisPipeline.cpp:271-296` (só
  `valid && beatTimes>=2 && bpm>0`); `Source/BeatGrid.cpp:429-457` (confiança
  só faixa).
- **Correção:** usar `octaveAmbiguity` para escolher o nível (ex.: preferir o
  nível em que a periodicidade dos downbeats feche ~4 batidas, ou expor
  `alternatives` ao backfill/UI); aplicar `minConfidence` no ML (o DSP antigo
  tinha `minConfidence=0.15` em `:47`, hoje inexistente); rejeitar/guardar BPM
  fora de uma faixa plausível.

### L4 — Não há detecção de tap BPM nem de ratio durante o playback · **MÉDIA**
- **Descrição:** o rekordbox tem `TapBPMDetector` e `BaseTempoRatioDetect`; o
  djdeck tem só detecção offline. O sync é *open-loop*: razão calculada dos
  BPM guardados, com servo de **fase** (corrige fase, não deriva de tempo).
  Não há estimação de tempo em playback.
- **Evidência:** `grep -rin tap Source/` → zero;
  `Source/DeckSyncController.cpp:12-48` (`syncRatioFor` usa
  `slaveBpm/masterBpm` fornecidos), `:102-141` (só `phaseServoFactor`);
  `Source/DeckComponent.cpp:101-112` (beat jump usa `player->getBpm()`).
- **Correção:** portar tap BPM (UI + `BeatDetection` reutilizável) e, se o
  objectivo for tracking em playback, um detector de ratio em tempo real
  alimentando `phaseServoFactor`/razão; no mínimo documentar que o sync é
  aberto.

### L5 — Sem camada de frases/estrutura · **MÉDIA**
- **Descrição:** a rede do rekordbox produz `structure_name` e `pos_start` em
  4/8/16 batidas (frases a 1/2/4 compassos). O `BeatGrid` do djdeck tem só
  beats + downbeats + `firstDownbeatMs`/`downbeatShiftBeats`; não existe
  frase/secção.
- **Evidência:** `Source/BeatGrid.h:24-43, :56-70`; ausência de
  `phrase|section|structure|moriage|aori` em `Source/BeatGrid.*`.
- **Correção:** estender `BeatGrid`/DJBG v1 com marcadores de frase (ou
  aceitar a perda); se for portar o `pos_start`, definir o codec e o backfill.

### L6 — Pipeline analítico sem duração mínima, timeouts, progresso ou fases · **BAIXA**
- **Descrição:** o rekordbox exige `param_5 >= 400`, tem 3 temporizadores,
  progresso a 100%/20 s e 4 fases; o djdeck tem uma passagem única com
  cancelamento e estados `queued/analyzing/done`. A estrutura A/B/C/D é interna
  ao analisador e não é alvo de port; os itens aplicáveis são duração mínima,
  progresso e limites de tempo.
- **Evidência:** `Source/TrackAnalysisPipeline.cpp:112-324` (laço único,
  `shouldCancel`), `Source/AnalysisService.h:73-100` (um job, um worker);
  `Source/BpmDetector.cpp:43` (`analysisSeconds=30`) e `:127-130` (mínimo de 8
  frames) não aplicam `400`.
- **Correção:** gate de duração mínima antes de analisar; progresso real (o
  `AnalysisService` só expõe `getPendingJobCount`); timeout por job.

### L7 — `BpmDetector::estimate(reader)` está morto em produção · **BAIXA**
- **Descrição:** existe e é testada, mas **nenhum call-site de produção** a
  chama — só testes. O comentário (`BpmDetector.cpp:413-425`) diz que
  `estimate()` e `estimateFromMono()` são "usados pelo AnalysisService como
  fallback", o que é falso para `estimate()`.
- **Evidência:** `Source/BpmDetector.cpp:386, 413-425`;
  `grep "BpmDetector::estimate("` → só a definição +
  `tests/test_bpm_detector.cpp:90,105,119,160,177`.
- **Correção:** apagar `estimate()` ou usá-lo no caminho de fallback; corrigir o
  comentário.

### L8 — Regra de resample e bloco de 12000 amostras não portados · **BAIXA/INFO**
- **Descrição:** o rekordbox força 48000 para múltiplos de 8000 e 44100 para o
  resto, com bloco de 12000 amostras. O djdeck reamostra tudo para **22050 Hz**
  no frontend Beat This (`Source/BeatThisFeatureExtractor.h:36-40`) e o DSP
  trabalha na taxa nativa.
- **Evidência:** `Source/BeatThisFeatureExtractor.h:36-40`;
  `Source/TrackAnalysisPipeline.cpp:20` (bloco 8192);
  `Source/BpmDetector.cpp:292`.
- **Correção:** nada para o ML; se o DSP for mantido como primário em algum
  cenário, documentar que opera na taxa nativa.

> **Nota (não é lacuna):** os "modos `Dynamic`/`Normal`" do §13.8 do relatório
> não correspondem a `BeatGridMode::linear/dynamic` do djdeck — este é o modo
> de **representação** da grade, não modo de análise. Não tratar como gap.

---

## 4. Testes existentes (nomes)

**`tests/test_tempo_estimator.cpp`** (7): "mede BPM sintetico sem quantizacao de
histograma"; "rejeita batida em falta sem trocar de nivel"; "rejeita subdivisao
extra sem trocar de nivel"; "rejeita gap longo sem contaminar o periodo"; "marca
entradas invalidas"; "expoe alternativas harmonicas sem alterar o BPM escolhido";
"reproduz as tres faixas de referencia".

**`tests/test_bpm_detector.cpp`** (5): "detecta 128 BPM em sinal de cliques";
"detecta 90 BPM"; "detecta 170 BPM"; "retorna zero para silencio";
"estimate(reader) e estimateFromMono concordam no mesmo audio".

**`tests/test_analysis_pipeline.cpp`** (10, incluindo BPM/grade): "analisa um
arquivo de audio ate o fim"; "fallback DSP: BPM sem grade inventada";
"determinismo em duas execucoes"; "cancelamento antecipado"; "arquivo silencioso
produz erro claro, sem crash"; "reader contador via fabrica injetada"; "ML
detector (quando o modelo esta disponivel)".

**`tests/test_analysis_backfill.cpp`** (6): "reabrir o banco reescreve o BPM
detectado a partir dos timestamps"; "grade ativa manual e preservada byte a
byte"; "linha corrompida ignorada"; "reabrir de novo produz blobs identicos";
"falha na escrita faz rollback"; "AnalysisVersion: versao atual invalida analise
anterior".

**`tests/test_beat_this_feature.cpp`** (14): contrato dimensional; golden
frames; porta negativa; resampler Lagrange 44,1/48 kHz; entrada curta; frames
stale; invariância ao tamanho do bloco; memória limitada; e 5 de
`BeatThisDetector` (falha sem modelo/manifesto, hash/tamanho inválidos, modelo
mal formado, assinatura tensor errada, "deteccao end-to-end no modelo embalado
(golden)").

**`tests/test_beat_grid.cpp`** (47): round-trip DJBG v1 (Linear/Dynamic/mistos),
`isValid`, codec rejeições, `makeLinearGrid`/`makeDynamicGrid`, `nudgeGrid`,
`shiftDownbeat`, `setDownbeat`, `doubleBpm`/`halfBpm` (Linear reconstrói, Dynamic
no-op), round-trip após operações, `BeatGridEditor` (nudge, clique define
downbeat, modo, layout), e snap/fase.

Total: **89 casos** nos seis ficheiros acima.

---

## 5. Testes ausentes

1. **Reanálise/force** — nenhum teste prova que "Verificar novamente" reexecuta
   o detector (e nenhum documenta o *no-op* actual); falta cache-bust por
   `force` e bump de `AnalysisVersion` a reexecutar.
2. **Oitava no caminho ML** — nenhum teste com beat track em metade/dobro tempo;
   nenhum que fixe o comportamento de `alternatives`/`octaveAmbiguity`.
3. **Gate de confiança** — nenhum teste de `minConfidence` no ML (não existe).
4. **Faixa BPM no ML** — nenhum teste de BPM implausível (30 ou 250).
5. **Consistência BPM↔grade** — nenhum teste de `grid.bpm == 60/median(intervalos)`
   nem de `grid.bpm` vir do mesmo `detection.bpm` de `mlToBeatGrid`.
6. **Fallback** — existe "BPM sem grade inventada", mas nenhum teste de que o
   fallback não publica grade nem de que a UI marca "sem grade"; nenhum da
   janela de 30 s.
7. **Backfill vs. edição manual** — falta teste de que o backfill não
   sobrescreve o BPM/grid manual.
8. **Tap / tempo em playback** — nenhum (porque não existe implementação).
9. **Duração mínima/timeout/progresso** — nenhum (§L6).
10. **Estrutura/frases** — nenhum (§L5).

---

## 6. Qualificação ao claim do v0.7.15

Está correcto no código de produção **para o ML**: sem centro de bin e sem
clamp de oitava, derivado dos timestamps (`TempoEstimator.cpp:55-95`). Duas
qualificações:

1. o fix **não cobre o fallback DSP**, que tem o prior de 120 BPM e o pico mais
   rápido (`BpmDetector.cpp:52-58, 334-345`);
2. ao remover o clamp, nada substituiu a decisão de oitava —
   `alternatives`/`octaveAmbiguity` são calculados e nunca lidos, e não há
   `minConfidence` no ML.

Além disso, "Verificar novamente" não reexecuta o detector por cache, por isso
a correção só entra em jogo num ficheiro novo/alterado, num bump de versão, ou
via backfill (que corrige o BPM a partir dos timestamps — não o detector).

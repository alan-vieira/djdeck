# Referência: Mixxx — Beat and Bar Edit Workflow

> **Fonte:** <https://github.com/mixxxdj/mixxx/wiki/Beat-and-Bar-Edit-Workflow>
> (wiki do Mixxx, tornado read-only; ver [1] e [2] para o conteúdo integral).
> **Lido a:** 2026-12-06.
> **Porque existe este documento:** a spec `docs/superpowers/specs/2026-12-05-track-editor-beatsync-design.md`
> tem um item de edição de métrica (3/4 e 4/4, D9/§6.1) e uma operação de
> "edição local" que fala de regiões. Esta nota regista o que a wiki propõe,
> **o que o Mixxx realmente implementou** — porque não é o mesmo — e o que isso
> obriga a decidir no djdeck.

---

## 1. O que a wiki propõe

### 1.1 Dois modelos legados, e a razão de cada um

A wiki abre com o contraste entre os dois modelos que o Mixxx já tinha[1]:

- **BeatGrid** — um deslocamento em frames mais um BPM. Com isso a posição de
  qualquer batida é inequívoca e uma batida arbitrária tem índice. Serve
  música feita com metrónomo (drum machine) e é o metrónomo do sync.
  Operações: *scale* (multiplicar o BPM por uma razão inteira), *translate*
  (mover o offset da primeira batida), *set BPM*, *BPM around position*,
  *find the nearest beat*[1].
- **BeatMap** — a série de todas as batidas detectadas, em frames. Serve o
  andamento que muda e o andamento que acelera/desacelera, mas não é uma
  coordenada: o BPM é estimado à volta de uma posição e o valor oscila com o
  ruído da análise[1].

As quatro limitações que a wiki enumera são as que qualquer editor de grade
tem de resolver: passagens com andamento diferente, acelerando/ritardando,
bandas que erram a batida por acidente e bandas que **não** seguem metrónomo
nenhum[1].

### 1.2 O modelo novo: grid adaptativo por regiões

A proposta é um grid unidimensional, feito de linhas perpendiculares
igualmente espaçadas, mas onde **o conjunto de coordenadas pode mudar em
qualquer ponto da faixa**[1][2]. Uma região é descrita por offset + BPM +
métrica; o Mixxx tenta alinhar a música no maior trecho de coordenadas em fase
com ela[1]. No extremo — sem padrão rítmico nenhum — cada batida tem as suas
coordenadas próprias, e o modelo degrada para a representação de mapa.

As premissas que fecham o modelo[1]:

- BPM é expresso em **semínimas por minuto**, independentemente do
  denominador (x/4, x/8, x/16);
- o numerador é inteiro; o denominador é uma potência de 2;
- o andamento é constante dentro de cada compasso (para dar looping e beat
  matching com pitch estável);
- nota de partição contada como 1/4 e não é permitido introduzir
  fraccionamentos.

### 1.3 Operações e a dúvida estrutural

A taxonomia de operações separa as que definem uma região (criar, criar para
um compasso, actualizar fronteiras, apagar) das que editam as coordenadas
*dentro* de uma região (scale, set BPM, set time signature, set downbeat)[1].
E a wiki mantém aberta a escolha estrutural: modelo **absoluto** (guardar cada
batida com tipo e métrica) ou modelo **esparso** (guardar só marcadores de BPM
e de métrica, calcular as batidas por função)[2]. A conclusão da página é que
o **formato de armazenamento guarda sempre cada batida individualmente**,
mesmo que o modelo interno seja esparso[1].

---

## 2. O que o Mixxx realmente fez

Isto é a parte que a wiki, lida isoladamente, não dá — e é a que muda
decisões.

### 2.1 O protobuf no `main` continua a ser o de 2.3

`src/proto/beats.proto` na branch `main` apresenta, hoje, apenas `Source`,
`Beat`, `Bpm`, `BeatMap` e `BeatGrid` — **sem `TimeSignature`, sem `type` de
batida, sem posição fraccionária**[5]. A "nova arquitetura" da wiki nunca
chegou ao disco.

### 2.2 O trabalho de GSoC 2020 ficou por mergear

A página "Measures, Downbeats, Bars and Phrases" diz-no directamente: o
PR #2961 (#2961) não foi mergeado por não haver consenso sobre o formato
protobuf dos beats[4].

### 2.3 O que entrou foi a classe `Beats` em C++

`src/track/beats.cpp` e `.h` no `main` são a arquitetura nova **em
memória**: 0..N marcadores de batida seguidos de exactamente um marcador de
tempo final; cada marcador leva uma posição e `beatsTillNextMarker`; o
comprimento da batida sai de
`(posição do próximo marcador − posição) / beatsTillNextMarker`[6][7].

Ou seja: **regiões com andamento próprio existem; a métrica não existe.** Com
andamento constante há zero marcadores e o último marcador assenta na primeira
batida com o BPM da faixa[6][7]. A serialização continua a escolher entre
`BeatGrid-1.0`, `BeatGrid-2.0` e `BeatMap-1.0`[5][7].

### 2.4 Está aberto o PR #16581, e é a fonte mais útil de decisões

PR em **draft**, aberto em 2026-06-08, actualizado em 2026-10-24, ainda não
mergeado (121 ficheiros, +3953/−96)[3][8]. O que traz:

- `beats_per_bar` e `downbeat_offset` opcionais, adicionados a `BeatMap` e a
  `BeatGrid` (retrocompatível por serem opcionais)[8];
- no analyzer, um detector sobre o `DownBeat` do madmom: candidatos
  **{3,4,5,6,7}**, e uma regra de confiança que só afirma um valor quando a
  melhor variância ganha por **≥1,15×** à segunda — senão devolve
  "desconhecido" e usa-se o default global[8];
- na waveform, downbeat a 2 px com cor própria, numeração de compasso no
  topo e contador "compasso.batida" no playhead, com contagem por
  `((índice % beatsPerBar) + beatsPerBar) % beatsPerBar == 0` relativa ao
  primeiro marcador[3];
- e duas correcções que valem ouro: **uma faixa 4/4 fresca era detectada como
  3/4** (fixada pela detecção conservadora) e **a reanálise sobrescrevia o
  valor que o utilizador tinha posto à mão** (fixada preservando o valor
  existente)[3].

---

## 3. O que isto significa para o djdeck

### 3.1 O djdeck já está entre os dois modelos do Mixxx

`Source/BeatGrid.h` guarda `beatTimesMs` + `downbeatFlags` (o modelo absoluto,
com downbeats explícitos) **e** um `bpm` + `firstDownbeatMs` + `gridOffsetMs`
globais (o modelo do BeatGrid) — com um modo canónico único e a distinção
Linear/Dynamic que alterna entre as duas leituras.

| Eixo | Mixxx (wiki / upstream) | djdeck hoje | Leitura |
|---|---|---|---|
| Modelo de dados | absoluto no disco; esparso em memória | absoluto (`beatTimesMs` + `downbeatFlags`) | já é o que a wiki recomenda |
| Métrica | nunca persistida; `beats_per_bar` global no PR aberto | ausente; 4/4 fixo em 6 sítios | falta, e o plano é o certo |
| Granularidade de edição | regiões com coordenadas próprias (memória) | uma região implícita = o modo Dynamic | **lacuna real** |
| Fase / sync | "BPM at position", "find nearest beat" | período local entre batidas consecutivas | equivalente e independente da métrica |
| Persistência | proto2 opcional, retrocompatível | DJBG v1 com byte reservado em 7 | mesma política, já pronta |
| Visualização | downbeat 2 px + contador de compasso | downbeat 3.0 px vs batida 1.5 px; sem contador | metade feito |

### 3.2 A trocar de 3/4 para 4/4 no djdeck só muda as flags

A wiki é explícita sobre a semântica: mudar apenas o numerador muda *quais*
batidas são downbeat **sem mover as posições**; mudar o denominador é que
move as posições de todas as batidas excepto a primeira[1]. Como 3/4 e 4/4
partilham denominador 4, a troca de métrica no djdeck é uma operação barata —
só as `downbeatFlags`[1]. Deve entrar na spec como **invariante com teste**,
não como nota.

### 3.3 O nível de granularidade certo é o global — e o Mixxx confirma-o

O PR aberto do Mixxx guarda um `beats_per_bar` **único por faixa**[8], que é
exactamente o que a spec assume (D9: "Métrica suportada: 3/4 e 4/4"). Confirma
que o âmbito de duas opções por faixa é suficiente e que não vale a pena
desenhar regiões com métrica própria nesta fase.

### 3.4 As três regras do PR #16581 a copiar já

1. **Detecção conservadora.** Se a métrica for automática, só afirmar quando o
   consenso for claro; em caso de dúvida, 4/4[3][8]. No djdeck os candidatos já
   existem: o Beat This! dá batidas e downbeats[9][10] e o pipeline marca as
   flags com tolerância de 5 ms (`Source/TrackAnalysisPipeline.cpp`), por isso
   basta contar batidas entre downbeats sucessivos — não é preciso um detector
   novo.
2. **O valor do utilizador não se perde por reanálise**[3]. Na spec isso está
   decidido por um caminho mais forte (o Analysis Lock da D10 bloqueia a
   reanálise; a edição manual continua permitida), mas a regra tem de estar
   escrita no código da migração também.
3. **Não hardcodear 4/4 no render.** O Mixxx trocou literal `{4}` por
   constantes nomeadas e um default configurável, depois de a revisão o
   apanhar[3]. O djdeck tem o 4 fixo em `makeLinearGrid`, `shiftDownbeat` e
   `setDownbeat` (`Source/BeatGrid.cpp`) — a spec já manda substituir pela
   métrica.

### 3.5 A lacuna que a wiki expõe e a spec não resolve

A spec §6.1 tem "×2 / ÷2 — multiplica ou divide o BPM local da **região**
dinâmica" e "Edição local — marca batidas-limite; só a região interna muda".
Nas duas frases a palavra região *existe no texto mas não no modelo*: o
`BeatGrid` tem um `bpm` global e o modo Dynamic é, na prática, a lista ML de
batidas — não uma região com coordenadas próprias.

O Mixxx resolveu isto em memória com o modelo de marcadores[6][7]; a wiki
resolve com o modelo esparso[2]. Nenhum dos dois foi ao disco no upstream[5].
As três saídas, e o custo de cada:

| Opção | O que é | Custo / risco |
|---|---|---|
| **A. Recortar a v0.8.0 a operações globais** | BPM, ×2/÷2, nudge, downbeat, métrica — tudo global; "regiões" fica como trabalho futuro | Coherente com o que o Mixxx fez (escolheu o `beats_per_bar` global e deixou o esparso só em memória). Tira as frases da spec que prometem regiões. |
| **B. Persistir marcadores (regiões com BPM e métrica próprios)** | O que a wiki propõe e a "edição local" pede | Modelo novo, migração de DJBG v2, todos os consumidores (fase, contagem, sync) passam a iterar por região. Mete o djdeck à frente do upstream. |
| **C. Editar local = reescrever só os beats da região na lista absoluta** | Mantém a lista absoluta canónica | Satisfaz a operação de edição local tal como está escrita; não cria um modelo de regiões para o resto do software usar. |

### 3.6 Uma coisa que se pode copiar já da waveform

O PR do Mixxx desenha o downbeat a 2 px com cor própria, numera os compassos
no topo e põe um contador "compasso.batida" no playhead[3][8]. O djdeck já
desenha o downbeat a 3.0 px contra 1.5 px da batida (em
`Source/BigWaveformComponent.cpp`) e — ao contrário do Mixxx — **já tem a
verdade**: as `downbeatFlags` vindas do Beat This!. Não precisa de índice
relativo a marcador nenhum, e a numeração de compassos e o contador no
playhead saem de graça por cima do que já existe.

### 3.7 O que fica de fora, de propósito

- O formato esparso com `signature_nominator` −1 END e −2 REPEAT e
  `quarter_beats`: a wiki diz explicitamente que é "para referência apenas",
  um formato interno do editor do Mixxx[2].
- "Andamento constante dentro do compasso": é premissa do *analyser*, não do
  formato — a própria wiki distingue as duas coisas[1].
- Os exemplos numéricos da wiki (sample rate de 100 Hz) são ilustrativos, e a
  página está read-only desde uma entrada de spam — é documento de desenho de
  2020, não um espelho do estado actual[1].

### 3.8 Aberto: a unidade da batida do Beat This!

A wiki fixa BPM em semínimas/minuto[1], e o plano da spec usa
`beats_per_bar ∈ {3,4}` — que só faz sentido se a batida do detector for uma
semínima. O paper do Beat This! define batida como localização temporal de
batidas musicais e downbeat como início de compasso[9], e o README confirma a
saída `beats, downbeats = file2beats(audio)`[10], mas **nenhuma das duas
fontes fixa a unidade da batida em semínima** [unverified]. Isto é uma
premissa a verificar no contrato do modelo (`tools/verify_beat_this_onnx.py`)
antes de se contar batidas entre downbeats.

---

## Sources

[1]: https://github.com/mixxxdj/mixxx/wiki/Beat-and-Bar-Edit-Workflow — "Beat and Bar Edit Workflow" (wiki)
[2]: https://raw.githubusercontent.com/wiki/mixxxdj/mixxx/Beat-and-Bar-Edit-Workflow.md — mesmo, markdown integral
[3]: https://github.com/mixxxdj/mixxx/pull/16581 — PR #16581 "waveform bar markers" (draft, aberto, não mergeado)
[4]: https://raw.githubusercontent.com/wiki/mixxxdj/mixxx/Measures-Downbeats-Bars-And-Phrases.md — "Measures, Downbeats, Bars and Phrases"
[5]: https://raw.githubusercontent.com/mixxxdj/mixxx/main/src/proto/beats.proto — proto ainda no formato 2.3
[6]: https://raw.githubusercontent.com/mixxxdj/mixxx/main/src/track/beats.h — classe `Beats` com marcadores
[7]: https://raw.githubusercontent.com/mixxxdj/mixxx/main/src/track/beats.cpp — `Beats`: marcadores, `fromBeatPositions`, versões
[8]: https://patch-diff.githubusercontent.com/raw/mixxxdj/mixxx/pull/16581.diff — diff do PR #16581
[9]: https://arxiv.org/abs/2407.21658 — Beat this! (ISMIR 2024)
[10]: https://raw.githubusercontent.com/CPJKU/beat_this/b95c8ab0c58c2d9fcfd40508ae8dffbc05ac4f5c/README.md — Beat This! README
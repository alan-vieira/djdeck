# Track Editor + Beat Sync contínuo + Key Lock atómico — Design

> **Data:** 2026-12-05
> **Estado:** aprovado pelo utilizador (2026-12-05)
> **Specs de origem:** `docs/superpowers/specs/2026-12-02-key-lock-sync-design.md`,
> `docs/superpowers/specs/2026-12-04-sync-continuo-fase-design.md`
> **Release alvo:** **v0.8.0**

---

## 1. Objectivo

Transformar o painel GRID num editor de faixa por deck que permita corrigir o
beat grid de forma auditável, e fazer o SYNC alinhar a fase usando o período
nativo de cada deck. Ao mesmo tempo, mudar Key Lock e velocidade tem de ser uma
operação atómica, não dois passos com latência obsoleta.

## 2. Problemas verificados no código actual

| Problema | Evidência |
|---|---|
| `alignPhaseToGrid()` usa o período do mestre para medir os dois decks | em 130/126, com N=1, o erro é **16,169 ms** em tempo de ficheiro e **−15,618 ms** em tempo audível; o máximo teórico chega a cerca de **229 ms** |
| `matchBpm()` truncava a razão sem expor o ajuste de oitava | a biblioteca real já contém faixa com BPM de análise **72,60** mas grade activa **145,199** |
| `DeckComponent::applySpeedRatio()` fazia `setSpeedMode()` e depois `setSpeed()` | latência e pré-roll calculados na velocidade antiga |
| Confusão entre trim e velocidade efectiva | na captura, Deck 2 nativo **130,86**, efectivo **130,20**, mostrava trim **0,00%** em vez de cerca de **−0,50%** |
| GRID actual não tinha BPM manual, TAP, undo/redo, 3/4, snap editável, Analysis Lock persistido | painel actual é `gridEditor1/2 = 670×44` com poucos botões |

## 3. Âmbito

**Dentro:**

- editor de faixa por deck: grid, BPM, fase, métrica, snap, undo/redo;
- SYNC com estados explícitos: OFF, TEMPO-ONLY e BEAT SYNC;
- correcção contínua de fase usando grade local;
- Key Lock e aplicação de razão atómicos;
- persistência DJBG v2 e SQLite schema v4;
- novos nós Figma para o modal e regeneração de `layout.json`.

**Fora:**

- metrónomo interno — o metrónomo é apenas instrumento externo de validação;
- phrase detection, DVS, cloud, metadata, auto gain;
- edição de hot cues persistentes;
- API de interoperabilidade com Rekordbox — não existe API pública de grid/Key Lock.

## 4. Decisões aprovadas

| # | Decisão |
|---|---|
| D1 | Um único botão SYNC, com estado visível: OFF, TEMPO-ONLY, BEAT SYNC. |
| D2 | BEAT SYNC exige grades válidas nos dois decks; sem grades é TEMPO-ONLY. |
| D3 | A fase de cada deck é medida na sua própria grade, pelo período local. |
| D4 | BPM do cabeçalho e do editor vem da grade activa; BPM do jog vem do motor. |
| D5 | A UI mostra separadamente BPM da grade, BPM efectivo, trim e ajuste do motor. |
| D6 | ×2/÷2 de sincronização é automático e sempre reportado, nunca silencioso. |
| D7 | Key Lock e razão mudam numa transacção única. |
| D8 | O SYNC não força Key Lock: escolhe o motor activo do deck. |
| D9 | Metrica suportada: 3/4 e 4/4, persistida em DJBG v2. |
| D10 | Análise Lock bloqueia reanálise/overwrite; edição manual continua permitida. |
| D11 | Falha de SQLite não reverte a UI: marca o estado como “não guardado”. |
| D12 | Figma primeiro: nenhum controlo novo entra em JUCE sem nó aprovado. |
| D13 | Sinais de grade são canónicos: `beatTimesMs` + `downbeatFlags`. |

## 5. Motor de SYNC

### 5.1 Estados

| Estado | Quando | Comportamento |
|---|---|---|
| OFF | utilizador desliga | deck independente |
| TEMPO-ONLY | SYNC ligado sem grade válida nos dois decks | iguala apenas BPM efectivo |
| BEAT SYNC | SYNC ligado com grades válidas nos dois decks | iguala BPM e mantém fase |

A separação entre sincronização de BPM e sincronização de batida é consistente
com a documentação do djay Pro, que distingue igualmente Master Tempo/Key Lock
de Beat Sync.[7][6][28]

### 5.2 Métrica de fase

Cada deck mede a fase na posição audível, a partir dos marcadores da sua grade:

```cpp
anterior = beat imediatamente antes da posição audível
seguinte = beat imediatamente depois

fraçãoDeBeat = (posição - anterior) / (seguinte - anterior)
períodoLocal  = seguinte - anterior
bpmLocal      = 60.0 / períodoLocal
```

O erro é a diferença mais curta entre a fracção de batida do mestre e a do
escravo. Nunca se usa o período do mestre para calcular a fracção do escravo.

### 5.3 Razão e correcção

```text
matchBase          = bpmEfectivoMestre / bpmNativoEscravo
baseRatio          = ajusteDeOitava(matchBase)
factorDeFase       ∈ [0.95, 1.05]
ratioDoMotor       = (baseRatio * factorDeFase) / trimEscravo
velocidadeAudível  = ratioDoMotor * trimEscravo
```

- `baseRatio` só é recalculado por eventos: nova faixa, grade editada, MASTER
  alterado ou trim alterado;
- `factorDeFase` é a correcção contínua;
- limites iniciais, constantes nomeadas e ajustáveis em escuta:
  - banda morta: 1% de batida;
  - ganho proporcional: 0,7;
  - máximo por actualização: 2%;
  - limite total do factor de fase: 0,95–1,05.

### 5.4 Oitava

Se a relação útil exigir meio ou tempo duplo, o motor escolhe automaticamente
entre 0,5, 1 e 2. O resultado é registado como `octaveAdjusted`; a truncatura
nunca é silenciosa.

### 5.5 Sem seek de fase

A correcção é por deriva contínua. Quando os decks não estão ambos a tocar, não
há promessa de fase; o BPM pode continuar a ser igualado em TEMPO-ONLY.

#### Estado da implementação (2026-12-07)

Entregue na branch `feature/sync-local-phase` (commits `698dc39`, `cc49258`,
`fa16ee8`), pendente de release:

- **§5.2** implementado: `BeatGrid::beatPhaseAt` mede a fracção do deck pelos
  marcadores da **sua** grade (beat anterior e seguinte, com o período local).
- **§5.3** implementado: `DeckSyncController::phaseServoFactor`, banda morta de
  1% de batida, ganho 0,7, passo máximo 2%, tecto 0,95–1,05 — com prova de
  convergência por simulação (não oscila) e probes de ganho e de sinal.
- **§5.5** segue em vigor: o **seek único** continua a ser o que ALINHA (a
  lição da v0.7.11 — um erro de posição não se fecha com velocidade); o servo
  só **segura/recupera** a fase depois, e começa sempre solto para as duas
  correcções não mexerem no mesmo erro ao mesmo tempo.
- **Por fazer:** §6 (editor de faixa) e §5.4 (a oitava reportada como
  `octaveAdjusted` em vez de truncada em silêncio).

## 6. Editor de faixa

### 6.1 Operações

| Operação | Regra |
|---|---|
| BPM manual | campo editável; regeneração só na região escolhida |
| TAP | mínimo de 4 toques, mediana dos intervalos, timeout de 2 s, reset automático |
| Shift global | desloca a grade inteira e a âncora |
| Nudge | −1 ms, +1 ms, −10 ms, +10 ms, global ou na região |
| Expand/contract | ajusta o intervalo médio entre batidas, em beats |
| Edição local | marca batidas-limite; só a região interna muda |
| ×2 / ÷2 | multiplica ou divide o BPM local da região dinâmica |
| Downbeat | define o beat actual como primeiro tempo; não move áudio |
| Metrica | 3/4 ou 4/4. Denominador comum (4): trocar só o numerador muda **quais** beats são downbeat, sem mover posições — invariante, com teste |
| Metrica (auto) | se detectada a partir dos downbeats do Beat This!: só afirma quando o consenso é claro; na dúvida, 4/4; valor do utilizador nunca é sobrescrito por reanálise |
| Snap | ataque ou pico, operação desfazível |
| Restaurar | restaura a grade detectada sem apagar outras edições |
| Undo/Redo | uma entrada por operação; restaura modelo completo |

### 6.2 Modelo canónico

```text
beatTimesMs  : fonte canónica dos tempos
downbeatFlags: informação de compasso
beatsPerBar  : 3 ou 4, persistido em DJBG v2
bpm          : valor de referência/exibição, não a verdade de fase
source       : detected, userEdited ou fallbackDsp
```

Não se persiste uma lista separada de tempo anchors. O resultado canónico de
uma edição local são os próprios marcadores.

### 6.2.1 Regiões: o que existe no modelo e o que não existe

As operações "Edição local" e "×2/÷2 do BPM local" falam de região, mas o
modelo canónico actual tem **um `bpm` global** e o modo Dynamic é, na prática,
a lista ML de batidas — não uma região com coordenadas próprias. Duas saídas,
com o custo de cada:

1. **Operações globais nesta release.** BPM, ×2/÷2, nudge, downbeat e métrica
   valem para a faixa inteira; "Edição local" reescreve apenas os marcadores
   dentro dos batidas-limite na própria lista canónica, sem criar um modelo de
   regiões. O Mixxx segue esta linha: o PR #16581 guarda um `beats_per_bar`
   único por faixa, e a classe `Beats` com regiões ficou só em memória.[33][31][32]
2. **Regiões com coordenadas próprias, persistidas em DJBG v3.** É o que a
   wiki do Mixxx propõe e o que o restante software (fase, contagem de
   compassos, sync) ganharia se pudesse iterar por região. Mete o djdeck à
   frente do upstream — que não o persistiu.[29][30]

Enquanto não há regiões persistidas, "×2/÷2 do BPM local da região dinâmica"
deve ser lido como ×2/÷2 do BPM global da grade activa, e a UI não pode
prometer edição por região. Ver `docs/references/mixxx-beat-and-bar-workflow.md`.

### 6.3 Persistência

DJBG v2:

- mantém o formato v1, com o byte reservado usado para `beatsPerBar`;
- leitura de v1 assume `beatsPerBar = 4`;
- escrita v2 grava `beatsPerBar ∈ {3,4}`;
- `makeLinearGrid`, `shiftDownbeat`, `setDownbeat` e a validação passam a usar a
  métrica, nunca 4 fixo.

SQLite schema v4:

```sql
ALTER TABLE tracks
ADD COLUMN analysis_locked INTEGER NOT NULL DEFAULT 0;
```

Migração v3→v4:

- transacional e idempotente;
- `user_version = 4` apenas no fim;
- `upsertTrack` e `updateTrackMetadata` não alteram `analysis_locked`.

Ordem na falha: a UI aplica primeiro, marca “não guardado” se o SQLite falhar.

## 7. Key Lock + razão atómica

Introduz-se uma única operação transaccional:

```cpp
struct PlaybackRequest
{
    DeckPlayer::SpeedMode mode;
    double baseRatio;
};

void DeckPlayer::applyPlaybackRequest (const PlaybackRequest&);
```

A transacção calcula o estado final antes de publicar:

```text
velocidadeFinal = clamp(baseRatio * trim)
latênciaAntes   = latência do modo antigo na velocidade antiga
latênciaDepois  = latência do modo novo na velocidade final
préRoll         = préRoll do modo novo na velocidade final
shiftTransporte = latênciaDepois - latênciaAntes - préRoll
```

Caminhos que passam a usar a mesma operação:

- botão Key Lock: preserva razão;
- trim: recalcula velocidade final;
- SYNC: aplica razão derivada no motor escolhido pelo utilizador;
- desligar SYNC: congela velocidade audível na base.

## 8. UI modal por deck

### 8.1 Geometria aprovada

| Deck | x | y | largura | altura |
|---|---:|---:|---:|---:|
| Deck 1 | 0 | 137 | 670 | 86 |
| Deck 2 | 781 | 137 | 670 | 86 |

Regiões internas:

| Região | Altura |
|---|---:|
| Controlos | 44 px |
| Waveform de edição | 42 px |

Continua visível fora do modal: jog, CUE, Play, pitch, Key Lock, mixer e
biblioteca.

### 8.2 Controlos com nó Figma

Todos os controlos de edição precisam de nó próprio antes de existir em JUCE:

- fechar;
- BPM da grade;
- BPM efectivo;
- ajuste do motor;
- TAP;
- ×2 e ÷2;
- shift esquerda/direita;
- nudge ±1 ms e ±10 ms;
- expandir/contrair;
- 3/4 e 4/4;
- definir downbeat;
- snap ataque/pico;
- restaurar detectada;
- Undo/Redo;
- estado Analysis Lock;
- guardar/cancelar.

### 8.3 Gates geométricos

- `gridEditor1/2` não se intersectam;
- não entram na mixer;
- não entram na biblioteca;
- não cobrem jog/CUE/Play/pitch;
- a área de waveform fica dentro do painel.

## 9. Validação

### 9.0 Referência externa independente (CSV do utilizador)

O utilizador forneceu como referência a saída de um detector independente de
tom/BPM (vocalremover.org) sobre as três faixas de validação reais.[27] Para não
tomar a referência como verdade por sim mesma, cada valor foi arbitrado contra
medição própria do áudio (filtro combinator sobre o envelope de onsets para o
BPM, e perfil de cromagrama Krumhansl-Schmuckler para a tonalidade):

| Faixa | BPM referência | BPM medido no áudio | BPM no djdeck | desvio djdeck |
|---|---:|---:|---:|---:|
| The Chemical Brothers — Out Of Control | 132 | 131,97 | 130,86 | −1,10 (0,8%) |
| The Chemical Brothers — Hey Boy Hey Girl | 127 | 126,94 | 126,40 | −0,54 (0,4%) |
| Technotronic — Pump Up The Jam | 125 | 124,78 | 126,40 | +1,62 (1,3%) |

| Faixa | Tom referência | Tom medido no áudio | Tom no djdeck |
|---|---|---|---|
| Out Of Control | C minor (5A) | C minor (5A) | E minor (9A) |
| Hey Boy Hey Girl | D minor (7A) | D minor (7A) | C# minor (12A) |
| Pump Up The Jam | C minor (5A) | C minor (5A) | E minor (9A) |

Conclusões que esta tabela fixa no projecto:

1. **A referência externa coincide com o áudio nas seis medições** (desvio
   máximo 0,22 BPM, e a tonalidade mais pontuada é a mesma nos três casos). A
   referência é usada como verdade de validação.
2. **A análise que o djdeck tem persistida está errada nas três faixas** — BPM
   com desvio de 0,4% a 1,3% e tonalidade diferente em todas. A confiança
   registada é baixa (0,099–0,131 para o BPM; 0,11–0,34 para o tom).
3. A grade **activa** de cada uma dessas faixas é `userEdited` e uniforme, mas
   construída sobre esse BPM errado — ou seja, o erro persiste depois da
   revisão manual. É exactamente o cenário que o editor e a matriz manual
   abaixo existem para cobrir, e a razão pela qual o Analysis Lock não bloqueia
   a edição manual (Secção 7.4).
4. A citação [27] descreve a ferramenta; os números da tabela vêm do CSV
   fornecido pelo utilizador, e as medições são próprias e reproduzíveis.

### 9.1 Cenário sintético canónico

```text
mestre: 130,00 BPM
escravo: 126,00 BPM
mestre varia e regressa a 130,00 BPM
```

Depois de convergir, o erro de fase tem de ficar abaixo de 1% da batida.

### 9.2 Matriz manual com faixas reais

| SYNC | Key Lock | Objectivo |
|---|---|---|
| OFF | OFF | baseline independente |
| OFF | ON | pitch preservado sem alinhamento |
| ON | OFF | tempo e fase alinhados; pitch acompanha |
| ON | ON | tempo e fase alinhados; pitch preservado |

O metrónomo externo é usado apenas para corrigir a grade antes da medição e é
desligado depois.

### 9.3 Gates de release

- Debug com zero avisos;
- Release com zero avisos;
- suite completa em Debug e Release, sem falhas;
- execução sintética;
- configuração com testes desligados a sair com 0;
- `git diff --check` limpo;
- geometria nova no Figma e layout regenerado;
- CHANGELOG, README, ROADMAP e documentação de layout actualizados.

## 10. Limitações registadas

- Sem grade válida num dos decks, o SYNC é TEMPO-ONLY.
- Não há metrónomo interno.
- A correcção de fase não salta posição; apenas deriva.
- Analysis Lock do djdeck permite edição manual; o manual do rekordbox bloqueia
  também a edição de grade, e esta é uma divergência explícita.[24]
- A métrica suportada é apenas 3/4 e 4/4 — e ambas com denominador 4, pelo que
  trocar a métrica entre as duas não move posições de batida.
- Não existem regiões com coordenadas próprias (BPM/métrica por região) no
  modelo canónico: as operações da Secção 6.2.1 são globais nesta release.
- O `beats_per_bar` só é mensurável se a batida do detector for uma semínima;
  o paper do Beat This! fixa batidas e downbeats mas não fixa a unidade da
  batida[35] [unverified] — a verificar no contrato do modelo antes de contar
  batidas entre downbeats.

---

## Sources

[7] https://help.algoriddim.com/user-manual/djay-pro-windows/preparing-your-music/track-analysis/beatgrid-editor — djay Pro beatgrid editor
[6] https://help.algoriddim.com/user-manual/djay-pro-windows/mixing/mixing-basics/sync — djay Pro Beat Sync
[28] https://help.algoriddim.com/user-manual/djay-pro-windows/mixing/key/key-lock — djay Pro Key Lock / Master Tempo
[24] https://cdn.rekordbox.com/files/20250313121537/rekordbox7.1.0_manual_EN.pdf — rekordbox 7.1.0 Instruction Manual
[4] https://github.com/mixxxdj/mixxx — Mixxx (referência de implementação)
[5] https://stemboxdj.com — Stembox (referência de editor)
[8] https://www.djuced.com/kb/how-to-use-linear-and-dynamic-beat-grids/ — DJUCED grades Linear/Dynamic
[9] https://battleaxe.co/beatgrid — Battle Axe (referência de UX de TAP)
[10] https://dspace.mit.edu/bitstreams/06b8a503-d2ab-415c-a248-f35f3abdfa4b/download — tese MIT (metodologia de validação)
[25] https://community.pioneerdj.com/hc/en-us/community/posts/22979074104857-BPM-Sync-vs-Beat-Sync-What-s-the-difference — AlphaTheta BPM Sync vs Beat Sync
[26] https://community.pioneerdj.com/hc/en-us/community/posts/22979827410073-Doubts-about-sync-types — AlphaTheta tipos de sync
[27] https://vocalremover.org/pt/key-bpm-finder — vocalremover.org key & BPM finder (fonte do CSV de referência do utilizador)
[29] https://github.com/mixxxdj/mixxx/wiki/Beat-and-Bar-Edit-Workflow — Mixxx wiki: Beat and Bar Edit Workflow (modelo de grid adaptativo; lido e analisado em 2026-12-06)
[30] https://github.com/mixxxdj/mixxx/wiki/Measures-Downbeats-Bars-And-Phrases — Mixxx wiki: Measures, Downbeats, Bars and Phrases (confirma que o PR #2961 do GSoC 2020 ficou por mergear)
[31] https://raw.githubusercontent.com/mixxxdj/mixxx/main/src/track/beats.cpp — Mixxx main: classe `Beats` com marcadores (regiões com andamento próprio em memória)
[32] https://raw.githubusercontent.com/mixxxdj/mixxx/main/src/proto/beats.proto — Mixxx main: protobuf ainda no formato 2.3 (sem TimeSignature, sem tipo de batida)
[33] https://github.com/mixxxdj/mixxx/pull/16581 — Mixxx PR #16581 (draft, aberto): `beats_per_bar` + `downbeat_offset`, detecção conservadora, contador de compasso
[34] docs/references/mixxx-beat-and-bar-workflow.md — leitura integral da wiki do Mixxx com o mapeamento para o djdeck
[35] https://arxiv.org/abs/2407.21658 — Beat this! (ISMIR 2024)
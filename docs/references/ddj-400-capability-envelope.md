# Envelope de capacidade do DDJ-400 — guarda de escopo de hardware

> **Data:** 2026-12-29 · **Estado:** referência de escopo (não é spec de implementação)
> **Para quê:** o DDJ-400 é a única controladora do projeto. Este documento mapeia o que o
> hardware expressa e o que não expressa, para que nenhum incremento do djdeck gaste
> desenvolvimento em algo que a controladora não consegue acionar, nem em funcionalidade
> que só existe no ecossistema de pagamento do rekordbox.
> **Regra de uso:** antes de planejar qualquer funcionalidade, consultar §6 (matriz
> funcionalidade → decisão). Antes de construir a camada MIDI (Incremento B da spec
> Compact), consultar §5 (contrato MIDI) e §7 (verificações no hardware físico).
> **Regra do projeto:** o rekordbox é INSPIRAÇÃO pelo comportamento observado, nunca cópia
> ou portagem. As limitações de plano/assinatura do rekordbox 7 **não** vinculam o djdeck;
> o que vincula é o envelope do hardware (§2–§3).

## 1. Fontes e o que cada uma prova

| Fonte | Código / URL | Prova | Não prova |
|---|---|---|---|
| Manual de instruções (o linkado pelo usuário) | `DDJ-400_DRI1551B_manual.pdf` (downloads.support.alphatheta.com, cat. `dj-controllers/DDJ-400`) | comportamento documentado, limitações explícitas (hot cues, MIC, vinyl mode, utilities) | geometria de UI do djdeck |
| Lista de mensagens MIDI | `DDJ-400_MIDI_Message_List_E1.pdf` (`software_info/dj-controllers/DDJ-400/`) | canais, notas/CC, MIDI OUT (feedback), quirks de protocolo (*1–*9) | semântica musical de cada ação |
| Diagrama de hardware p/ rekordbox dj | `DDJ-400_HardwareDiagram_rekordboxdj_E1.pdf` | mapeamento botão→função, modos dos pads + SHIFT, páginas | o que o software faz com a mensagem |
| Quick Start Guide (specs) | `quickstart.pdf` (mesma categoria) | dimensões, 44.1 kHz/24 bits, saídas, alimentação | fluxo do software |
| FAQ oficial rekordbox 7 | rekordbox.com/en/support/faq/v7/ · /faq/rekordbox7/ · /faq/plans-7/ · /support/hardware-unlock/ (acessado 2026-12-29) | o que o rb7 desbloqueia com o DDJ-400 e o que fica fora | nada sobre o djdeck |

Observação de revisão: o manual DRI1551B é de 2018 (era rekordbox 5, cartão de licença
"rekordbox dj"). Os fatos de hardware dele continuam válidos; os fatos de software do rb7
vêm das FAQ acima, não do manual.

## 2. Inventário do hardware (verificado)

**DECK (×2):** PLAY/PAUSE · CUE (back cue; segurar = cue sampler) · JOG (platter + borda
externa; scratch no vinyl mode, pitch bend fora dele; vinyl mode **não** se liga/desliga na
unit — só atalho do software ou MIDI) · LOOP IN/4BEAT (long press = 4-beat loop) · LOOP OUT ·
RELOOP/EXIT · CUE/LOOP CALL ◁ (loop cutter) / ▷ (loop doubler) — *não funcionam pausado no
loop in point* · BEAT SYNC (long press = faixa de tempo ±6/±10/±16/WIDE) · TEMPO slide ·
SHIFT.

**PADS (8 por deck), 4 modos + 4 modos com SHIFT:**
- HOT CUE: A–H set/arquivo/delete (o software suporta 16; **a unit suporta 8** — manual,
  "Up to sixteen hot cue points can be set and saved per track on rekordbox dj. On this
  unit, up to eight").
- BEAT LOOP: 1/4, 1/2, 1, 2, 4, 8, 16, 32 beats.
- BEAT JUMP: ±1/8 … ±128 beats, 3 páginas (PAD 7/8 trocam página).
- SAMPLER: slots 1–8 (pads esquerdos) e 9–16 (pads direitos); o software tem 4 bancos × 16
  slots — troca de banco é só software.
- SHIFT+HOT CUE = KEYBOARD (hot cues quantizados por escala) · SHIFT+BEAT LOOP = PAD FX 1 ·
  SHIFT+BEAT JUMP = PAD FX 2 (efeitos A–Z, AA–AF = 32) · SHIFT+SAMPLER = KEY SHIFT
(±12 semitons, Key Sync on/off, Key Reset, 5 páginas).

**EFFECT (uma única unidade Beat FX):** BEAT ◁/▶ (divisão; SHIFT = BPM auto/tap) · BEAT FX
SELECT (cimaixo/baixo) · CH SELECT (CH1/CH2/MASTER, slide de 3 posições) · LEVEL/DEPTH (1
parâmetro) · ON/OFF (SHIFT = release FX).

**MIXER (2 canais fixos):** TRIM · EQ HI/MID/LOW · FILTER por canal · CHANNEL CUE (PFL;
SHIFT = tap BPM) · CHANNEL FADER (SHIFT = fader start) · CROSSFADER (SHIFT = fader start) ·
HEADPHONES MIXING/LEVEL · MASTER LEVEL · MASTER CUE (SHIFT = troca display do painel).

**BROWSER:** rotary selector (girar = scroll; SHIFT+girar = zoom da waveform ampliada;
pressionar = alterna lista/árvore; abrir/fechar pasta) · LOAD (carregar; dois toques =
Instant Doubles; LOAD-D = browse view).

**UTILITIES (modo de utilidade):** master mono/estéreo · peak limiter (só com software
rekordbox) · forçar controladora MIDI genérica · demo mode.

**ÁUDIO/FÍSICA:** 44.1 kHz / 24 bits (spec) · MASTER RCA 2.1 Vrms · PHONES 3.5 mm (≥32 Ω) ·
MIC 1/4" TS — **o som do MIC não é gravado nem editável no software** (manual) · USB bus
power (5 V/500 mA), sem hub · 482×58.5×272.4 mm, 2.1 kg · resolução mínima do host
1280×768 (manual).

## 3. O que o hardware NÃO tem → exclusões de escopo

| Ausência | Consequência para o djdeck |
|---|---|
| Sem ecrã, sem toque | Tudo o que é visual vive no PC (premissa já adotada na spec Compact, D4/D6). Não existe "feedback no hardware" além do inventariado em §5.3. |
| 2 decks / 2 canais | Sem caminho físico para decks 3/4. Não construir UX de 4 decks acionada por hardware. |
| Sem botão KEY LOCK | Key Lock é só software — o botão de ecrã (v0.7.9, `KeyLockButton`) está correto; não procurar caminho de hardware. O que existe no hardware é KEY SHIFT (pads, ±12 semitons), que é outra funcionalidade. |
| 8 pads por deck | Hot cues limitados a A–H por deck no hardware; sampler com 16 slots no total. |
| Uma unidade de FX | Escopo de efeitos = 1 Beat FX (divisão de batida + 1 parâmetro + CH select). Sem FX2, sem Color FX, sem RMX, sem Merge. |
| MIC não gravável | Gravação de microfone fora do escopo (o hardware nem encaminha o MIC como stream gravável no fluxo documentado). |
| 44.1 kHz only | Motor de áudio mira 44.1 kHz nativo para este controlador; faixas 48/96 kHz passam por resampling (a análise já reamostra para a taxa nativa — v0.8.0). |
| Sem timecode/DVS | Confirma a decisão já explícita do ROADMAP ("Sem DVS por enquanto" → fora do escopo). O rb7 nem lista o DDJ-400 em DVS. |
| Sem display de onda/cores no hardware | Recursos de "hardware display" do rb7 (cores de onda BLUE/RGB/3Band) não têm correspondente; a onda vive no ecrã. |

## 4. Limitações do rekordbox 7: o que se aplica e o que NÃO se aplica

O rb7 trocou licença única por **planos por assinatura (Free/Core/Creative/Professional) +
"Hardware Unlock"**. O DDJ-400 **está na lista de Hardware Unlock** (validada nov/2026):
enquanto conectado, destrava PERFORMANCE mode, Recording, Sharing mix, MIDI LEARN,
MERGE FX (não em external mixer), SAMPLE SCRATCH; no EXPORT mode: DUAL PLAYER; em todos os
modos: Collection Filter, Column View, Playlist Search.

**Não se aplica ao djdeck** (é licenciamento, não hardware — o djdeck não tem planos nem
assinatura, e é local-only por decisão canônica):

- Owner registration: o DDJ-400 **não** está na lista (só destrava enquanto conectado; não
  há desbloqueio permanente pós-desconexão como nos FLX4/GRV6 etc.).
- DVS, Groove Circuit (DDJ-GRV6), Mix Point Link (DDJ-FLX10), DJM Effects (mixers da lista):
  exclusivos de outros modelos.
- RMX EFFECTS: bloqueados quando há dispositivo MIDI/HID conectado nos planos Free/Core —
  ou seja, nem o rb7 os oferece de forma confiável com controladora.
- STEMS: exige plano + CPU forte (2 decks: Apple M1+; 4 decks: i9 9ª ger/Ryzen 7 7000+) e
  operação hardware só via MIDI LEARN ou PAD EDITOR. Sem controles próprios no DDJ-400.
- Vídeo, cloud sync/analysis, Intelligent Cue Creation, 5 screen layouts: gated por plano.

**Aplica como comportamento a inspirar** (é envelope de hardware, não plano):

- "O número de Hot Cues salvos depende do equipamento" (manual rb7) → no djdeck, o escopo
  hardware de hot cues é **A–H por deck** (fecha o item "Hot cue persistente" do ROADMAP
  nesse tamanho, não em A–P).
- Vinyl mode é estado do controlador que **a aplicação possui** (a unit não desliga o vinyl
  mode sozinha — MIDI list, nota *1).
- Fader start, back spin, cut lag, crossfader reverse são configurações que a app envia
  (§5.3) — existiram no rb e podem existir no djdeck como settings.

## 5. Contrato MIDI (base do Incremento B)

### 5.1 O que a lista MIDI garante

- **A unit funciona com qualquer software DJ**: sem rekordbox a correr, opera como
  controladora MIDI genérica (manual, "Using as a controller for other DJ application";
  utilities permite forçar o modo). O djdeck pode ser o host — não depende de rekordbox.
- **Canais:** deck 1 = canal 1, deck 2 = canal 2 (notação `n`); master/browser/mixador
  global = canal 7; Beat FX = canal 5; MIDI OUT de configurações = canal 16 (`0xF`); pads em
  canais dedicados por deck e por estado SHIFT (categorias da lista: DECK 1/2 PERFORMANCE PAD
  without/with SHIFT).
- **Valores de 14 bits** (MSB+LSB, CC par + CC+32) em: tempo (CC 0+32), trim (CC 4+36), EQ
  (CC 7+39, 11+43, 15+47), faders de canal (CC 19+51), crossfader (CC 31+63), master level
  (CC 8+40), phones mixing (CC 12+44), phones level (CC 13+45), filters (CC 23/24 +55/56),
  FX level/depth (CC 2+34, canal 5).
- **Jog = deltas, não absoluto:** rotação do platter e da borda enviam "difference count
  value" — horário cresce a partir de 65 (0x41), anti-horário decresce a partir de 63
  (0x3F). A camada MIDI do djdeck tem de integrar deltas para scratch/pitch bend.
- **Tabela nota→botão completa:** está no PDF `DDJ-400_MIDI_Message_List_E1.pdf` (3 págs).
  Não reproduzida aqui porque a extração de texto do PDF desalinha as colunas — extrair
  direto do PDF na hora de implementar (ver §7).

### 5.2 Quirks de protocolo (notas *1–*9 da lista oficial)

1. ***1 Vinyl mode não se desliga pela unit** — a app envia `[0x9n, 0x17, 0x00]`. O estado
   default é ON. (O diagrama acrescenta: ligar/desligar só por atalho do software.)
2. ***2 BEAT SYNC envia MIDI no release, não no press** (notas 88/92, +SHIFT 96). UX de sync
   do djdeck tem de tratar "sync ao soltar".
3. ***3 FX CH SELECT** envia pares mutuamente exclusivos no canal 5: CH1 = `94 10 7F` (+`94
   11 00`); CH2 = `94 11 7F` (+`94 10 00` ou `94 14 00`); MASTER = `94 14 7F` (+`94 11 00`).
4. ***4 LED do BEAT FX ON/OFF**: pisca com NOTE ON, acende com NOTE OFF — a app controla
   este LED por MIDI.
5. ***5 Cut lag** em unidades de ~0.1 mm (0x00–0x34, default 0x07).
6. ***6–*9 Modos SHIFT dos pads:** KEYBOARD = SHIFT+HOT CUE · PAD FX 1 = SHIFT+BEAT LOOP ·
   PAD FX 2 = SHIFT+BEAT JUMP · KEY SHIFT = SHIFT+SAMPLER. O significado de cada pad é
   função de (modo, SHIFT, pad) → a camada MIDI precisa de uma **máquina de estados de modo
   por deck**, não de um mapa plano.

### 5.3 Feedback MIDI OUT — o conjunto documentado é PEQUENO

App → unit (canal 16 salvo indicação), lista completa da lista MIDI:

| Função | Canal | Mensagem | Default |
|---|---|---|---|
| LOADED CH 1 / CH 2 (iluminação LOAD) | 16 | `9F 00 7F` / `9F 01 7F` | — |
| LEVEL METER SETTING (CH vs MASTER) | 16 | `9F 4B hh` (CH=0x00, MASTER=0x7F) | CH |
| VINYL MODE on/off | 1/2 | `9n 17 hh` (OFF=0x00, ON=0x7F) | ON |
| FADER START SETTING | 16 | `9F 42 hh` (Disable=0x00, Enable=0x7F) | Enable |
| CROSSFADER REV. SETTING | 16 | `9F 43 hh` | OFF |
| CUT LAG SETTING | 16 | `BF 41 hh` | 0x07 |
| BACK SPIN LENGTH | 16 | `BF 45 hh` (SHORT=0x00, MIDDLE=0x10, LONG=0x20) | MIDDLE |
| LED do FX ON/OFF | — | NOTE ON = pisca, NOTE OFF = acende (*4) | — |

**Consequência de escopo:** LEDs de pads/anéis **não estão** na lista MIDI OUT. Ou o
firmware decide localmente (provável), ou o rekordbox usa caminho proprietário. **Não
planejar sistema completo de feedback de LED via MIDI** sem antes verificar no hardware
físico (§7). As linhas "← Same as MIDI-IN" da lista (transporte/loops) sugerem que reenviar
a mesma mensagem acende o LED do botão — hipótese a testar, não a assumir.

**Valores dos level meters:** a lista só documenta a SELEÇÃO (CH/MASTER). O caminho dos
valores (CC 2 por deck? direção?) ficou ambíguo na extração — verificar no hardware (§7).

## 6. Matriz funcionalidade → decisão do djdeck

| Funcionalidade | DDJ-400 expressa? | Decisão para o djdeck |
|---|---|---|
| 2 decks, transporte, jog/scratch, pitch, faders, EQ, filter, crossfader | Sim (MIDI completo) | Núcleo do Incremento B |
| Hot cues A–H por deck (set/call/delete) | Sim (pads + modo) | **Fecha "Hot cue persistente" com escopo A–H** (não A–P) |
| Beat loop 1/4–32 · Beat jump ±1/8–128 (3 páginas) | Sim | Mapear; motor de beat jump já existe (v0.8.0, sobre a grade) |
| Loop cutter/doubler (CUE/LOOP CALL ◁/▷) | Sim (com a ressalva *2) | Mapear |
| Sampler 16 slots (4 bancos no software) | Sim (pads; banco = software) | Feature nova se/quando entrar: 16 slots, troca de banco no ecrã |
| Instant Doubles (LOAD ×2) · fader start · back cue · cue sampler · tap BPM · tempo range ±6/10/16/WIDE | Sim | Mapear no Incremento B |
| KEY SHIFT ±12 semitons + Key Sync/Reset (pads) | Sim | Feature nova (diferente de Key Lock): mudar tom da faixa tocando |
| KEYBOARD mode (hot cues por escala) | Sim | Opcional — só faz sentido com hot cues persistentes |
| PAD FX 1/2 (32 efeitos por pad) | Sim (pads) | Só se entrar motor de FX por pad; caso contrário fora |
| 1 Beat FX (divisão, level/depth, CH select, on/off, release FX) | Sim | Escopo de FX do djdeck = este. Nada de FX2/Color/RMX/Merge |
| Browser por rotary + LOAD (+SHIFT zoom, browse view) | Sim | Mapear — resolve a limitação D6 da spec Compact ("antes do MIDI não há outra forma de carregar uma faixa") |
| Vinyl mode (estado owned pela app) | Sim via MIDI OUT `9n 17` | Implementar: djdeck envia o estado; sem botão na unit |
| Level meter (seleção CH/MASTER) | Seleção sim; valores a verificar | Ver §7 antes de prometer meter no hardware |
| Key Lock / Master Tempo | **Não** (sem botão físico) | Só software — já entregue (v0.7.8/9), manter como está |
| 4 decks | Não (hardware 2 canais) | Fora do escopo (UX de 4 decks só software, sem caminho de hardware — não priorizar) |
| DVS / timecode | Não | Fora do escopo (decisão canônica + hardware confirma) |
| STEMS | Não (sem controles; rb7 gated por plano+CPU) | Fora do escopo (Mamdóm/Spleeter já descartados no ROADMAP) |
| RMX / Color FX / MERGE FX | Não (e rb7 bloqueia RMX com HID conectado) | Fora do escopo |
| Gravação de MIC | Não (manual: MIC não é gravável) | Fora do escopo |
| Cloud / sync / assinaturas / owner registration | N/A | Fora do escopo (djdeck local-only, decisão canônica) |
| Vídeo / lighting / DMX | Não | Fora do escopo |
| Onda 3 bandas / cores de onda no hardware | Não (sem display) | Onda só no ecrã (já é o modelo do djdeck) |

## 7. Verificações no hardware físico (antes/durante o Incremento B)

Itens que a documentação **não** resolve e que só o hardware responde — cada um é uma armadilha
de desenvolvimento em vão se for assumido:

1. **Valores dos level meters:** capturar MIDI (rekordbox a correr) movendo faders → descobrir
   o que alimenta os LEDs CHANNEL LEVEL (CC 2? direção? outro caminho?).
2. **LEDs dos pads:** o que o firmware faz localmente por modo vs o que a app envia. Se nada
   for endereçável por MIDI, o feedback de hot cue/sampler no hardware é limitado — planejar
   o feedback no ecrã em consequência.
3. **Linhas "← Same as MIDI-IN":** testar quais mensagens MIDI OUT acendem quais LEDs
   (transporte, loops, cue).
4. **Vinyl mode:** comportamento real de CC 34/35 (MIDI-IN) vs `9n 17` (MIDI-OUT); confirmar
   que a unit obedece ao estado enviado pela app.
5. **Modo genérico:** unit como controladora MIDI com o djdeck como único software (sem
   rekordbox instalado/a correr) — inclusive utilities "force general MIDI".
6. **Áudio:** WASAPI 44.1 kHz (shared vs exclusive), latência medida, e o que acontece com
   faixas 48/96 kHz no caminho de playback.
7. **Jog:** taxa de mensagens delta durante scratch rápido (flood de notas?) e integração
   correcta dos deltas nos dois sentidos (platter vs borda).
8. **BEAT SYNC no release:** Semântica "sync ao soltar" vs a máquina de estados de sync do
   djdeck (DeckMasterState) — decidir se o djdeck imita o release ou usa press (decisão de
   UX, não de protocolo).

## 8. Efeito sobre artefactos existentes do djdeck

- **ROADMAP §"Fora do escopo":** ganha ponteiro para este documento (feito em 2026-12-29).
- **ROADMAP item "Hot cue persistente":** o escopo de hardware é A–H por deck (8), não A–P.
- **Spec Compact (`docs/superpowers/specs/2026-12-16-xdj-compact-dd400-design.md`) §10:**
  "Entrada MIDI do DDJ-400 — Incremento B" passa a ter contrato (§5) e checklist (§7); a
  decisão D6 ("linhas do browse tocáveis porque antes do MIDI não há outra forma de carregar")
  fica resolvida pelo mapeamento do rotary/LOAD (§6).
- **Key Lock (v0.7.8/9):** mantém-se só-software — confirmado que não há botão físico.
- **Coluna de FX do Compact (spec §5.4/5.5):** os grupos COLOR FX/X-PAD da anatomia XDJ-RX3
  são software-only; o hardware só aciona o Beat FX. Não construir caminho de hardware para
  COLOR FX.
- **Motor de áudio:** alvo 44.1 kHz para este controlador (§3).

## 9. Próximo passo natural (não iniciado)

Extrair a tabela MIDI completa (nota/CC → botão, por modo e SHIFT) do PDF
`DDJ-400_MIDI_Message_List_E1.pdf` para um artefacto machine-legível (ex.:
`tools/ddj400_midi_map.json`) com teste de paridade contra o PDF — é a entrada do
Incremento B, no mesmo padrão de codegen/fixture que o layout.json já usa. Só depois
escrever a camada `juce::MidiInput` consumindo esse mapa.
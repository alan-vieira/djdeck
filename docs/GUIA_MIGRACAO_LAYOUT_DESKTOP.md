# GUIA — Migração do Layout Desktop (sandbox `flexbox_juce` → `djdeck`)

> **Data:** 2026-12-23 · **Alvo:** projeto `djdeck` · **Fonte do design:** sandbox `D:\Documentos\MAIN\05_WORK\Projetos\Dev\flexbox_juce`
> **Objectivo:** guia completo para implementar no `djdeck` o layout desktop refinado (2 decks + mixer + browser), estudo feito em `juce::FlexBox`/`juce::Grid` no sandbox `flexbox_juce`.
> **Regra de inspiração (herdada do djdeck):** o rekordbox/Traktor são sempre **INSPIRAÇÃO pelo comportamento observado — NUNCA cópia ou portagem**. O mesmo critério vale para este layout.

---

## 0. Como usar este guia

1. **A fonte de verdade visual é o sandbox**, não este guia: os mockups `flexbox_juce/docs/mockups/*.html` (medidas e formas) + o `flexbox_juce/docs/HANDOFF.md` (decisões fechadas) + a **implementação de referência** funcional (`flexbox_juce/Source/layout/LayoutPanels.h` + `Source/components/*`), verificada por *pixel-diff* vs mockups e por testes off-screen.
2. Este guia **destila** esse material num só sítio (geometria, paleta, arquitectura FlexBox/Grid, pitfalls) **e mapeia-o sobre o que o djdeck já tem** (§7), incluindo as **divergências** entre o design-alvo e o modo Full actual do djdeck.
3. O djdeck tem um sistema de layout próprio (`Source/layout.json` → `tools/layout_codegen.py` → `Source/LayoutConfig.hpp`, mais `tools/figma_layout_generator.py` e o motor `Source/ResponsiveLayout.h`). **Decide na migração** se as novas medidas entram pelo `layout.json`/codegen (recomendado, mantém a fonte única) ou são fixadas nos componentes. Ver §7.3.
4. **Método de trabalho consagrado** (sandbox): *top-down* (primeiro as bandas → divisões → conteúdo interno); medidas exatas verificadas antes de desenhar; **TDD** (geometria testada off-screen antes do paint); portão por módulo = *build* + testes verdes; verificação visual por *snapshot* off-screen + *pixel-diff* vs mockup.

**Leitura recomendada antes de migrar:** `flexbox_juce/docs/HANDOFF.md` (na íntegra) + os mockups `02`–`11` + o código de referência `flexbox_juce/Source/layout/LayoutPanels.h`.

---

## 1. Geometria global — `MainLayout_Full` (1440 × 900, *full bleed*)

Três bandas verticais, **sem margens nem gaps** entre módulos (*full bleed*):

```
MainLayout_Full                     1440 × 900   (full bleed, sem gaps)
├── BigWaveformArea                 1440 × 232   y=0     (fixo)
│   ├── BigWaveform_deck1           1440 × 116
│   └── BigWaveform_deck2           1440 × 116
├── TopPerformanceArea              1440 × 274   y=232   (fixo)
│   ├── DeckPlayer1                  673 × 274   x=0     (flex)
│   ├── MixerStrip                    94 × 274   x=673   (FIXO — nunca encolhe)
│   └── DeckPlayer2                  673 × 274   x=767   (flex)
└── BrowserArea                     1440 × 394   y=506   (flex — absorve a sobra vertical)
    ├── Sidebar (Collection)         218 × 394   x=0     (fixa)
    └── TrackList (visão de faixas) 1222 × 394   x=218   (flex)
```

**Verificações (todas ✓):** `232 + 274 + 394 = 900` · `673 + 94 + 673 = 1440` · `218 + 1222 = 1440`.

**Decisões de geometria (fechadas):**
- *Full bleed* — sem margens laterais nem gap entre módulos.
- **Banda do meio:** deck | mixer | deck. O **mixer é FIXO em 94**; os **decks são `(W − 94)/2`** (encolhem abaixo do design, crescem acima). *Decisão do utilizador 2026-12-22: "manter o mix no tamanho normal e encolher os decks".*
- **Browser** absorve a sobra vertical (a banda de baixo é a única com `flex-grow` na coluna).

---

## 2. Especificação dos módulos (medidas-alvo)

> Convenção: medidas em px do **design 1440×900**. O interior visual de cada módulo é `paint()` (não é região FlexBox) — ver §4.3.

### 2.1 `BigWaveformArea` — 1440 × 232
- Duas *big waveforms* empilhadas: **116 + 116** (deck 1 em cima, deck 2 em baixo), **sem borda** entre elas.
- **Agulha (playhead) FIXA ao centro; o gráfico de onda é que rola/scrolla** (não inverter).
- Fundo por deck: deck1 `#262A33`, deck2 `#2A2633`; picos em tom acima do fundo; rótulo `DECK 1`/`DECK 2` + agulha `#F2F2F6`.
- Mockup: `03-module-bigwaveform.html`.

### 2.2 `TopPerformanceArea` — 1440 × 274
- *FlexBox* **row**: `DeckPlayer1 (flex) | MixerStrip (FIXO 94) | DeckPlayer2 (flex)`.
- Os três com a **mesma altura (274)**.
- Mockup: `04-module-top-performance.html`.

### 2.3 `DeckPlayerPanel` — 673 × 274 (pilha vertical / *column*)
| Módulo | L | A | Notas |
|---|---|---|---|
| Display | 673 | **40** (fixo) | colado em cima |
| Miniwaveform | 673 | **34** (fixo) | agulha **móvel** (playhead percorre a onda — `paint()`) |
| DeckControl | 673 | **200** (flex/resto) | 274 − 40 − 34 |

- **Deck 2:** Display e Miniwaveform **iguais ao deck 1** (nº "2", faixa do deck 2). O **DeckControl do deck 2 é INVERTIDO (não espelhado):** zona do jog à **esquerda**, pads à **direita**; o **interior de cada zona é igual** ao do deck 1.
- Mockups: `06-module-deckplayer.html`, `09-deckcontrol-deck2.html`.

### 2.4 `DeckControlPanel` — 673 × 200 (row)
- **Deck 1:** `Módulo_Pads (412, esq) | DeckZone/jog (261, dir)` — `412 + 261 = 673` ✓.
- **Deck 2:** ordem **invertida** (`DeckZone 261 esq | Pads 412 dir`), interiors iguais.
- Implementação de referência: *flex-grow* **proporcional 412 : 261** (`withFlex(412,1,0)` / `withFlex(261,1,0)`), basis 0 — assim as zonas escalam juntas com o deck.

### 2.5 `DisplayComponent` — 673 × 40 (duas fasquias) · mockup `07` v0.4
Distribuição esquerda → direita:

| Zona | Posição | Conteúdo |
|---|---|---|
| Nº do deck | canto sup. esquerdo | "1"/"2", branco, negrito |
| Capa do disco | centrada na altura | **31 × 31**, azul-petróleo `#1C3A47` c/ ponto preto `#0A0A0A` |
| Título | fasquia de cima | branco, negrito, *ellipsis* |
| Artista · BPM · tom | fasquia de baixo, esquerda | cinza `#A0A0A0` |
| **Respiro central** | centro | espaço vazio propositado |
| Tempos (decorrido · restante) | fasquia de baixo, meio-direita | restante cinza; **decorrido branco** |
| Botões | coluna direita (~94–96) | **BEAT SYNC** (topo, largo) + **GRID · MASTER** (baixo, lado a lado) |

- **Respiros (equilíbrio):** não amontoar à esquerda nem um vão único gigante — **3 respiros moderados via *flex spacers*, proporção 1 : 1 : 0.7**; BPM+tom como grupo, timer como grupo.
- Botões confirmados: **Beat Sync · Grid · Master** (sem Key Sync, sem key/pitch). Fundo `#141416`.
- **Em aberto (§9 Q1):** 2ª linha = **artista** (imagens) ou **álbum** (lista original)?

### 2.6 `MiniwaveformComponent` — 673 × 34
- Gráfico gerado pelo sistema + **agulha móvel** (playhead que percorre a onda). Agulha é `paint()`, não região FlexBox. Fundo `#10131C`, picos `#26314A`, agulha `#E8E8EC`.
- Mockup: `11-app-completo.html` (secção miniwave).

### 2.7 `PadsComponent` (HOT CUE) — dentro dos 412 × 200 · mockup `08`
- Rótulo **"HOT CUE"** (canto sup. esquerdo).
- Grelha **4 colunas × 2 fileiras = 8 pads**, **altura 44** cada (largura ~94 a encher as 4 colunas — **em aberto §9 Q2:** manter ~94 ou quadrados 44×44?). Gap ~6–8 (sandbox usa **7.5**).
- **Implementação de referência:** `juce::Grid` com `templateColumns = 4 × Fr(1)`, `templateRows = 2 × Px(44)`, `columnGap = rowGap = 7.5`. **Atenção:** `juce::Grid::Fr` só aceita **inteiros** — se precisares de razões fraccionárias, escala por um factor (ex.: ×10).
- **Em baixo da grelha:** faixa (~88 px) para **CONTROLOS DE EFEITOS + LOOP** — **detalhes por definir** (§9 Q3). Mockup actual: *placeholder* tracejado.
- Pads: *fill* `#101116`, borda `#34353D`, rótulo `#6F7079`.

### 2.8 `DeckZoneComponent` (jog + transporte + pitch) — 261 × 200 · mockup `08` v0.7+
- **CUE + PLAY:** círculos empilhados à **esquerda** do jog (CUE rebordo **laranja `#E8843A`** em cima; PLAY rebordo **verde `#4CAF6E`** em baixo), **descidos para a metade de baixo — base do PLAY alinhada com a base do jog**. Diâmetro real **em aberto** (§9 Q9; mockup usa ~30).
- **Jog — duas elipses concêntricas:** **fora 161×161**, **dentro 137×137** (anel de 12 px):
  - Fora: borda `#D5D5D6`, *fill* `#1B1B1B`. Dentro: borda `#8CACF2` (azul), *fill* `#000000`.
  - **CORTE:** na **borda da elipse de fora** — sector escuro/abertura que **gira com a levada (BPM)** (mockup: *conic-gradient* ~16°; tamanho **em aberto** §9 Q6).
  - **Retângulo vermelho:** no **anel entre as elipses**, ~15 px de largura, `#D0453A` — representa o **tempo da música** (**em aberto** §9 Q7: marcador fixo vs segmento de tempo decorrido).
  - **Centro (dentro de 137):** linha de cima **BPM, fonte 24** (branco, negrito); linha de baixo **"55.5% ±16", fonte 14** (±16 a verde `#7FD0A0`). **Em aberto** §9 Q8 (o que representa cada um, para nomear no código).
  - Tudo em `paint()` (elipses + textos) — não é região FlexBox.
- **Fader de pitch:** vertical, à **direita** do jog, **rail 2 px**; **Q (quantize)** no topo e **cadeado (key lock)** em baixo (azul `#5B9BD5`); cursor um pouco acima do centro.
- **261 está apertado:** CUE/PLAY ~45 + jog 161 + fader ~40 ≈ 246 (sobram ~15 px de vãos). **Em aberto** §9 Q4 (manter 261 ou alargar ~300 → pads cairiam para ~373?). **Em aberto** §9 Q5 (jog centrado vs deslocado para abrir sítio ao pitch).

### 2.9 `MixerStripComponent` — 94 × 274 · mockup `10` v0.2
Duas linhas: **linha de cima (3 colunas) + linha de baixo (crossfader)**. **SEM eixo central.**

| Elemento | Medida (px reais) |
|---|---|
| Colunas (canal · VUs · canal) | **40 · 14 · 40 = 94** |
| Knobs (TRIM · HIGH · MID · LOW · FILTER) | **21 px ⌀**, labels **fonte 9** por baixo (cinza); unidade ~32 px |
| Botão CUE (por canal, p/ fone) | **31 × 14**, texto **fonte 10** (azul `#2563C0`, texto branco) |
| Fader de volume | vertical, **rail 2 px**, **altura 46 px** |
| VU meters (2, um por canal) | **2 px** de largura cada; altura do topo do TRIM ao fim do label FILTER (~160 px); verde (base) → amarelo → vermelho (topo) |
| Crossfader | linha de baixo, horizontal, **trilho 2 px**, cursor ao centro, sem rótulos A/B |

- Ordem por canal (cima → baixo): **TRIM → HIGH → MID → LOW → FILTER → CUE → fader de volume**.
- Estrutura de referência: *column* `[ topRow (flex) | crossfader (fixo ~36.67) ]`; `topRow` = *row* `[ canal 40 | VUs 14 | canal 40 ]`. Fundo `#121214`.
- **Em aberto** §9 Q10 (altura da linha do crossfader, ~36–40 proposta).

### 2.10 `BrowserArea` — 1440 × 394 (y=506) · mockup `05`
- **Esquerda (218, fixa):** coleção + playlists — *sidebar* com *Collection, Playlists, Explorer, Devices, Histories, Recordings*. Fundo `#131419`.
- **Direita (1222, flex):** visão de faixas — colunas **Título · Artista · Álbum · BPM · Tempo · Tonalidade**.
- **Styling detalhado da sidebar/lista ainda não mockado a fundo** (faixas exemplo: *Freed From Desire*/Gala, *It's My Life*/Dr. Alban, *One More Time*/Daft Punk, *Hey Boy Hey Girl*/Chemical Brothers).

### 2.11 `TrackListComponent` — grelha de faixas
- Implementação de referência: **`juce::Grid` por linha** com 6 colunas fraccionárias **2.4 / 1.8 / 2 / 0.7 / 0.8 / 0.7** (Título · Artista · Álbum · BPM · Tempo · Key). Key em `#8CACF2`. Linhas pares `#14151A`, selecionada `#1E2A3A`, borda de linha `#1C1D22`.
- (No sandbox cada linha é um `TrackRowComponent` com o seu Grid; alternativa: um único Grid com `N×6` células.)

---

## 3. Paleta de cores (fonte: `flexbox_juce/Source/components/MockColors.h`)

> Cada cor foi lida do CSS dos mockups. `MockColors.h` é a fonte de verdade única das cores — replica-o (ou faz pontar o djdeck para ele) em vez de espalhar hex pelos componentes.

| Uso | Cor (hex) |
|---|---|
| Fundo app / módulos | `#0E0F12` · `#121214` · `#131419` · `#1B1B1B` · `#202127` |
| Fundo bigwave deck1 / deck2 | `#262A33` / `#2A2633` |
| Picos bigwave deck1 / deck2 | `#3A4152` / `#443A52` |
| Texto principal / secundário / rótulos | `#FFFFFF` · `#A0A0A0` / `#9A9BA3` · `#6F7079` |
| Separadores (hairline / forte) | `#23242C` / `#2C2D34` |
| Agulha bigwave / rótulo onda | `#F2F2F6` / `#6F7F9A` |
| Miniwaveform picos / agulha | `#26314A` / `#E8E8EC` |
| Display: fundo / capa / ponto | `#141416` / `#1C3A47` / `#0A0A0A` |
| Display: botões fundo / borda / texto | `#26262B` / `#3A3A42` / `#B0B0B6` |
| CUE (mixer) / Q + cadeado (pitch) | `#2563C0` / `#5B9BD5` |
| Jog: borda fora / fill fora / borda dentro / fill dentro | `#D5D5D6` / `#1B1B1B` / `#8CACF2` / `#000000` |
| Jog: corte / retângulo vermelho / % cinza / % verde | `#14151A` / `#D0453A` / `#C8C9D0` / `#7FD0A0` |
| CUE (deck, laranja) / PLAY (deck, verde) | `#E8843A` / `#4CAF6E` |
| CUE/PLAY fundo (deck) | `#241A12` / `#14231A` |
| Pitch rail / cursores (pitch / mixer) | `#3A3B42` / `#B9BAC2` / `#C2C3CB` |
| Pads: fill / borda / rótulo | `#101116` / `#34353D` / `#6F7079` |
| Mixer: knobs fill / borda / ponteiro / label | `#2A2B31` / `#3C3D45` / `#E8E8EC` / `#9A9BA3` |
| VU: base → meio → topo | `#3FAE5A` → `#46B45F`/`#E0B83E` → `#D05038` |
| Browser: grupo sidebar / item / selecionado | `#6F7079` / `#C8C9D0` / `#2563C0` |
| Tracklist: cabeçalho / linha / par / selecionada / borda | `#8B8C94` / `#C8C9D0` / `#14151A` / `#1E2A3A` / `#1C1D22` |
| Coluna Key | `#8CACF2` |

---

## 4. Arquitectura FlexBox / Grid (o acordo inicial)

> **Princípio (HANDOFF §1/§8 + tutorial oficial):** todo o layout usa `juce::FlexBox`/`juce::Grid` **aninhados** — nada de `setBounds` manual nem aritmética de geometria pura nos componentes de layout. Cada contentor é um `juce::Component` cujo `resized()` corre o **seu próprio** FlexBox/Grid.

### 4.1 Árvore de contentores (referência `flexbox_juce/Source/layout/LayoutPanels.h`)

```
MainComponent (Column)
├── BigWaveformArea   (Column: deck1 flex | deck2 flex)
├── TopPerformanceArea (Row: deck1 flex | Mixer 94 FIXO | deck2 flex)
│   └── DeckPlayerPanel (Column: Display 40 | Mini 34 | DeckControl flex)  ×2
│       └── DeckControlPanel (Row: Pads 412 | DeckZone 261 — deck2 inverte)
│           ├── PadsComponent      (Grid 4×2)
│           └── DeckZoneComponent  (paint: jog/CUE/PLAY/pitch)
└── BrowserArea (Row: Sidebar 218 FIXA | TrackList flex)
    └── TrackListComponent (Grid 6 colunas por linha)
```

### 4.2 Convenção *flex* (equivalente CSS)

| Intenção | `juce::FlexItem` |
|---|---|
| Item **FIXO** (não cresce/encolhe; *basis* = tamanho no eixo principal) | `.withFlex(0, 0, <basis>)` |
| Item **FLEX** (cresce/encolhe, basis 0 — divide a sobra) | `.withFlex(1, 1, 0)` |
| **Divisão proporcional** (razão do design) | `.withFlex(<razão>, 1, 0)` — ex. pads `withFlex(412,1,0)`, zone `withFlex(261,1,0)` |

- `FlexBox`: `flexDirection` (row/column), `alignItems` (stretch), `justifyContent` (flexStart), `items.add(...)`, `performLayout(getLocalBounds())`. **Não existe `add()`** — usa-se `items.add(...)`.
- `Grid`: `templateColumns`/`templateRows` (`Array<TrackInfo>`), `TrackInfo(Px)` / `TrackInfo(Fr)`, `columnGap`/`rowGap`, `items.add(GridItem(comp).withRow(..).withColumn(..))`, `performLayout(getLocalBounds())`. **`Fr` só aceita inteiros.**

### 4.3 O que é `paint()` (não FlexBox)
BigWaveform (agulha fixa ao centro + onda que rola), Miniwaveform (agulha móvel), **Jog** (elipses 161/137 + corte a girar com o BPM + retângulo vermelho + textos BPM/%), VU meters, cursores de faders/crossfader, ponteiros de knobs, pitch rail. **Geometria/estrutura = FlexBox/Grid; conteúdo desenhado = `paint()`.**

### 4.4 Armadilhas FlexBox/Grid (apanhas no sandbox — não repetir)
1. **Um contentor que corre FlexBox/Grid PRECISA de `addAndMakeVisible` nos filhos** — senão o FlexBox *dimensiona* mas o JUCE **não pinta** (no sandbox o mixer ficou todo a preto até acrescentar isto; apanhado por *pixel-diff*).
2. `juce::Grid::Fr` **só aceita inteiros** — razões `.x` escalam por um factor (×10).
3. O **Grid posiciona filhos em *bounds* inteiros** — ao trocar geometria `.5`/fraccionária por Grid esperas *diffs* sub-pixel (intrínsecos, não são bugs).
4. `setSize()` **off-screen dispara `resized()`** — é assim que o layout se testa sem janela (ver §8).

---

## 5. Modelo de responsividade

- **Mixer FIXO em 94**; **decks = `(W − 94)/2`** (encolhem abaixo do design 1440, crescem acima). *Decisão do utilizador 2026-12-22.*
- **Browser** (TrackList) absorve a sobra horizontal; **DeckControl** e **Browser** absorvem a sobra vertical.
- **Piso de janela:** no sandbox final é **1024 × 640** (`minAppWidth/minAppHeight`). *Nota:* começou em 1366×768, mas isso é o tamanho de um netbook pequeno — sem margem para redimensionar nesse ecrã; baixou-se para 1024×640 para poder explorar o encolher. **Decide o piso do djdeck** (§9 Q11) — o djdeck já tem piso próprio no motor responsivo (escala global só abaixo de 1280×768, piso 0.75 — ver `DOCUMENTACAO_LAYOUT_UI.md` §0.1).
- **Auto-ajuste ao ecrã no arranque:** o sandbox lê `juce::Desktop::getInstance().getDisplays().getPrimaryDisplay()->userBounds` (JUCE 9: `userBounds` substitui o antigo `usableArea`, é `Rectangle<float>`, exclui a taskbar) e limita o tamanho inicial (e o final, pós-compensação de decoração) à área útil — assim a janela não nasce fora do ecrã em monitores pequenos.
- **Limites de janela:** `setResizeLimits(minW, minH, maxW, maxH)`. **Em Win32 os limites incluem a decoração** (title bar + bordas); o design mede a **área de conteúdo**, por isso o `Main.cpp` mede a decoração depois de apresentada (`MessageManager::callAsync`) e compensa o tamanho inicial.
- **⚠ No JUCE, redimensionar NÃO vem por defeito:** `ResizableWindow`/`DocumentWindow` precisam de **`setResizable(true, false)`** (o 2º arg `false` → `ResizableBorderComponent` à volta de **todas** as bordas; `true` só no canto inferior direito). `setResizeLimits` **só fixa mín/máx** — sem `setResizable` a janela não arrasta nem mostra o cursor ↔/↕. (`juce_ResizableWindow.h`: *"By default resizing isn't enabled"*.)
- **⚠ Botão X de `DocumentWindow`:** o default de `closeButtonPressed()` é só `jassertfalse` (**não fecha nada**). Para uma app centrada numa janela, subclassifica e faz `closeButtonPressed() override { juce::JUCEApplicationBase::quit(); }`, deixando o `shutdown()` apagar a janela.

---

## 6. Pitfalls da API JUCE 9.0.5 (verificados no vendor tree — não repetir de memória)

Do `HANDOFF.md` §11 + sessão de migração (todos confirmados em `Builds/_deps/juce-src/`):

1. `juce::Rectangle`/`Point` vivem em **`juce_graphics`** (`juce_graphics/geometry/`), **não** em `juce_core`.
2. `jmin`/`jmax` estão dentro de **`namespace juce`** — fora dele exige `juce::jmin`/`juce::jmax`.
3. `Rectangle::getBottom()`/`getRight()` são **bordas exclusivas** (`pos.y + h` / `pos.x + w`), não o último pixel.
4. Tradução de rects: `translated(dx, dy)` / `operator+(Point)` — **não existe `withTranslated`**.
5. `String(const char*)` usa `CharPointer_ASCII` (`jassert` para bytes > 127): literais acentuados exigem **`juce::String::fromUTF8(u8"...")`** + compilador `/utf-8`. (Isto já quebrou rótulos no djdeck uma vez — ver CHANGELOG v0.8.x / teste `tests/test_ui_utf8.cpp`.)
6. `WIN32_EXECUTABLE` é **propriedade de target** (`set_target_properties(... WIN32_EXECUTABLE FALSE)`), **não** keyword do `add_executable`.
7. `juce::FileOutputStream` **não tem `isOpen()`** — confirma o resultado pelo ficheiro (`existsAsFile()` + `getSize() > 0`).
8. **Most vexing parse:** `FileOutputStream file (File(path))` lê-se como declaração de função — usa **chaves**: `FileOutputStream file { File(path) }`.
9. **MSVC C3493:** lambda com captura explícita `[&g]` que usa outras variáveis falha — usa **`[&]`** (captura implícita por referência).
10. **`juce::Desktop::Listener` NÃO existe** no JUCE 9 — só `FocusChangeListener` e `DarkModeSettingListener`; `displayConfigurationChanged` não existe.
11. **`Displays::Display`:** os antigos `area`/`usableArea` (`Rectangle<int>`) foram substituídos por **`logicalBounds`/`userBounds`** (`Rectangle<float>`). `getPrimaryDisplay()` devolve `const Display*`.
12. **Largura de texto:** `juce::Font::getStringWidth` não existe — usa **`juce::GlyphArrangement::getStringWidthInt(font, text)`** (`juce_GlyphArrangement.h`).
13. `addPieSegment(x,y,w,h,...)`: `(x,y)` = canto superior esquerdo do *bounding box*; ângulo 0 = top-centre, horário. `juce::Colour::fromRGBA(r,g,b,a)` é o caminho não-depreciado.
14. `PNGImageFormat::writeImageToStream` (o `Image` **não** tem `writeToPNG`).
15. **JUCE 9 FixBox/Grid:** `FlexBox::performLayout(Rectangle<int>)`; `Grid` com `TrackInfo(Px)`/`TrackInfo(Fr)`; `GridItem(comp).withRow(StartAndEndProperty).withColumn(...)`.

---

## 7. Mapeamento sobre o djdeck (integração)

### 7.1 O que o djdeck já tem (relevante para o layout)

**Componentes existentes** (`djdeck/Source/`): `BigWaveformComponent` / `BigWaveformsComponent`, `DeckComponent` (+ `DeckHeaderComponent`, `DeckHeaderLayout.h`), `ChannelStripComponent`, `MixerComponent`, `CrossfaderComponent`, `VUMeterComponent`, `MiniWaveformComponent`, `PlaylistComponent` (+ `PlaylistColumns`), `CamelotKeyComponent`, `BeatJumpComponent`, `RekordboxLookAndFeel`, `SettingsDialog`, etc.

**Sistema de layout existente:**
- **`Source/layout.json`** — fonte da verdade para valores numéricos/cores/proporções/regras de espelhamento.
- **`tools/layout_codegen.py`** — converte o JSON em `Source/LayoutConfig.hpp` (`constexpr`/`inline const`) em build-time (target `djdeck_layout_codegen`). Zero parsing em runtime.
- **`tools/figma_layout_generator.py`** — fonte única da geometria dos **dois modos** (Full e Compact); emite `responsiveSpec` (geometria de referência) + frames Figma.
- **`Source/ResponsiveLayout.h`** — motor comum dos dois modos (**funções puras**, testáveis): `responsive::metricsFor(w,h)`, `responsive::full(m)`, `responsive::compact(m)`. Regra híbrida: regiões fluidas esticam; controlos (jog, pads, knobs, faders) mantêm tamanho; escala global só abaixo de 1280×768 (piso 0.75). **No Full, o mixer nunca encolhe** (é o mixer do DDJ-400) — os decks repartem a sobra. *Isto já coincide com a decisão do sandbox (mixer fixo, decks encolhem).*
- **`Source/DeckLayout.h`** — geometria interna do deck (híbrido: FlexBox para pads-vs-controlBlock + `setBounds` para jog/pitch/CUE/PLAY). Medidas Figma actuais (ver §7.2).
- **Gate de teste:** `tests/test_responsive_layout.cpp` compara a geometria do motor com a fixture `responsiveSpec` (saída exacta do gerador) — se o motor divergir 1 px do Figma, falha.
- **Doc actual:** `docs/DOCUMENTACAO_LAYOUT_UI.md` (referência da release v0.7.1; §10 = migração JUCE 9; §11 = estado actual vs alvo).

### 7.2 Divergências: design-alvo (sandbox/mockups) vs modo Full actual do djdeck

> **Isto é o cerne da migração.** O design-alvo (mockups refinados + sandbox) **não coincide** com o modo Full presente do djdeck (baseado em Figma). Tens de **decidir, módulo a módulo, que medidas ganham** e actualizares `layout.json`/`ResponsiveLayout.h`/`DeckLayout.h` em conformidade.

| Módulo / medida | **Alvo (sandbox/mockups)** | **Full actual (djdeck / DeckLayout.h)** | Nota |
|---|---|---|---|
| Largura do deck | **673** = (1440−94)/2 | **654** | O djdeck Full usa 654; o alvo derivá de (W−mixer)/2 |
| Altura do deck / TopPerformance | 274 | 274 | ✓ coincide |
| Display / Header altura | **40** | **46** (header Figma) | Diverge |
| Miniwaveform altura | 34 | 34 | ✓ coincide |
| Seek bar na base do deck | **não existe** | **39** | O djdeck tem seek bar; o alvo não — decidir se mantém |
| DeckControl altura | **200** (=274−40−34) | **~155** (=274−46−34−39) | Deriva do header/seek bar diferentes |
| Jog | **fora 161 / dentro 137** | **137** (quad) | O alvo tem anel de 12 px (161 fora, 137 dentro) |
| Pads | 4×2, **~94×44**, gap **7.5** | 4×2, **87×44**, gap **4** | Largura + gap divergem |
| Zona pads | **412** | (varia — controlBlock+pads) | Alvo: 412:261 proporcional |
| Zona jog/deck | **261** | (varia) | Alvo: 412:261 proporcional |
| Pitch slider | rail 2 px, Q/cadeado | **30×165** | Verificar largura/altura no alvo |
| Mixer largura | **94** (fixo) | (mixer DDJ-400, não encolhe) | Alinhado no princípio (fixo); confirmar 94 |
| Browser sidebar | **218** (fixa) | (verificar no layout.json) | — |
| Piso de janela | **1024×640** (sandbox final) | escala global <1280×768, piso 0.75 | Modelos diferentes — alinhar (§9 Q11) |

**Recomendação:** trata o **alvo (sandbox/mockups) como especificação de design** e o `layout.json`/Figma como a **fonte numérica a actualizar**. Depois de fechares as decisões (§9), reflection no `layout.json` (bloco `responsive` / medidas do deck), regenera (`python tools/layout_codegen.py` + `figma_layout_generator.py`) e deixa o gate `test_responsive_layout.cpp` validar.

### 7.3 Estratégia de migração (opções)

- **(A) Actualizar `layout.json` + codegen (recomendado):** move as medidas-alvo para o JSON (fonte única), regenera `LayoutConfig.hpp`, e ajusta `ResponsiveLayout.h`/`DeckLayout.h` para consumir os novos valores. Mantém a filosofia "nenhuma geometria à mão no C++" + o gate Figma↔C++. **Requer** regenerar/actualizar também os frames do Figma (`figma_layout_generator.py`) para o `responsiveSpec` continuar a casar.
- **(B) Fixar nas componentes:** escreve as medidas directamente nos componentes FlexBox (como no sandbox `LayoutPanels.h`). Mais simples/irecto, mas **duplica** a fonte da geometria (JSON vs C++) e enfraquece o gate — só recomendado se decidires abandonar o pipeline Figma/codegen para este layout.
- **(C) Híbrido:** estrutura/proporções via FlexBox/Grid nos componentes (padrão sandbox) + **valores numéricos** (cores, medidas-chave) via `LayoutConfig.hpp` (codegen). Combina a clareza do sandbox com a fonte única do djdeck. **Costuma ser o melhor compromisso.**

> O sandbox `flexbox_juce` é a **referência de implementação** do padrão FlexBox/Grid aninhado (§4) — podes portar a **estrutura** dos contentores (`LayoutPanels.h`) e dos componentes de pintura, adaptando as medidas às que fechares em §7.2/§9.

---

## 8. Testes e verificação (portões)

O sandbox usou dois gates complementares — replica-os:

### 8.1 Testes de layout **off-screen** (geometria estrutural)
Padrão do `flexbox_juce/tests/LayoutTests.cpp` (Catch2): instancia os contentores **reais**, faz `setSize(...)` (dispara `resized()` → FlexBox/Grid `performLayout`) e **asserе os *bounds* dos filhos** via `getChildComponent(i)` — **sem janela**. Exemplos de invariantes a asserar:
- Bandas: `232 / 274 / browser-flex`; `673 / 94 / 673`; `218 / 1222`.
- Pilha do deck: `40 / 34 / 200`; DeckControl `412 / 261` (+ deck2 inverte).
- Responsividade: em várias larguras (ex. 1540/1200/1366/1024), mixer **94 fixo** + decks `(W−94)/2`.
- **TDD:** RED primeiro (asserção/stub que falha) → implementação → GREEN; **controlo negativo** (asserção deliberadamente errada → `exit != 0`) para provar que o gate falha quando deve.

### 8.2 *Snapshot* off-screen + *pixel-diff* (fidelidade visual)
O `flexbox_juce/Source/Main.cpp` tem um modo `--snapshot <caminho.png> [--snapshot-size WxH]` que renderiza o `MainComponent` **off-screen** para PNG (`juce::PNGImageFormat::writeImageToStream`). Comparas o PNG com o mockup esperado por *diff* de pixels (PIL/numpy):
- **Pixel-idêntico** = geometria reproduzida exactamente.
- *Diffs* sub-pixel em pads/mixer/tracklist são **intrínsecos** (Grid/FlexBox posicionam em inteiros vs geometria `.5`) — confirma por *vision* que estão visualmente correctos.
- **Renderiza em vários tamanhos** (`--snapshot-size 1366x768`, `1600x1000`, …) para verificar a responsividade a olho (sem cortes/sobreposições).

### 8.3 Portão por módulo
**Build (app + testes) exit 0 + testes verdes** antes de avançar para o módulo seguinte. *Top-down*: bandas → divisões → conteúdo interno.

---

## 9. Questões em aberto (resolver antes/depois durante a migração)

**Do `HANDOFF.md` §7 (design):**
1. **Display:** 2ª linha — **artista** (imagens) ou **álbum** (lista original)?
2. **Pads HOT CUE:** largura ~94 (enchem 4 colunas) ou quadrados 44×44?
3. **Efeitos + loop** (faixa em baixo dos pads): quantos controlos de efeitos? Quais controlos de loop (tamanho, in/out, reloop)?
4. **Módulo do deck (261):** mantém apertado ou alarga para ~300 (pads → ~373)?
5. **Jog:** centrado no módulo (50 px de cada lado) ou deslocado para abrir sítio ao pitch?
6. **Corte do jog:** abertura na borda (sector escuro ~16°) confirmada? Tamanho final?
7. **Retângulo vermelho do jog:** marcador fixo ou segmento que indica tempo decorrido?
8. **"55.5%" e "±16"** no centro do jog: o que representa cada um (para nomear no código)?
9. **CUE/PLAY do deck:** diâmetro real?
10. **Mixer:** altura da linha do crossfader (~36–40 proposta)?
11. **Mockup 11 (app completo):** refazer fielmente aos módulos refinados, ou avançar (o scaffold avançou sem ele)?

**Próprios da migração (novos):**
12. **Seek bar do deck** (39 px no djdeck Full, inexistente no alvo): mantém-se no novo layout? (Afecta a altura do DeckControl: 200 vs ~155.)
13. **Piso de janela / escala:** qual o modelo do djdeck — piso fixo (ex. 1024×640) ou escala global abaixo de um limiar (actual: <1280×768, piso 0.75)? Alinhar com `ResponsiveLayout.h`.
14. **Fonte da verdade numérica:** actualizar `layout.json`+codegen (opção A/C §7.3) ou fixar nos componentes (B)? Se A/C, regenerar Figma/`responsiveSpec` + manter o gate `test_responsive_layout.cpp` a passar.
15. **Coexistência Full/Compact:** o djdeck tem dois modos (Full e Compact/XDJ). Esta migração é só do **Full/desktop**; o Compact fica como está (por ora)?
16. **Modo tablet** (mockup `12-modo-tablet.html`, ainda **não implementado** no sandbox): effort futuro separado — barra de guias + decks em cima + módulo da guia em baixo, **sem** big waveforms/mixer vertical. Não bloqueia a migração desktop.

---

## 10. Ordem de implementação recomendada (*top-down*, com portões)

1. **Frame + bandas** (`MainComponent` column: BigWaveform 232 | TopPerformance 274 | Browser flex) + testes de geometria das bandas. *Gate: build + testes.*
2. **TopPerformanceArea** (deck | mixer 94 | deck) + responsividade (decks `(W−94)/2`). *Gate.*
3. **DeckPlayerPanel** (Display 40 | Mini 34 | DeckControl 200). *Gate.*
4. **DeckControlPanel** (Pads 412 | DeckZone 261; deck2 inverte) + **PadsComponent** (`Grid` 4×2). *Gate.*
5. **DeckZoneComponent** (`paint()`: jog 161/137 + corte + retângulo vermelho + CUE/PLAY + pitch). *Gate + snapshot/vision.*
6. **DisplayComponent** (fasquias + respiros 1:1:0.7 + botões) + **MiniwaveformComponent** (agulha móvel). *Gate.*
7. **BigWaveformArea** (2×116, agulha fixa). *Gate + snapshot.*
8. **MixerStripComponent** (colunas 40|14|40, knobs, VU, crossfader). *Gate + snapshot.*
9. **BrowserArea** (sidebar 218 | TrackList) + **TrackListComponent** (`Grid` 6 colunas). *Gate.*
10. **Responsividade + auto-ajuste ao ecrã** (`setResizable(true,false)`, `setResizeLimits`, `userBounds`, compensação de decoração Win32) + snapshots em vários tamanhos. *Gate.*
11. **Polish:** paleta centralizada (`MockColors.h` ou `RekordboxColours.h`/`layout.json`), *look and feel*, *pixel-diff* final vs mockups.

> Começa pelos módulos com **menos questões em aberto** (Bandas, TopPerformance, DeckPlayer, Browser) e deixa os que dependem de §9 (Pads largura, Jog, Efeitos/loop, Display 2ª linha) para quando as decidires — ou avança com as propostas e ajusta.

---

## 11. Referências

**Sandbox `flexbox_juce` (fonte do design + implementação de referência):**
- `docs/HANDOFF.md` — decisões fechadas, geometria, pitfalls, questões (§7).
- `docs/mockups/*.html` — design (fonte de verdade visual): `02` frame, `03` bigwaveform, `04` top-performance, `05` browser, `06` deckplayer, `07` display, `08` deckcontrol, `09` deckcontrol-deck2, `10` mixerstrip, `11` app-completo (esquemático), `12` modo-tablet (futuro).
- `Source/layout/LayoutPanels.h` — contentores FlexBox/Grid de referência.
- `Source/components/*` — folhas visuais (`MockColors.h`, `WaveformComponents`, `DisplayComponent`, `DeckControlComponents`, `MixerStripComponent`, `BrowserComponents`).
- `tests/LayoutTests.cpp` — padrão de testes off-screen (§8.1).
- `Source/Main.cpp` — modo `--snapshot` (§8.2) + auto-ajuste ao ecrã + `setResizable` + `closeButtonPressed`.

**djdeck (alvo):**
- `docs/DOCUMENTACAO_LAYOUT_UI.md` — referência de layout actual (v0.7.1); §0 `layout.json`/codegen; §0.1 `figma_layout_generator.py`; §0.2 `ResponsiveLayout.h`; §10 migração JUCE 9; §11 estado actual vs alvo.
- `Source/layout.json` + `tools/layout_codegen.py` + `tools/figma_layout_generator.py` — pipeline de geometria.
- `Source/ResponsiveLayout.h`, `Source/DeckLayout.h`, `Source/DeckHeaderLayout.h`, `Source/RegionLayouts.h`, `Source/MixerLayout.h` — motor + geometrias actuais.
- `tests/test_responsive_layout.cpp` — gate Figma↔C++ (`responsiveSpec`).

**JUCE:**
- Tutorial oficial — *Responsive GUI layouts using FlexBox and Grid*: <https://juce.com/tutorials/tutorial_flex_box_grid/>
- `juce::FlexBox` / `juce::FlexItem` / `juce::Grid` / `juce::GridItem`: <https://docs.juce.com/master/classjuce_1_1FlexBox.html>
- Inspiração visual: comportamento observado no rekordbox e Traktor (**NUNCA copiar/portar**).

---

*Fim do guia. A migração do código é executada pelo utilizador; este documento é a especificação + mapa de integração + pitfalls para a fazer.*

## Estado final da migracao (2026-12-25)

Fases executadas e commitadas em `main` (djdeck):

| Fase | Conteudo | Commit |
|---|---|---|
| 1 | fonte numerica layout.json -> codegen -> motor -> gate | f0b54ad |
| 2 | bandas raiz em producao + snapshot off-screen | 24cf7cf, 2abacaf |
| 3 | interior do deck (pilha 40/34/200, zonas 412:261) | f44d3df, a72b999, bfea86c |
| 4 | Display 40 (mock 07) | c0b21f6 |
| 5 | Mixer 94 (mock 10, VU central) | 771ff5b, d0fdc9b |
| 6 | Browser (sidebar mock 11; tracklist colunas + zebrado) | 896f487 |
| 7 | big waveforms 2x116 | CANCELADA por decisao do utilizador (waveforms mantem azul) |
| 8 | janela auto-ajustavel + gate de pixels multi-tamanho | 80935ee |
| 9 | paleta centralizada (MockColors.h) + docs | (este commit) |

Notas operacional:

- O snapshot off-screen (`--snapshot`) nao reflete fielmente o TreeView da
  sidebar (wrapper/clip stale fora da janela real); a confirmacao visual e'
  no desktop. O gate de pixels (`tools/check_layout_snapshots.py`) gateia o
  que o snapshot pinta de facto (mixer distinto, knobs presentes, sidebar
  #131419).
- Paleta completa da tracklist (linhas do mock) exige renderer proprio do
  Table; o zebrado/selecao atuais usam MockColors. Opcional.
- O botao "Adicionar faixa" flutua no rodape da tabela (nao existe no
  sandbox); mantido por funcionalidade (importar faixas).

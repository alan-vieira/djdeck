# XDJ Compact + Full responsivo para DDJ-400 — Design

> **Data:** 2026-12-17
> **Estado:** gate do Figma **PASSADO** — os 5 frames foram gerados pelo plugin
> local e verificados visualmente. Implementação C++ por iniciar.
> **Referência visual:** Figma `W3Bup5XbRVyM5wH52Ir5Mn`, página
> `Responsivo + Compact`, 5 frames (`Full 1280x768 — responsivo`,
> `Full 1024x600 — responsivo`, `Compact 1452x813 — performance`,
> `Compact 1452x813 — browse`, `Compact 1024x600 — performance`).
> **Fonte única da geometria:** `tools/figma_layout_generator.py` — emite o
> plugin do Figma **e** o fragmento para `Source/layout.json` a partir da
> mesma geometria calculada.
> **Spec de origem:** `docs/references/xdj-rx3-nexus-compact-screen.md`
> **Plano de implementação:** E1 (motor) → E2 (Full responsivo) → E3 (Compact).

---

## 1. Objectivo

Duas telas para o djdeck, com um motor de layout comum:

- **Full** — o layout actual, tornado **responsivo híbrido**.
- **Compact** — uma tela reduzida para ecrãs pequenos (PC/tablet), com a
  anatomia do **XDJ-RX3 / Nexus DJ**, pensada para o **DDJ-400** (que não
  tem ecrã nem toque: a tela é software, o controlador é o hardware).

O Compact não é o Full encolhido. São duas anatomias distintas que partilham
o motor de medição e escala.

## 2. Problema

O DDJ-400 é um controlador de 2 canais, sem ecrã. A interface vive num PC ou
tablet. O rekordbox exige 1280×768 no mínimo; o djdeck actual está desenhado
para 1452×813 e **transborda** quando a janela é menor (`Source/layout.json`
tem a biblioteca fixa a 1452px).

Duas tentativas de resolver, e porquê falham:

| Tentativa | Porque não chega |
|---|---|
| Escalar tudo uniformemente | A 1024×600 os controlos ficam ilegíveis (jog de 102px → 80px, knob de 20px → 17px) e o texto não cabe |
| Deixar o utilizador redimensionar livremente | Perde a referência visual: o djdeck é uma cópia pixel a pixel do Figma, e a captura de verificação depende disso |

## 3. Referência

**XDJ-RX3** é a referência primária de anatomia: é o modelo de hardware com
ecrã táctil da mesma família. O **Nexus DJ** é a referência visual da
software — a sua interface é "inspirada em XDJ" e a anatomia foi medida a
partir de uma captura de 1920×1200 (ver `docs/references/`).

Factos que condicionam o desenho:

- O DDJ-400 **não tem ecrã nem painel táctil**. Tudo o que é preciso de toque
  passa a ser software.
- O **X-PAD** é uma superfície táctil no RX3/Nexus ("touch or slide your
  finger on X-PAD"). Como a tela do Compact é tocável, o X-PAD entra no
  Compact: **é a capacidade que o DDJ-400 não tem e que a tela lhe dá**.
- O mixer é fixo no DDJ-400 (2 canais, knobs de propriedade fixa) → no Compact **não há
  mixer**: a coluna de efeitos substitui-o.

## 4. Decisões

| # | Decisão | Razão |
|---|---|---|
| D1 | Dois layouts separados, **um motor comum** | Compact não é o Full encolhido; a anatomia é outra |
| D2 | Full **responsivo híbrido**: regiões fluidas esticam, controlos mantêm tamanho, escala global só abaixo de 1280×768 | Reduz a área útil sem encolher o que se usa com os dedos |
| D3 | Compact: **duas big waveforms empilhadas** no topo, **dois decks lado a lado** em baixo, só leitura | Maximiza a informação musical no ecrã pequeno |
| D4 | Compact: **sem jog, sem play/cue, sem pitch, sem pads, sem mixer** | O DDJ-400 tem jog/pitch/faders próprios; duplicar no ecrã rouba espaço ao que o ecrã faz melhor |
| D5 | Browse **sobe por cima** da linha dos decks; as big waveforms continuam visíveis | O browse é uma tarefa momentânea; não pode empurrar o que se está a tocar |
| D6 | Clicável = **só a barra** (excepção: as linhas do browse) | Sem ecrã táctil no controlador, tocar no ecrã enquanto se dj-mixa é perigoso; as linhas do browse precisam de ser tocáveis porque **antes do MIDI não há outra forma de carregar uma faixa** |
| D7 | O X-PAD entra no Compact | É superfície de toque — a capacidade que o DDJ-400 não tem |
| D8 | Frames do Figma **antes** de qualquer código C++ | A geometria é a decisão; o código é a consequência |

## 5. Anatomia do Compact (geometria verificada)

Referência 1452×813. Todas as medidas em píxeis do canvas.

| Secção | x | y | w | h | Fração da altura |
|---|---|---|---|---|---|
| Barra de navegação (`modebar`) | 0 | 0 | 1452 | 43 | 0,053 |
| Sub-barra de estado (`statusbar`) | 0 | 43 | 1452 | 41 | 0,051 |
| Big waveforms (`bigwaveforms`) | 0 | 84 | 1452 | 468 | 0,503 |
| Coluna de FX (`fxcolumn`) | 1267 | 84 | 185 | 468 | — |
| Faixa de efeitos (`fxband`) | 0 | 552 | 1452 | 58 | 0,071 |
| Rodapé dos decks (`deckfooter`) | 0 | 610 | 1452 | 203 | 0,250 |

### 5.1 Barra de navegação (43px)

`SOURCE` · `BROWSE` · `TAG LIST` · `PLAYLIST` · `SEARCH` · `MENU` à esquerda,
depois a marca `djdeck`; à direita o selo `ALPHATHETA CORPORATION  DDJ-400`,
os modos `DECKS / MIXER / PADS`, o relógio e o botão `INFO`.

### 5.2 Sub-barra de estado (41px)

`REMAIN` com barra de progresso, `VINYL 1`, `VINYL 2`.

### 5.3 Big waveforms (468px, duas empilhadas)

Cada waveform ocupa 234px de altura, com o bloco de informação do deck à
esquerda (`DECK n`, `USB1`, key, compassos) e a faixa de cor bege (`#F1E4CD`)
tipográfica do Nexus. A largura das waveforms é `w − 2×(bloco de informação +
margem)`, com o bloco a `infoBlockWidthFraction = 0,121875` da largura.

### 5.4 Coluna de FX (185px, à direita)

`BEAT FX` · `COLOR FX` · `CH SELECT` · `FX LEVEL` · `BPM` · `TIME` · `BEAT` ·
`ZOOM` · `GRID`. O passo vertical é **derivado da altura** da coluna
(`(h − 20) / n`), não fixo: com passo fixo os três últimos itens caíam fora
da coluna a 1024×600.

### 5.5 Faixa de efeitos (58px)

Três grupos lado a lado: `COLOR FX` (SPACE, DUB ECHO, CRUSH, SWEEP, NOISE,
FILTER), `BEAT FX` (FLANGER, PHASER, ROLL, TRIPLE ROLL, HELIX, MOBIUS, DELAY)
e **X-PAD** (1/16, 1/8, 1/4, 1/2, 3/4, 1, 2, 4). A largura do botão é
`(larguraDoGrupo − 12) / n`, **sem piso**: um piso de 52px fazia os dois
grupos sobreporem-se a 1024×600.

### 5.6 Rodapé dos decks (203px, dois blocos lado a lado)

Cada bloco tem 726px (metade da largura). Conteúdo, por ordem:

1. `DECK` + número em círculo laranja.
2. Título (truncado ao espaço livre antes da key) e key `8A`/`11A`.
3. Artista.
4. `TRACK n`, `CONTINUE`, `QUANTIZE`, `A.HOT CUE`, `AUTO CUE`.
5. `BPM` (destacado), `TEMPO` (`+1.54%`), `REMAIN / TIME` (`04:55.334`).
6. Mini-waveform com marcadores de cue **A–F** coloridos
   (`#E51E1F #3499BF #2E841C #625B34 #6A609C #E5641E`) e barra de frase.

Sem jog, sem play/cue, sem pitch (D4).

### 5.7 Browse (overlay sobre o rodapé)

Overlay opaco sobre a linha dos decks (203px), com as big waveforms
intactas por cima (D5). Dentro: coluna de categorias (190px) —
`PLAYLIST, ARTIST, ALBUM, TRACK, GENRE, KEY, BPM, RATING, COLOR, HISTORY,
FOLDER` — e a grelha de faixas (`TRACK, ARTIST, ALBUM, KEY, BPM, TIME,
RATING`), com acções `BACK`, `+ TODAS NA TAG LIST`, `CARREGAR 1ª NO DECK LIVRE`.
O número de linhas é **adaptativo**, com passo mínimo de 18px (o texto tem
11px: com passo fixo de 11,9px as linhas colavam).

## 6. Full responsivo (híbrido)

A 1452×813 o Full é exactamente o que já existe. Abaixo disso:

| Região | Regra |
|---|---|
| Big waveforms | altura = 16,85% da altura, mínimo 100px |
| Linha de decks | altura = 29,77% da altura, mínimo 200px |
| Biblioteca | altura = 53,5% da altura, mínimo 180px |
| Mixer | largura fixa **109px**, nunca encolhe |
| Árvore da biblioteca | 249px até 1200px de largura, depois 200px |
| Controlos (jog, pads, knobs, CUE/Play, faders) | **tamanho fixo**, não escalam |
| Escala global | só abaixo de **1280×768**, até 0,75 |

`scale = clamp(min(w/1452, h/813), 0.75, 1.0)`.

## 7. Motor comum (C++)

`Source/ResponsiveLayout.h` — funções **puras**, sem estado, testáveis sem
GUI, seguindo o padrão já existente em `Source/DeckHeaderLayout.h` e
`Source/DeckTransportLayout.h`:

```cpp
namespace djdeck::responsive
{
    struct LayoutMetrics { int width; int height; float scale; };
    struct Region      { juce::Rectangle<int> bounds; };

    enum class LayoutMode { Full, Compact };

    LayoutMetrics metricsFor (int width, int height);

    // Full
    Region bigWaveforms   (const LayoutMetrics&);
    Region decksAndMixer  (const LayoutMetrics&);
    Region library        (const LayoutMetrics&);
    Region mixer          (const LayoutMetrics&);
    Region libraryTree    (const LayoutMetrics&);

    // Compact
    Region modeBar        (const LayoutMetrics&);
    Region statusBar      (const LayoutMetrics&);
    Region compactWaves   (const LayoutMetrics&);
    Region fxColumn       (const LayoutMetrics&);
    Region fxBand         (const LayoutMetrics&);
    Region deckFooter     (const LayoutMetrics&);
    Region deck1          (const LayoutMetrics&);
    Region deck2          (const LayoutMetrics&);
}
```

`MainComponent::resized()` deixa de posicionar por coordenadas absolutas do
Figma e passa a consumir estas regiões. O `LayoutMode` troca-se sem reconstruir
o estado dos componentes.

**Fonte da verdade:** o fragmento `responsive` que o gerador já emite
(`python3 tools/figma_layout_generator.py --layout-json`) vai para
`Source/layout.json` e `tools/layout_codegen.py` passa a gerar as constantes
correspondentes em `Source/LayoutConfig.hpp`. Nenhum número de geometria
escrito à mão no C++.

## 8. Etapas

| Etapa | Âmbito | Gate |
|---|---|---|
| **E1** | `ResponsiveLayout.h` (funções puras) + `RootLayout::full` | Captura pixel-idêntica ao Full actual a 1452×813 |
| **E2** | Full responsivo real | Capturas a 1024×600, 1280×768, 1452×813, 1920×1080 |
| **E3** | Compact | Capturas do Compact nos 3 estados (performance, browse, 1024×600) |

Cada etapa é independente e verificável. A suite de testes tem de correr
(Debug e Release) sem avisos.

## 9. Ficheiros

| Ficheiro | Papel |
|---|---|
| `tools/figma_layout_generator.py` | Fonte única: calcula a geometria, emite o plugin do Figma **e** o fragmento do `layout.json` |
| `tools/figma_layout_renderer.js` | Renderer do Figma Plugin API (embutido no `code.js`) |
| `tools/figma_plugin/` | Plugin do Figma Desktop + mock do runtime + gates |
| `Source/ResponsiveLayout.h` | Motor comum (a criar, E1) |
| `Source/layout.json` | Geometria do Figma + `responsive` (a integrar) |
| `Source/LayoutConfig.hpp` | Gerado — nunca editar à mão |

## 10. Fora de âmbito

- **Entrada MIDI do DDJ-400** — não existe nenhuma camada MIDI no djdeck
  (`Source/SettingsDialog.h` expõe opções MIDI mas não há consumidor de
  `juce::MidiInput`). Incremento B, trabalho separado.
- **Vinyl mode** — só desactivável por MIDI OUT da aplicação.
- Onda de 3 bandas, contador de compassos, zoom 8–32s.
- A frame temporária `preview key lock` que ficou no Figma (Page 1).

## 11. Armadilhas conhecidas

Estas já custaram tempo e estão registadas porque voltam:

1. **O rect do filho é relativo à secção, mas o frame do deck é filho do
   root.** Faltava o offset: `r.y + cr.y`. Sem ele os decks do Compact ficavam
   em `y=0`, por cima das waveforms.
2. **Dois renderers divergem.** O SVG de verificação e o renderer do Figma
   são implementações separadas e já divergiram duas vezes — a verificação
   passava enquanto o plugin desenhava outra coisa. Qualquer correcção de
   geometria vai nos dois, na mesma leva.
3. **Passo fixo com piso.** A coluna de FX e a faixa de efeitos tinham passo
   fixo; abaixo de 1024px os itens transbordavam ou sobrepunham-se. O passo
   deriva-se sempre do espaço disponível.
4. **Sobreposição só conta se ninguém cobre depois.** Um texto debaixo de um
   rect opaco pintado depois está escondido. O browse tapa o rodapé de
   propósito — 62 pares de "sobreposição" que não são sobreposições.
5. **`node --check` não apanha o que o Figma rejeita.** O sandbox corre o
   ficheiro como *script*, onde `await` de topo não é palavra reservada.
   O mock do runtime corre-o no mesmo modo.
6. **176 referências a coordenadas absolutas** em 8 ficheiros `.cpp`
   (`DeckComponent` 54, `ChannelStripComponent` 43, `DeckHeaderComponent` 32,
   `MainComponent` 18, `MixerComponent` 17, `LookAndFeel` 8, `BigWaveforms` 3,
   `Library` 1). É o trabalho de E1/E2.
   Números mágicos: `mixerAbsX=672`, `mixerAbsY=137`
   (`ChannelStripComponent.cpp:106`, `MixerComponent.cpp:60`).

## 12. Em aberto

1. **Ajuste fino do Compact pelo utilizador.** Os frames estão no Figma e a
   geometria sai do gerador: cada ajuste é uma alteração em
   `tools/figma_layout_generator.py`, seguida de regeneração e nova execução
   do plugin (que relê o `code.js` do disco — não é preciso reimportar).
2. **Quais controlos do Compact são clicáveis** por teclado/DDJ-400, e quais
   exigem toque no ecrã. Depende do incremento B (MIDI).
3. **O que acontece ao estado dos decks ao alternar entre Full e Compact.**
   A troca não pode reconstruir o estado (D1).
4. **Escala mínima de 0,75** — abaixo disso os controlos ficam inutilizáveis.
   Aceitável? O rekordbox exige 1280×768; abaixo disso o Compact é o alvo.

# djdeck — Guia de Estilo, Layout e Referências de Construção

Documento de referência para a UI do djdeck, para a evolução visual no modelo
Rekordbox e para a construção dos componentes que ainda não existem. Big
waveform, mixer, jog wheel, knobs, VU meter e biblioteca em árvore já estão
implementados; as lacunas restantes são indicadas nas seções de estado atual.

> **Status:** referência técnica da release `v0.10.0` (layout desktop novo: geometria
> em `Source/layout.json`, paleta em `Source/MockColors.h`). As seções "Estado atual"
> descrevem o código existente em `Source/` e a fonte de verdade da UI é
> `Source/layout.json`. As seções "Especificação" descrevem o alvo. Onde os
> dois divergem, a divergência está explícita.
>
> **Base técnica:** JUCE **9.0.5** (tag fixada no `CMakeLists.txt`).
> Todas as APIs citadas neste documento foram verificadas no código-fonte
> da JUCE em `Builds/_deps/juce-src/`. Quando a JUCE 9 removeu ou renomeou
> uma API, o documento diz o que usar no lugar — ver
> [§10 Migração da API JUCE 9](#10-migração-da-api-juce-9-armadilhas-conhecidas).

---

## Índice

1. [Paleta de cores](#1-paleta-de-cores)
2. [Divisão de layout](#2-divisão-de-layout)
3. [Tipografia](#3-tipografia)
4. [Componentes de áudio](#4-componentes-de-áudio)
   - [4.1 BigWaveform](#41-bigwaveform-agulha-fixa-no-centro)
   - [4.2 Waveform do deck](#42-waveform-do-deck-agulha-móvel-esquerda--direita)
5. [Mixer](#5-mixer)
   - [5.1 Visão geral](#51-visão-geral)
   - [5.2 Canal (ChannelStrip)](#52-canal-channelstrip)
   - [5.3 TRIM](#53-trim)
   - [5.4 EQ de 3 bandas](#54-eq-de-3-bandas)
   - [5.5 Filtro](#55-filtro)
   - [5.6 Fader de canal](#56-fader-de-canal)
   - [5.7 VU meter](#57-vu-meter)
   - [5.8 CUE / PFL](#58-cue--pfl)
   - [5.9 MIXING / LEVEL](#59-mixing--level)
   - [5.10 Crossfader](#510-crossfader)
6. [Elementos de interface](#6-elementos-de-interface)
   - [6.1 Knob](#61-knob)
   - [6.2 Slider](#62-slider)
   - [6.3 Jog wheel](#63-jog-wheel)
   - [6.4 Botões](#64-botões)
   - [6.5 Pads (Hot Cue / Beat Jump)](#65-pads-hot-cue--beat-jump)
7. [Deck](#7-deck)
8. [Biblioteca](#8-biblioteca)
9. [Arquitetura de componentes](#9-arquitetura-de-componentes)
10. [Migração da API JUCE 9](#10-migração-da-api-juce-9-armadilhas-conhecidas)
11. [Estado atual vs. alvo](#11-estado-atual-vs-alvo)
12. [Referências](#12-referências)

---

## 0. Configuração centralizada (layout.json)

Todas as proporções, cores, tipografia e regras de espelhamento da UI estão agora centralizadas em [`Source/layout.json`](../../Source/layout.json), editável sem recompilar o C++. Um script Python ([`tools/layout_codegen.py`](../../tools/layout_codegen.py)) converte esse JSON em [`Source/LayoutConfig.hpp`](../../Source/LayoutConfig.hpp) em tempo de build via CMake, injetando `constexpr`/`inline const` direto no binário — zero parsing de JSON em runtime.

Este documento (`DOCUMENTACAO_LAYOUT_UI.md`) continua sendo a referência detalhada de cada seção do layout (§1–§12). O `layout.json` é a **fonte da verdade** para os valores numéricos e de cor; onde houver divergência entre o JSON e este documento, o JSON prevalece.

Para regenerar o header após editar o JSON:

```bash
python tools/layout_codegen.py
```

O target CMake `djdeck` depende de `djdeck_layout_codegen`, então o header é regenerado automaticamente em cada build.

### 0.1 Fonte única da geometria dos dois modos (`figma_layout_generator.py`)

O [`tools/figma_layout_generator.py`](../../tools/figma_layout_generator.py) é a **fonte única** da geometria dos dois modos de UI — não há números de layout duplicados entre o Figma e o C++:

| Modo | O que é |
|---|---|
| **Full** | o layout completo atual (big waveforms, decks + mixer, biblioteca), tornado responsivo |
| **Compact** | o modo XDJ/DDJ-400 (barra de modos, big waveforms empilhadas, decks lado a lado em modo leitura, browse em overlay) |

Regra híbrida de responsividade: as regiões fluidas (waveforms, cabeçalhos, listas) esticam com a janela; os controlos (jog, pads, knobs, CUE/Play, faders) mantêm o tamanho; a escala global só entra abaixo de 1280×768, com piso 0,75.

```bash
# Imprime a geometria calculada (5 cenários) e sai
python3 tools/figma_layout_generator.py --print-summary

# Emite o código JS do Figma Plugin API — cria os frames no Figma
python3 tools/figma_layout_generator.py --figma-js > scratch/figma_layout.js

# Emite o fragmento JSON para fundir em Source/layout.json
python3 tools/figma_layout_generator.py --layout-json > scratch/responsive.json
```

O fragmento JSON usa três chaves, todas fundidas em `Source/layout.json`:

| Chave | O que é |
|---|---|
| `responsive` | as **regras** (frações, limiares de escala, tamanhos fixos) — o que o C++ consome |
| `figmaFrames` | os frames-canónicos por cenário — o que o plugin cria no Figma |
| `responsiveSpec` | a **geometria de referência**: a saída exacta do gerador nos tamanhos que o gate do C++ tem de reproduzir |

**Nenhuma delas colide** com as chaves já existentes em `Source/layout.json` — a
fusão é aditiva, e `tools/layout_codegen.py` continua a consumir o JSON como
antes.

Os cinco cenários gerados cobrem a matriz que interessa: Full a 1280×768 e
1024×600, e Compact a 1452×813 (performance e browse) e 1024×600.

### 0.2 O motor (`Source/ResponsiveLayout.h`)

[`Source/ResponsiveLayout.h`](../../Source/ResponsiveLayout.h) é o motor
comum dos dois modos — **funções puras**, sem estado e sem árvore de GUI,
testáveis directamente (o mesmo padrão de `DeckHeaderLayout.h`).

| Função | O que devolve |
|---|---|
| `responsive::metricsFor(w, h)` | largura, altura e a escala global dos controlos |
| `responsive::full(m)` | waveforms, decks, mixer e biblioteca do modo Full |
| `responsive::compact(m)` | barra, sub-barra, ondas, coluna de FX, faixa e rodapé do modo Compact |

**Nenhuma geometria está escrita à mão no C++**: as regras vêm de
`Source/layout.json` (bloco `responsive`) via `Source/LayoutConfig.hpp`, que o
codegen gera.

O gate está em `tests/test_responsive_layout.cpp`: compara a geometria que o
motor produz com a fixture `responsiveSpec` — a saída **exacta** do gerador. Se
o motor divergir do gerador num pixel, o teste falha. É assim que se garante
que o código reproduz os frames do Figma sem copiar números à mão.

Duas regras do motor que valem a pena lembrar:

- **No Full, o mixer nunca encolhe** — é o mixer do DDJ-400, com os knobs de
  propriedade fixa. Os decks repartem o que sobra.
- **No Compact, as ondas são a região elástica**: o que fica depois da barra,
  da sub-barra, da faixa de efeitos e do rodapé, com um piso. Não há fração
  para elas — há um mínimo.

O JS emitido leva o *spec* como `JSON.parse('…')` com aspas simples. Isso é
deliberado: transportar o mesmo payload com aspas duplas escapadas quebra o
parsing quando o código passa pelas ferramentas — o formato de aspas simples
torna o transporte idempotente e elimina a classe inteira de erros.

---

## 1. Paleta de cores

### 1.1 Cores medidas nas referências

Valores extraídos por amostragem de pixel das capturas do Rekordbox usadas
como referência. Não são estimativas visuais — são os valores efetivamente
presentes nos arquivos de imagem.

| Papel | Hex | Medido em |
|---|---|---|
| Fundo principal (janela) | `#191919` | biblioteca — 54% dos pixels |
| Fundo de painel (mixer, headers) | `#1A1A1A` | tela de performance |
| Fundo de área elevada (toolbar) | `#282828` | tela de performance |
| Fundo do mixer central | `#121212` | tela de performance |
| Fundo preto (grade de onda) | `#000000` | 62% dos pixels da big waveform |
| Texto primário | `#FFFFFF` | tela de performance |
| Texto secundário / inativo | `#CCCCCC` | tela de performance |
| Texto terciário | `#AEAEAE` | biblioteca — borda/scrollbar |
| Azul de destaque (ativo) | `#007DE1` | biblioteca — 158 px |
| Azul de seleção (fundo de linha) | `#052E64` | biblioteca — 371×10 px |
| Laranja (loop / marcação) | `#FF8C00` | tela de performance |
| Verde (texto selecionado) | `#158016` | biblioteca — 23 px |
| Vermelho (hot cue / key badge) | `#A63031` | biblioteca |
| Amarelo (rating preenchido) | `#DEAB38` / `#ECAE33` | biblioteca — 381 px |
| Amarelo (estrela) | `#FFD700` | tela de performance |

### 1.2 Cores da waveform

Duas famílias distintas, ambas medidas na captura da big waveform:

**Onda em camadas (bandas espectrais)** — a faixa superior da captura:

| Banda | Faixa de matiz | Cor representativa |
|---|---|---|
| High | 150–179° | `#3EB4B4` (ciano) |
| High/mid | 180–209° | `#54B4B5` → `#3AABE8` |
| Mid | 210–239° | `#36ABDE` (azul) |
| Low | 240–299° | `#A2A5F2` (índigo) |
| Marcação de região | — | `#805200` (âmbar) |

A estratificação vertical foi confirmada na coluna `x=900`: matiz 125° (verde)
no topo → 181° (ciano) no meio → 205° (azul) na base. **A cor varia
verticalmente dentro da mesma barra** — é isso que distingue a onda em camadas
da onda simples.

**Onda simples (min/max)** — a faixa inferior:

| Região | Cor |
|---|---|
| Início | `#00B4C2` (ciano) |
| Meio | `#00BE8F` (verde-azulado) |
| Fim | `#006EFF` → `#0078FF` (azul) |

### 1.3 Paleta de trabalho do djdeck

Constantes a criar em `Source/RekordboxColours.h`. Os nomes são semânticos,
não descritivos — trocar a paleta não deve tocar no código de desenho.

```cpp
#pragma once
#include <juce_graphics/juce_graphics.h>

namespace RekordboxColours
{
    // Superfícies
    inline const juce::Colour background     { juce::Colour(0xff191919) }; // #191919
    inline const juce::Colour panel          { juce::Colour(0xff1a1a1a) }; // #1A1A1A
    inline const juce::Colour panelRaised    { juce::Colour(0xff282828) }; // #282828
    inline const juce::Colour mixerBackground{ juce::Colour(0xff121212) }; // #121212
    inline const juce::Colour canvas         { juce::Colour(0xff000000) }; // #000000
    inline const juce::Colour separator      { juce::Colour(0xff323232) }; // #323232

    // Texto
    inline const juce::Colour textPrimary    { juce::Colour(0xffffffff) }; // #FFFFFF
    inline const juce::Colour textSecondary  { juce::Colour(0xffcccccc) }; // #CCCCCC
    inline const juce::Colour textTertiary   { juce::Colour(0xffaeaeae) }; // #AEAEAE
    inline const juce::Colour textDisabled   { juce::Colour(0xff707070) }; // #707070

    // Estados
    inline const juce::Colour accent         { juce::Colour(0xff007de1) }; // #007DE1
    inline const juce::Colour selection      { juce::Colour(0xff052e64) }; // #052E64
    inline const juce::Colour selectionText  { juce::Colour(0xff158016) }; // #158016
    inline const juce::Colour hover          { juce::Colour(0xff2a2a2a) };

    // Semânticas de DJ
    inline const juce::Colour loop           { juce::Colour(0xffff8c00) }; // #FF8C00
    inline const juce::Colour cue            { juce::Colour(0xffa63031) }; // #A63031
    inline const juce::Colour rating         { juce::Colour(0xffdeab38) }; // #DEAB38
    inline const juce::Colour beatGrid       { juce::Colour(0xffb8b8b8) }; // beat fino
    inline const juce::Colour downbeat       { juce::Colour(0xffa30000) }; // beat grosso
    inline const juce::Colour needle         { juce::Colour(0xffffffff) }; // agulha

    // Waveform
    inline const juce::Colour waveLow        { juce::Colour(0xff006eff) }; // #006EFF
    inline const juce::Colour waveMid        { juce::Colour(0xff00b4c2) }; // #00B4C2
    inline const juce::Colour waveHigh       { juce::Colour(0xff3eb4b4) }; // #3EB4B4
    inline const juce::Colour waveRegion     { juce::Colour(0xff805200) }; // #805200

    // Hot cue pads — 8 cores distintas
    inline const juce::Colour hotCue[8] =
    {
        juce::Colour(0xff007aff), // A azul
        juce::Colour(0xff00ff00), // B verde
        juce::Colour(0xffaf7ac7), // C roxo
        juce::Colour(0xffff8c00), // D laranja
        juce::Colour(0xff00b4c2), // E teal
        juce::Colour(0xffff6ec7), // F rosa
        juce::Colour(0xffffd700), // G amarelo
        juce::Colour(0xffff0000)  // H vermelho
    };
}
```

### 1.4 Gradientes

Gradientes usados com frequência, para não repetir a construção em cada
componente:

```cpp
// VU meter: verde -> amarelo -> vermelho
const juce::ColourGradient vuGradient =
    juce::ColourGradient(juce::Colours::yellow, 0.0f, 0.0f,
                         juce::Colours::orangered, 0.0f, 1.0f, false);

// Onda em camadas: base -> topo
const juce::ColourGradient waveGradient =
    juce::ColourGradient(RekordboxColours::waveLow, 0.0f, 1.0f,
                         RekordboxColours::waveHigh, 0.0f, 0.0f, false);
```

> `ColourGradient` está em `juce_graphics/colour/juce_ColourGradient.h`.
> O construtor é `ColourGradient(Colour c1, float x1, float y1, Colour c2, float x2, float y2, bool radial)`.
> Para acrescentar paradas use `addColour(double proportion, Colour)`.

---

## 2. Divisão de layout

### 2.1 Proporções da tela

A janela do djdeck usa o canvas de `1452×813`, definido em `Source/layout.json`
e propagado para `Source/LayoutConfig.hpp` pelo codegen. A seção de decks e
mixer segue as medidas exatas do Figma: deck 1 (`671×242`), mixer (`110×242`)
e deck 2 (`671×242`). A biblioteca ocupa `1452×434` abaixo deles.

| Seção | Altura | % | Conteúdo |
|---|---|---|---|
| Big waveforms | 137 px | ~17% | 2 ondas empilhadas (deck 1: 71 px; deck 2: 66 px) |
| Decks + mixer | 242 px | ~30% | deck 1 (671 px) \| mixer (110 px) \| deck 2 (671 px) |
| Biblioteca | 434 px | ~53% | árvore de 249 px + lista de faixas |

Na largura da seção de decks:

| Coluna | Largura | % aproximado |
|---|---:|---:|
| Deck 1 | 671 px | 46% |
| Mixer | 110 px | 8% |
| Deck 2 | 671 px | 46% |

Na seção da biblioteca:

| Coluna | Largura | % aproximado |
|---|---:|---:|
| Árvore | 249 px | 17% |
| Lista de faixas | 1203 px | 83% |

### 2.2 Estrutura de componentes

Árvore implementada no djdeck:

```
MainComponent (juce::AudioAppComponent + juce::DragAndDropContainer)
├── RekordboxLookAndFeel
├── BigWaveformsComponent
│   ├── BigWaveformComponent (deck 1)
│   └── BigWaveformComponent (deck 2)
├── DeckComponent (deck 1, não espelhado)
│   ├── DeckHeaderComponent
│   ├── MiniWaveformComponent
│   ├── BeatJumpComponent
│   ├── JogWheelComponent
│   └── controles de transporte
├── MixerComponent
│   ├── ChannelStripComponent (deck 1)
│   │   ├── VUMeterComponent
│   │   ├── KnobComponent (TRIM/EQ)
│   │   ├── CUEButton
│   │   └── volumeFader
│   ├── CrossfaderComponent
│   └── ChannelStripComponent (deck 2, espelhado)
├── DeckComponent (deck 2, espelhado)
│   ├── DeckHeaderComponent
│   ├── MiniWaveformComponent
│   ├── HotCuePadsComponent
│   ├── JogWheelComponent
│   └── controles de transporte
└── LibraryComponent
    ├── LibraryTreeView + LibraryTreeModel
    └── PlaylistComponent (TableListBox + persistência XML)
```

### 2.3 Espelhamento dos decks

O Rekordbox espelha deck 1 e deck 2: o **Beat Jump** fica à esquerda no deck 1
e à direita no deck 2; o **Hot Cue** faz o inverso; o **jog wheel** troca de
lado; os rótulos de EQ ficam à direita no deck 1 e à esquerda no deck 2.

O djdeck implementa isso com um parâmetro `bool mirrored` passado ao
construtor do `DeckComponent`. Nenhum `if (mirrored)` espalhado pelo código
de desenho — o componente se posiciona a partir do parâmetro.

```cpp
// Exemplo: o knob de EQ rotula à direita no deck 1, à esquerda no deck 2
const auto labelSide = mirrored ? juce::Rectangle<int>::leftSide
                                : juce::Rectangle<int>::rightSide;
```

### 2.4 Espaçamento

| Token | Valor | Uso |
|---|---|---|
| `gapTiny` | 2 px | entre barras de onda |
| `gapSmall` | 4 px | entre pads |
| `gapMedium` | 8 px | entre knobs empilhados |
| `gapLarge` | 16 px | entre blocos do deck |

Margem interna dos painéis: 8 px. Borda entre seções: 1 px em
`RekordboxColours::separator`.

---

## 3. Tipografia

O djdeck hoje usa a fonte padrão do sistema. O `ROADMAP.md` prevê fonte
customizada open source. O material de referência (`Scratch/GUI-Components.h`,
adaptado do repositório `jcurtis4207/Juce-Plugins`, licença MIT) usa a
**XXIIAven** carregada via `BinaryData`:

```cpp
const juce::Font xxii { juce::Typeface::createSystemTypefaceFor (
                            BinaryData::XXIIAvenRegular_ttf,
                            BinaryData::XXIIAvenRegular_ttfSize) };
```

### 3.1 Escala tipográfica

Os valores canônicos estão em `Source/layout.json` e são gerados para
`Source/LayoutConfig.hpp`. A implementação atual usa:

| Papel | Tamanho | Peso | Uso |
|---|---|---|---|
| Número do deck | 14 px | bold | identificação do deck no cabeçalho |
| Title | 15 px | bold | título da faixa no deck |
| Body | 11 px | plain | artista, BPM e key |
| Tempo | 14 px | bold | tempo decorrido e regressiva |
| BPM no jog | 15 px | bold | BPM no centro do jog wheel |
| Biblioteca | 11 px | plain/bold | cabeçalho e linhas da tabela |

Números devem usar algarismos tabulares para não tremer durante a reprodução.
A JUCE não expõe isso diretamente — o truque é formatar com largura fixa:

```cpp
// "  1:23" em vez de "1:23" — mantém a largura estável
juce::String(juce::String(mins) + ":" + juce::String(secs).paddedToLeft(2, '0'))
    .paddedToLeft(5, ' ');
```

### 3.2 Labels do mixer

Rótulos em `textSecondary`, centralizados abaixo do controle:

```cpp
g.setFont (juce::Font (12.0f));
g.setColour (RekordboxColours::textSecondary);
g.drawText ("TRIM", bounds.removeFromBottom (14), juce::Justification::centred, true);
```

---

## 4. Componentes de áudio

Os dois componentes de onda do djdeck têm **comportamentos opostos** e não
devem ser confundidos:

| | BigWaveform | Waveform do deck |
|---|---|---|
| Onde | topo da tela, 2 empilhadas | dentro do deck, sobre os controles |
| Agulha | **fixa no centro** | **móvel**, da esquerda para a direita |
| Onda | rola; início cravado na agulha | **parada**; faixa inteira visível |
| Zoom | janela deslizante | faixa completa |
| Propósito | leitura de posição à distância | precisão de posição e edição |

### 4.1 BigWaveform (agulha fixa no centro)

A agulha nunca se move. A onda desliza por baixo dela. No instante em que a
faixa começa a tocar, o **início da faixa está exatamente sob a agulha** — a
metade esquerda da área está vazia, e o material que vem a seguir entra pela
direita. Conforme o tempo avança, tudo escorrega para a esquerda.

Isso foi confirmado por medição de pixel na captura de referência: existe uma
coluna vertical contínua em `x=570` numa imagem de 1143 px de largura
(centro = 571.5), atravessando 107 das 111 linhas. É a agulha.

#### Modelo matemático

Com a agulha fixa no centro e a onda rolando, a janela visível é **simétrica em
torno da posição atual** — mas a janela é medida em **tempo musical** (o que se
ouve), não em tempo de ficheiro:

```
janela_ficheiro = janela × taxa
visível = [ posição - janela_ficheiro/2 , posição + janela_ficheiro/2 ]
```

- `posição` = posição de playback em segundos **de ficheiro**
  (`DeckPlayer::getAudiblePositionInSeconds()` — a posição do transporte menos a
  latência)
- `janela` = duração musical visível na largura do componente (ex.: 30 s)
- `taxa` = taxa a que o motor corre o áudio, a **rampada**
  (`TimeStretchAudioSource::getCurrentRate()`), com `1.0` quando não há pitch

A `position` continua a cair exactamente no pixel central e a agulha continua a
ser desenhada em `width / 2`. **A taxa não muda onde a agulha está**; muda
quanto ficheiro cabe de cada lado dela. Com o pitch a zero (`taxa = 1`) a
expressão é a identidade e o comportamento é o de antes.

A mesma escala serve a onda **e** a grade (`drawBeatGrid`): se os dois usassem
janelas diferentes, os marcadores deixariam de assentar nos picos e a grade
passaria a mentir. É isto que faz as duas grades encaixarem com o SYNC ligado —
ver a v0.9.0 no [CHANGELOG](../../CHANGELOG.md) e a receita em
`Source/WaveformDrawScale.h`.

Como a janela é simétrica, `position` cai exatamente no pixel central — e a
agulha é desenhada em `width / 2` sem depender do cálculo da janela.

No instante `posição = 0` (e com `taxa = 1`), a janela é `[-janela/2, +janela/2]`:
a metade
esquerda cai antes do início da faixa e fica vazia, e a metade direita contém
os primeiros `janela/2` segundos. **É exatamente o "início cravado na
agulha"**.

#### Implementação

`juce::AudioThumbnail::drawChannel` mapeia o intervalo `[startTime, endTime]`
na largura inteira da área — uma única chamada já produz a janela simétrica.

```cpp
void BigWaveformComponent::paint (juce::Graphics& g)
{
    auto area = getLocalBounds();
    g.fillAll (RekordboxColours::canvas);

    if (! fileLoaded)
        return;

    const auto windowSeconds = 30.0;                    // duração visível
    const auto position = currentPositionSeconds;

    // Janela simétrica em torno da posição: o ponto central do retângulo
    // corresponde exatamente ao instante `position`.
    const auto startTime = position - windowSeconds * 0.5;
    const auto endTime   = position + windowSeconds * 0.5;

    g.setColour (RekordboxColours::waveMid);
    audioThumb.drawChannel (g, area, startTime, endTime, 0, 1.0f);

    drawNeedle (g, area);
}

void BigWaveformComponent::drawNeedle (juce::Graphics& g,
                                       const juce::Rectangle<int>& area)
{
    const auto needleX = area.getCentreX();

    g.setColour (RekordboxColours::needle);
    g.drawLine (needleX, area.getY(), needleX, area.getBottom(), 1.0f);

    // Marcadores triangulares no topo e na base, como no Rekordbox
    juce::Path marker;
    marker.addTriangle (needleX - 4.0f, area.getY(),
                        needleX + 4.0f, area.getY(),
                        needleX,         area.getY() + 6.0f);
    g.fillPath (marker);
}
```

**Tempo negativo é seguro.** O `AudioThumbnail` ignora amostras anteriores ao
início do arquivo: em `AudioThumbnailWindow::refillCache` o teste `if (sample
>= 0)` descarta os pixels fora da faixa, deixando-os sem valor — e
`MinMaxValue::isNonZero()` falso impede que sejam desenhados. A metade
esquerda fica simplesmente vazia, sem nenhum tratamento especial.

> A API de `AudioThumbnail` em JUCE 9.0.5:
> ```cpp
> void setSource (const AudioBuffer<float>* newSource, double sampleRate, int64 hashCode);
> void setSource (InputSource* newSource);                    // de AudioThumbnailBase
> double getTotalLength() const noexcept;
> int getNumChannels() const noexcept;
> void drawChannel (Graphics&, const Rectangle<int>&, double startTimeSeconds,
>                   double endTimeSeconds, int channelNum, float verticalZoomFactor);
> void drawChannels (Graphics&, const Rectangle<int>&, double startTimeSeconds,
>                    double endTimeSeconds, float verticalZoomFactor);
> ```

#### Carregamento do áudio — não carregar o arquivo inteiro em memória

O `WaveformDisplay` atual (`Source/WaveformDisplay.cpp`, linha 79) carrega a
faixa **inteira** em um `juce::AudioBuffer<float>`:

```cpp
// Estado atual — problema: 10 min a 44.1 kHz estéreo = ~212 MB por faixa
waveformBuffer.setSize ((int) reader->numChannels,
                         (int) reader->lengthInSamples,
                         false, true, false);
reader->read (&waveformBuffer, 0, waveformBuffer.getNumSamples(), 0, true, true);
audioThumb.setSource (&waveformBuffer, reader->sampleRate, file.hashCode64());
```

O `AudioThumbnail` aceita um `InputSource*` e faz a leitura em background
thread, sem manter o áudio na memória. Trocar por `FileInputSource`:

```cpp
#include <juce_core/streams/juce_FileInputSource.h>

void BigWaveformComponent::loadURL (const juce::URL& url)
{
    const juce::File file = url.getLocalFile();
    if (! file.existsAsFile())
        return;

    fileLoaded = false;
    position = 0.0;

    // O thumbnail assume a posse do source e o destrói quando substituído.
    // FileInputSource abre o arquivo só quando precisa — não mantém handle
    // aberto o tempo todo.
    audioThumb.setSource (new juce::FileInputSource (file));

    fileLoaded = true;
    repaint();
}
```

> `AudioThumbnail::setSource(const AudioBuffer<float>*, ...)` **não copia** o
> buffer — o ponteiro precisa continuar válido. `setSource(InputSource*)` não
> tem essa restrição. `juce::FileInputSource` está em
> `juce_core/streams/juce_FileInputSource.h`:
> `FileInputSource(const File& file, bool useFileTimeInHashGeneration = false)`.

#### Grade de beats

A grade é desenhada **sobre** a onda, em vermelho para os downbeats e branco
fino para as batidas. As cores medidas na referência: `#A30000` (downbeat) e
`#B8B8B8` (batida).

```cpp
void BigWaveformComponent::drawBeatGrid (juce::Graphics& g,
                                         const juce::Rectangle<int>& area)
{
    if (beatGrid.empty() || windowSeconds <= 0.0)
        return;

    const auto pxPerSecond = area.getWidth() / windowSeconds;
    const auto startTime = currentPositionSeconds - windowSeconds * 0.5;

    // Batidas finas
    g.setColour (RekordboxColours::beatGrid.withAlpha (0.35f));
    for (const auto& beat : beatGrid)
    {
        if (! beat.isDownbeat)
        {
            const auto x = area.getX() + (float) ((beat.timeSeconds - startTime) * pxPerSecond);
            if (x >= area.getX() && x < area.getRight())
                g.drawLine ((int) x, area.getY(), (int) x, area.getBottom(), 1.0f);
        }
    }

    // Downbeats — mais grossos
    g.setColour (RekordboxColours::downbeat);
    for (const auto& beat : beatGrid)
    {
        if (beat.isDownbeat)
        {
            const auto x = area.getX() + (float) ((beat.timeSeconds - startTime) * pxPerSecond);
            if (x >= area.getX() && x < area.getRight())
                g.drawLine ((int) x, area.getY(), (int) x, area.getBottom(), 2.0f);
        }
    }
}
```

#### Marcadores de cue e loop

Triângulos coloridos na borda superior, fora da área da onda:

- **Hot cue** — 8 cores de `RekordboxColours::hotCue[]`
- **Loop** — laranja `#FF8C00`, desenhado como barra horizontal com marcador
  de início e fim

### 4.2 Waveform do deck (agulha móvel, esquerda → direita)

Este é o comportamento **oposto**: a faixa inteira fica visível e parada, e a
agulha percorre da esquerda para a direita acompanhando a reprodução.

O `WaveformDisplay` atual **já implementa esse comportamento**:

```cpp
// Source/WaveformDisplay.cpp — estado atual, já correto para esta spec
g.setColour (juce::Colours::orange);
audioThumb.drawChannel (g, area, 0.0, audioThumb.getTotalLength(), 0, 1.0f);

const auto playheadX = static_cast<float>(position) * static_cast<float>(area.getWidth());
g.setColour (juce::Colours::white);
g.drawLine (playheadX, area.getY(), playheadX, area.getBottom(), 2.0f);
```

O que falta para casar com a referência:

| Item | Estado | Nota |
|---|---|---|
| Faixa completa estática | ✅ presente | `drawChannel` de 0 ao total |
| Agulha esquerda → direita | ✅ presente | `position` relativo |
| Cor da onda | ⚠️ laranja chapado | usar gradiente `waveGradient` |
| Grade de beats | ❌ ausente | mesma rotina da big waveform |
| Marcadores de cue na borda | ❌ ausente | reaproveitar `hotCue[]` |
| Overview (miniatura) | ❌ ausente | faixa fina acima, com posição |
| Agulha com marcadores triangulares | ❌ ausente | |

O `position` é atualizado pelo timer de 33 ms do `DeckComponent`, que lê
`player->getPositionRelative()`.

---

## 5. Mixer

### 5.1 Visão geral

O mixer do djdeck hoje **não existe como componente**. O que existe é:

- `juce::MixerAudioSource mixerSource` em `MainComponent` — soma as saídas
  dos dois decks (`MainComponent.cpp`, linha 59)
- `DeckPlayer::setGain()` — ganho linear 0.0–1.0 aplicado no
  `AudioTransportSource` (`DeckPlayer.cpp`, linha 61)

**Limitação importante:** `juce::MixerAudioSource` **não tem controle de
ganho por fonte** — a busca por "gain" no cabeçalho da JUCE 9.0.5 retorna
zero ocorrências. O crossfader não pode ser implementado no `MixerAudioSource`.
Ele precisa ser aplicado **antes** da soma, dentro de cada `DeckPlayer`.

Isso é vantajoso para o desenho: o `DeckPlayer` já é a unidade de ganho
natural. A cadeia de áudio por deck fica:

```
DeckPlayer
  AudioFormatReaderSource
    → AudioTransportSource        (transporte + pitch)
      → ResamplingAudioSource     (resample ratio)
        → [ Gain do canal ]       ← fader de volume
          → [ EQ 3 bandas ]       ← low/mid/high
            → [ Filtro ]          ← low/high pass
              → [ Ganho do crossfader ]  ← crossfader
                → saída para o MixerAudioSource
```

O sinal de um deck **não** deve entrar no `MixerAudioSource` antes de ter
passado por TRIM/EQ/filtro.

### 5.2 Canal (ChannelStrip)

A ordem vertical dentro de cada canal, de cima para baixo:

| # | Controle | Tipo | Faixa | Neutro |
|---|---|---|---|---|
| 1 | VU meter | vertical, com LED de clip | — | — |
| 2 | TRIM | knob | ±12 dB | centro = 0 dB |
| 3 | HIGH | knob | ±12 dB | centro = flat |
| 4 | MID | knob | ±12 dB | centro = flat |
| 5 | LOW | knob | ±12 dB | centro = flat |
| 6 | ~~FILTER~~ | — | **não implementado na UI** — o estágio existe no `DeckPlayer`, mas não há nó Figma nem espaço no mixer | — |
| 7 | CUE | botão quadrado | PFL | apagado |
| 8 | Fader de canal | slider vertical | 0 → 1 | topo = volume máximo |

O VU meter fica **ao lado** dos knobs, não acima — é uma coluna estreita
à esquerda do strip.

### 5.3 TRIM

Ganho de entrada do canal, aplicado antes de qualquer DSP. Existe para
compensar volumes diferentes entre faixas — não é um controle criativo.

```cpp
// Faixa do slider, em dB
trimSlider.setRange (-12.0f, 12.0f, 0.1f);
trimSlider.setValue (0.0f);          // centro = unity

// Duplo clique volta ao neutro.
// A assinatura é (habilitar, valor, modificadores) — o bool vem PRIMEIRO.
trimSlider.setDoubleClickReturnValue (true, 0.0);

// Conversão para o ganho linear do AudioTransportSource
void DeckPlayer::setTrimDb (double db)
{
    trimDb = juce::jlimit (-12.0, 12.0, db);
    applyGain();
}

void DeckPlayer::applyGain()
{
    // gain linear total = fader × trim
    const auto linear = juce::Decibels::decibelsToGain (trimDb)
                      * juce::jlimit (0.0f, 1.0f, (float) channelGain);
    transportSource.setGain (linear);
}
```

> `juce::Decibels::decibelsToGain<Type>(decibels, mindB)` e
> `gainToDecibels<Type>(gain, mindB)` estão em
> `juce_audio_basics/utilities/juce_Decibels.h`.

O TRIM é um **ganho** — deve ser aplicado linearmente ao sinal, não em dB.
A conversão dB→linear já produz o fator multiplicativo correto.

### 5.4 EQ de 3 bandas

EQ de três bandas: **low shelf**, **peak (mid)** e **high shelf**.

| Banda | Tipo | Frequência | Q |
|---|---|---|---|
| LOW | shelf | 250 Hz | 0.7 |
| MID | peak | 1 kHz | 1.0 |
| HIGH | shelf | 4 kHz | 0.7 |

Faixa: ±12 dB, resolução de 0.5 dB.

#### Implementação com IIR

`juce::IIRCoefficients` está no namespace `juce` (não `juce::IIR`), em
`juce_audio_basics/utilities/juce_IIRFilter.h`. As factories de shelf e peak
recebem **ganho como fator linear**, não em dB:

```cpp
// makeLowShelf (sampleRate, cutOffFrequency, Q, gainFactor)
// makePeakFilter (sampleRate, centreFrequency, Q, gainFactor)
// makeHighShelf (sampleRate, cutOffFrequency, Q, gainFactor)
//
// gainFactor > 1.0 -> boost ; < 1.0 -> attenuate
```

Conversão de dB para o fator linear:

```cpp
const auto gainFactor = juce::Decibels::decibelsToGain (12.0f);   // ~3.98
const auto unity      = juce::Decibels::decibelsToGain (0.0f);    // 1.0
```

Classe do filtro: `juce::IIRFilter` (com `SpinLock`, segura para uso
multithread) ou `juce::SingleThreadedIIRFilter` (mais leve, apenas para a
thread de áudio).

> **Atenção ao namespace:** em `juce_audio_basics` o filtro é
> **`juce::IIRFilter`** — namespace `juce`, não `juce::IIR`. O
> `juce::dsp::IIR::Filter` é outro tipo, em `juce_dsp`, que usa
> `CoefficientsPtr` (smart pointer) em vez de `IIRCoefficients` por valor.
> Os dois existem; este documento usa o de `juce_audio_basics` porque é mais
> simples e não exige alocação.

```cpp
class ThreeBandEq
{
public:
    void prepare (double sampleRate)
    {
        currentSampleRate = sampleRate;

        lowFilter.setCoefficients (juce::IIRCoefficients::makeLowShelf (
            sampleRate, 250.0, 0.7f, 1.0f));

        midFilter.setCoefficients (juce::IIRCoefficients::makePeakFilter (
            sampleRate, 1000.0, 1.0f, 1.0f));

        highFilter.setCoefficients (juce::IIRCoefficients::makeHighShelf (
            sampleRate, 4000.0, 0.7f, 1.0f));
    }

    void setLowGainDb (float db)
    {
        lowGainDb = db;
        lowFilter.setCoefficients (juce::IIRCoefficients::makeLowShelf (
            currentSampleRate, 250.0, 0.7f,
            juce::Decibels::decibelsToGain (db)));
    }

    void setMidGainDb (float db)  { /* makePeakFilter 1000.0, 1.0f */ }
    void setHighGainDb (float db) { /* makeHighShelf 4000.0, 0.7f */ }

    void reset()
    {
        lowFilter.reset();
        midFilter.reset();
        highFilter.reset();
    }

    // Processa um buffer in-place
    void process (juce::AudioBuffer<float>& buffer)
    {
        for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
        {
            auto* samples = buffer.getWritePointer (ch);
            const auto num = buffer.getNumSamples();

            lowFilter.processSamples (samples, num);
            midFilter.processSamples (samples, num);
            highFilter.processSamples (samples, num);
        }
    }

private:
    double currentSampleRate = 44100.0;
    float lowGainDb = 0.0f, midGainDb = 0.0f, highGainDb = 0.0f;

    juce::IIRFilter lowFilter;
    juce::IIRFilter midFilter;
    juce::IIRFilter highFilter;
};
```

> `juce::IIRFilter` herda de `IIRFilterBase<SpinLock>` e oferece
> `setCoefficients(const IIRCoefficients&)`, `processSamples(float*, int)` e
> `reset()`. `juce::IIRCoefficients` é uma classe simples com
> `float coefficients[5]` — copie por valor, nunca por referência.

**Os coeficientes só podem ser trocados quando o áudio não está passando
por eles.** Trocar coeficientes no meio de um bloco produz um clique. A
solução padrão: manter o valor desejado em um `std::atomic<float>` e
aplicar os novos coeficientes no início do próximo bloco, ou usar um
ramp. Para o djdeck, trocar na fronteira de bloco é suficiente.

### 5.5 Filtro

Um knob só, que varre de passa-baixa a passa-alta:

| Posição | Efeito |
|---|---|
| 0% | passa-alta, 20 kHz (in audível) |
| 50% | neutro (bypass) |
| 100% | passa-baixa, 20 Hz |

```cpp
// Padrão: knob bipolar com bypass no centro
filterSlider.setRange (-1.0f, 1.0f, 0.01f);
filterSlider.setValue (0.0f);
```

Implementação com os mesmos filtros IIR do EQ:

```cpp
void DeckPlayer::setFilterAmount (float amount)   // -1 .. +1
{
    if (amount >= 0.0f)
    {
        // passa-baixa: a frequência de corte desce conforme o knob sobe
        const auto cutoff = juce::jlimit (20.0f, 20000.0f,
                            juce::jmap (amount, 0.0f, 1.0f, 20000.0f, 20.0f));
        filter = juce::IIRCoefficients::makeLowPass (sampleRate, cutoff, 0.7f);
    }
    else
    {
        // passa-alta: a frequência de corte sobe conforme o knob desce
        const auto cutoff = juce::jlimit (20.0f, 20000.0f,
                            juce::jmap (amount, -1.0f, 0.0f, 20.0f, 20000.0f));
        filter = juce::IIRCoefficients::makeHighPass (sampleRate, cutoff, 0.7f);
    }
}
```

> **`juce::MapRange` não existe na JUCE.** O helper correto é
> `juce::jmap`, em `juce_core/maths/juce_MathsFunctions.h`:
> ```cpp
> template <typename Type>
> Type jmap (Type sourceValue, Type sourceRangeMin, Type sourceRangeMax,
>            Type targetRangeMin, Type targetRangeMax);
> ```
> E o clamp é `juce::jlimit(lowerLimit, upperLimit, value)` — **a ordem dos
> argumentos é (mínimo, máximo, valor)**, e o valor vem por último.

### 5.6 Fader de canal

O fader de volume do deck. No djdeck atual é o `volumeFader` do
`ChannelStripComponent`, com faixa linear 0.0–1.0. A especificação do
Rekordbox usa um volume em dB com -∞ no fundo:

```cpp
// -inf no fundo, 0 dB a 3/4 do curso
volumeFader.setRange (-60.0f, 6.0f, 0.1f);
volumeFader.setValue (0.0f);
```

Manter a faixa **linear 0–1** é mais simples e já funciona
(`DeckPlayer::setGain` / `getGain`). A conversão para dB pode vir depois,
sem quebrar a API — `setGain` já é o ponto de integração.

Desenho do fader (handle vertical com linha de posição, canal escuro):

```cpp
void ChannelFader::paint (juce::Graphics& g)
{
    auto area = getLocalBounds().reduced (4);

    // Trilho
    g.setColour (RekordboxColours::canvas);
    g.fillRoundedRectangle (area.removeFromLeft (4).toFloat(), 2.0f);

    // Preenchimento até o handle
    const auto pos = (float) slider.getValue();
    const auto y = area.getBottom() - pos * area.getHeight();

    g.setColour (RekordboxColours::accent);
    g.fillRoundedRectangle (area.getX(), y, 4.0f, area.getBottom() - y, 2.0f);

    // Handle
    auto handle = area.withHeight (18).withY ((int) y - 9);
    g.setColour (RekordboxColours::textSecondary);
    g.fillRoundedRectangle (handle.toFloat(), 3.0f);
    g.setColour (RekordboxColours::canvas);
    g.fillRect (handle.getCentreX() - 1, handle.getY(), 2, handle.getHeight());
}
```

### 5.7 VU meter

#### Especificação

Um medidor de nível por canal, vertical, com:

- fundo escuro
- preenchimento em gradiente verde → amarelo → vermelho
- escala em dB
- LED de clip no topo

Mede o sinal **após** o fader de canal (pós-gain), que é o que o DJ
precisa ver: quanto está saindo.

#### Obter o nível

O nível é calculado na **thread de áudio**, dentro de
`DeckPlayer::getNextAudioBlock`, e publicado para a thread de GUI através
de um `juce::Atomic<float>`.

```cpp
// Em DeckPlayer — audio thread
void DeckPlayer::getNextAudioBlock (const juce::AudioSourceChannelInfo& bufferToFill)
{
    resampleSource.getNextAudioBlock (bufferToFill);

    // Nível de PICO do bloco, por canal
    for (int ch = 0; ch < bufferToFill.buffer->getNumChannels(); ++ch)
    {
        const auto peak = bufferToFill.buffer->getMagnitude (
            ch, bufferToFill.startSample, bufferToFill.buffer->getNumSamples());

        // Converte para dB
        const auto db = juce::Decibels::gainToDecibels (peak);
        levelDb[ch].set (db);
    }
}
```

> `juce::AudioBuffer<float>::getMagnitude(int channel, int startSample,
> int numSamples)` retorna o valor absoluto **máximo** do trecho — está em
> `juce_audio_basics/buffers/juce_AudioSampleBuffer.h` (é `findMinMax`, não
> uma média quadrática). `juce::Decibels::gainToDecibels<Type>(gain, mindB)`.
>
> **D1 (2026-12-01):** esta secção dizia "RMS" e a medição é de **pico**. O
> medidor é de pico por decisão: é o que o DJ precisa ver (o pico que clipa) e
> é o que o LED de clip assume (`incoming > -0.1f` só dispara com pico). O
> texto foi corrigido; a medição não mudou. A semântica está fixada por
> teste em `tests/test_level_semantics.cpp`.

Publique o valor **já em dB** — a conversão para dB é feita uma vez por
bloco, na thread de áudio, e não a 30 Hz na thread de GUI.

#### Suavização (ballistics)

Um VU meter real tem inércia: attack rápido, release lento. O `juce::dsp::
BallisticsFilter` faz exatamente isso.

```cpp
// No VUMeterComponent — GUI thread
void VUMeterComponent::timerCallback()
{
    const auto db = sourceLevelDb.get();       // Atomic<float>

    // Ballistics: attack 10 ms, release 300 ms
    juce::dsp::BallisticsFilter<float> ballistics;
    ballistics.setLevelCalculationType (juce::dsp::BallisticsFilterLevelCalculationType::peak);
    ballistics.setAttackTime (10.0f);
    ballistics.setReleaseTime (300.0f);
    // ...
}
```

O `BallisticsFilter` processa **amostra a amostra**, o que não serve para um
medidor atualizado a 30 Hz. Para uso em GUI, a abordagem prática é
aplicar o decay no próprio timer:

```cpp
void VUMeterComponent::timerCallback()
{
    const auto incoming = sourceLevelDb.get();

    // Decay exponencial entre atualizações: release de ~300 ms a 30 fps
    // (fator ~0.8 por frame para 60% de queda em 300 ms)
    currentLevelDb = juce::jmax (incoming, currentLevelDb * 0.8f);

    repaint();
}
```

> `juce::dsp::BallisticsFilter<SampleType>` está em
> `juce_dsp/processors/juce_BallisticsFilter.h`, com
> `setAttackTime(ms)`, `setReleaseTime(ms)` e
> `setLevelCalculationType(peak | RMS)`. Ele serve para o caso em que o
> medidor é processado na thread de áudio.

#### Desenho

```cpp
void VUMeterComponent::paint (juce::Graphics& g)
{
    auto area = getLocalBounds();

    // Fundo
    g.setColour (RekordboxColours::canvas);
    g.fillRect (area);

    const auto minDb = -60.0f;
    const auto maxDb =  0.0f;

    // Normaliza o nível para a altura, com o mínimo no fundo
    const auto normalised = juce::jlimit (0.0f, 1.0f,
                                (currentLevelDb - minDb) / (maxDb - minDb));
    const auto fillHeight = (int) (normalised * area.getHeight());

    if (fillHeight > 0)
    {
        // Gradiente verde -> amarelo -> vermelho, de baixo para cima
        juce::ColourGradient gradient (juce::Colours::green, 0.0f, (float) area.getBottom(),
                                       juce::Colours::red,   0.0f, (float) area.getY(), false);
        gradient.addColour (0.75, juce::Colours::yellow);

        g.setGradientFill (gradient);
        g.fillRect (area.getX(), area.getBottom() - fillHeight,
                    area.getWidth(), fillHeight);
    }

    // LED de clip
    if (clipDetected)
        g.setColour (RekordboxColours::cue);
    else
        g.setColour (RekordboxColours::canvas);
    g.fillRect (area.removeFromTop (4));

    drawScale (g, area);
}
```

#### Escala em dB

```cpp
void VUMeterComponent::drawScale (juce::Graphics& g,
                                  const juce::Rectangle<int>& area)
{
    const float marks[] = { 0.0f, -3.0f, -6.0f, -10.0f, -16.0f, -22.0f, -32.0f, -48.0f };
    const auto minDb = -60.0f;

    g.setFont (juce::Font (8.0f));
    g.setColour (RekordboxColours::textTertiary);

    for (const auto mark : marks)
    {
        const auto y = area.getBottom() - (mark / minDb) * area.getHeight();
        g.drawLine (area.getRight() - 4, (int) y, area.getRight(), (int) y, 1.0f);
        g.drawText (juce::String ((int) mark), area.getX(), (int) y - 6,
                    area.getWidth() - 6, 12, juce::Justification::topLeft, false);
    }
}
```

#### Thread-safety

O nível cruza a fronteira entre thread de áudio e thread de GUI. Use
`juce::Atomic<float>`:

```cpp
// No DeckPlayer
juce::Atomic<float> levelDb[2];

// No VUMeterComponent — recebe a referência
VUMeterComponent (juce::Atomic<float>& sourceToUse) : sourceLevelDb (sourceToUse) {}

// Leitura segura
const auto db = sourceLevelDb.get();
```

> `juce::Atomic<Type>` está em `juce_core/memory/juce_Atomic.h` e oferece
> `get()`, `set()`, `exchange()`.

### 5.8 CUE / PFL

Botão quadrado sob o fader. Não faz nada no djdeck atual — é headphone
monitoring (PFL = pre-fader listen).

```
┌─────┐
│ CUE │   ← quadrado, azul (#007DE1) quando ativo
└─────┘
```

```cpp
cueButton.setClickingTogglesState (true);
cueButton.setColour (juce::TextButton::buttonOnColourId, RekordboxColours::accent);
```

Implementação real: em PFL, o sinal do deck vai para a saída de fone em vez
da saída principal. Isso exige uma terceira saída de áudio ou roteamento por
`AudioDeviceManager`. Está fora do escopo do layout — a UI é o que importa
aqui.

### 5.9 MIXING / LEVEL

A faixa de monitoramento de fone, no rodapé do mixer. Dois knobs lado a lado,
com o ícone de fone à esquerda do MIXING.

```
┌───────────────────────────────────────────────┐
│  🎧   ( MIXING )   ( LEVEL )                   │
└───────────────────────────────────────────────┘
```

| Controle | Função | Faixa | Neutro |
|---|---|---|---|
| MIXING | mistura entre os dois decks no fone | 0 → 1 | centro = mistura igual |
| LEVEL | volume do fone | 0 → 1 | centro |

Ambos são knobs **unipolares** — o valor neutro é o centro do arco, mas o
caminho é só para um lado.

#### MIXING

Escolhe o que se ouve no fone: deck A, deck B ou a mistura dos dois. No
Rekordbox o knob gira entre os dois decks e o centro é a mistura.

```cpp
// Fração de deck B no fone: 0 = só deck A, 1 = só deck B, 0.5 = mistura
void MixerComponent::setHeadphoneMix (double bAmount)
{
    const auto b = juce::jlimit (0.0, 1.0, bAmount);

    // Ganhos constant-power, como no crossfader
    headphoneGainA = std::cos (b * juce::MathConstants<double>::halfPi);
    headphoneGainB = std::sin (b * juce::MathConstants<double>::halfPi);

    applyHeadphoneGains();
}
```

#### LEVEL

Volume geral do fone. Vai para a saída de fone, não para a mixagem principal.

```cpp
headphoneLevel.setRange (0.0f, 1.0f, 0.01f);
headphoneLevel.setValue (0.7f);
```

#### Implementação de áudio

O monitoramento de fone exige **uma segunda saída de áudio**. O
`juce::AudioDeviceManager` do djdeck (herdado de `juce::AudioAppComponent`)
configura uma única `AudioDeviceSetup` com um `outputDeviceName`.

Duas estratégias, em ordem de dificuldade:

**A) Dispositivo multicanal (recomendado).** Uma única interface com N
canais de saída — 2 estéreo para o master + 2 estéreo para o fone. O
`AudioDeviceManager` continua com um dispositivo só, mas o app roteia os
canais ele mesmo no callback de áudio.

```cpp
// No getNextAudioBlock do MainComponent
void MainComponent::getNextAudioBlock (const juce::AudioSourceChannelInfo& bufferToFill)
{
    bufferToFill.clearActiveBufferRegion();

    // Canais 0-1: master (a mixagem normal)
    mixerSource.getNextAudioBlock (bufferToFill);

    // Canais 2-3: headphone (PFL) — depende do layout do dispositivo
    if (bufferToFill.buffer->getNumChannels() >= 4)
    {
        for (int ch = 2; ch < 4; ++ch)
        {
            auto* dest = bufferToFill.buffer->getWritePointer (ch);

            for (int i = 0; i < bufferToFill.buffer->getNumSamples(); ++i)
                dest[i] = 0.0f;

            // ... somar deckA * headphoneGainA + deckB * headphoneGainB
        }
    }
}
```

> **`AudioBuffer::getBuffer()` não existe na JUCE 9.** Para escrever num
> subrange de canais usa-se `getWritePointer(int channelNumber)` — que
> devolve o ponteiro do canal inteiro, ou
> `getWritePointer(int channelNumber, int sampleIndex)` para começar num
> sample específico. Também existem `clear()`, `clear(startSample, numSamples)`
> e `clear(channel, startSample, numSamples)`.
> `juce::AudioBuffer` está em
> `juce_audio_basics/buffers/juce_AudioSampleBuffer.h`.

O `AudioDeviceSetup` tem `outputChannels` (um `BigInteger` com os canais
ativos) — é ele que habilita os canais 2 e 3.

**B) Dispositivo de fone separado.** Requer uma segunda
`AudioDeviceSetup` e um segundo callback de áudio. O `AudioDeviceManager`
não suporta isso nativamente — é preciso um `juce::AudioDeviceManager`
adicional ou um callback próprio.

> `juce::AudioDeviceManager::AudioDeviceSetup` tem `outputDeviceName`,
> `inputDeviceName`, `sampleRate`, `bufferSize`, `inputChannels`,
> `outputChannels`, `useDefaultInputChannels` e `useDefaultOutputChannels`.
> `getAudioDeviceSetup()` e `setAudioDeviceSetup(const AudioDeviceSetup&,
> bool treatAsChosenDevice)` leem e escrevem a configuração.
> A classe está em `juce_audio_devices/audio_io/juce_AudioDeviceManager.h`.

**Estado no djdeck:** nada disso existe. O `MainComponent` atual usa
`setAudioChannels(0, 2)` — duas saídas estéreo, master apenas.

### 5.10 Crossfader

#### Especificação

Fader **horizontal** no fundo do mixer, entre os dois canais.

- Posição central = mistura equilibrada (0 dB em ambos)
- Todo à esquerda = deck A no máximo, deck B em -∞
- Todo à direita = deck B no máximo, deck A em -∞
- Botões de atribuição **1** e **2** acima do crossfader: a qual lado cada
  deck é atribuído

> Os botões 1/2 são **atribuição ao crossfader**, não seleção de deck. O deck
> ativo é outro conceito.

#### Onde aplicar o ganho

O `MixerAudioSource` não tem ganho por fonte, então o crossfader é aplicado
dentro de cada `DeckPlayer`, **multiplicando** o ganho do fader de canal:

```cpp
// No DeckPlayer
void DeckPlayer::setCrossfadeGain (float g)
{
    crossfadeGain = g;
    applyGain();
}

void DeckPlayer::applyGain()
{
    const auto linear = juce::Decibels::decibelsToGain (trimDb)
                      * juce::jlimit (0.0f, 1.0f, (float) channelGain)
                      * crossfadeGain;
    transportSource.setGain (linear);
}
```

#### Curva do crossfader

O crossfader não é linear no ganho — a percepção de volume não é linear
no ganho. O Rekordbox oferece curvas ("linear" e "constant power"). A
padrão em software DJ é **constant power**, que preserva a energia percebida
na saída:

```cpp
// Posição do crossfader: -1.0 (deck A) .. +1.0 (deck B)
// Retorna o par de ganhos (deckA, deckB) em escala linear

void CrossfaderComponent::computeGains (double position,
                                        float& gainA, float& gainB) const
{
    // Normaliza para 0..1
    const auto t = juce::jlimit (0.0, 1.0, (position + 1.0) * 0.5);

    // Constant power: as duas somam em potência constante
    gainA = std::cos (t * juce::MathConstants<double>::halfPi);
    gainB = std::sin (t * juce::MathConstants<double>::halfPi);
}
```

No centro (`t = 0.5`): `gainA = gainB = 0.707` — cada deck a -3 dB, com a
mesma energia total. Nas pontas: um em 1.0, o outro em 0.0.

#### Layout

```
        ┌─────────────────────────────────────────┐
        │  [1]  [2]        ← atribuição ao crossfader│
        │                                         │
        │  ──────────●────────────                │  ← fader horizontal
        │            A        B                   │
        └─────────────────────────────────────────┘
```

O botão **1** fica à esquerda, o **2** à direita, com o knob embaixo.

---

## 6. Elementos de interface

Todos os controles visuais são desenhados por um **LookAndFeel único**,
`RekordboxLookAndFeel`, derivado de `juce::LookAndFeel_V4`. O LookAndFeel é
aplicado uma única vez no `MainComponent` e vale para todos os filhos.

> **Ordem de declaração importa.** O LookAndFeel precisa ser declarado
> **antes** dos widgets que o usam no arquivo de cabeçalho — caso contrário
> é destruído antes deles e o app quebra ao fechar. No `MainComponent.h` o
> `lookAndFeel` já está declarado no fim dos members; ao introduzir novos
> componentes, mantenha-o como **último** member.

```cpp
// MainComponent.h — ordem correta
class MainComponent : public juce::AudioAppComponent
{
    ...
    juce::LookAndFeel_V4 lookAndFeel;   // por último
};
```

### 6.1 Knob

Knob rotativo com um **indicador**. Usado para TRIM, HIGH, MID, LOW, FILTER.

#### Aparência

```
      ┌───┐
    ╱       ╲        ← corpo circular escuro (#282828)
   │    │    │       ← indicador branco, apontando para o valor
    ╲       ╱
      └───┘
     TRIM              ← label abaixo, cinza
```

- Corpo: `panelRaised` (#282828), contorno `separator` (#323232)
- Indicador: linha branca de 2 px, do centro até 70% do raio
- Arco de valor: opcional, na cor de destaque

#### Implementação

Um `juce::Slider` com `RotaryVerticalDrag` e um `LookAndFeel` que desenha o
indicador.

```cpp
class KnobComponent : public juce::Slider
{
public:
    KnobComponent (juce::String labelToUse)
        : juce::Slider (juce::Slider::SliderStyle::RotaryVerticalDrag),
          caption (labelToUse)
    {
        setTextBoxStyle (juce::Slider::TextBoxBelow, false, 0, 0);
        setVelocityBasedMode (false);
    }

    void paint (juce::Graphics& g) override
    {
        auto area = getLocalBounds();
        auto labelArea = area.removeFromBottom (14);

        const auto radius = (float) juce::jmin (area.getWidth(), area.getHeight()) * 0.5f - 2.0f;
        const auto centre = area.getCentre().toFloat();
        const auto angle = getRotaryAngle();

        // Corpo
        g.setColour (RekordboxColours::panelRaised);
        g.fillEllipse (centre.x - radius, centre.y - radius, radius * 2, radius * 2);

        g.setColour (RekordboxColours::separator);
        g.drawEllipse (centre.x - radius, centre.y - radius, radius * 2, radius * 2, 1.0f);

        // Arco de valor
        {
            // O arco parte do centro (neutro) e cresce até o valor atual.
            // Num knob bipolar o neutro é o centro da faixa; num unipolar,
            // é o mínimo.
            const auto centreAngle = bipolar ? 0.0f : startAngle;
            const auto fromAngle = juce::jmin (centreAngle, angle);
            const auto toAngle   = juce::jmax (centreAngle, angle);

            if (toAngle - fromAngle > 0.001f)
            {
                juce::Path valueArc;
                valueArc.addCentredArc (centre.x, centre.y, radius - 1.0f, radius - 1.0f, 0.0f,
                                        fromAngle, toAngle, true);
                g.setColour (RekordboxColours::accent);
                g.strokePath (valueArc, juce::PathStrokeType (2.0f));
            }
        }

        // Indicador
        const auto indicatorLength = radius * 0.7f;
        const auto indicatorX = centre.x + std::sin (angle) * indicatorLength;
        const auto indicatorY = centre.y - std::cos (angle) * indicatorLength;

        g.setColour (RekordboxColours::textPrimary);
        g.drawLine (centre.x, centre.y, indicatorX, indicatorY, 2.0f);

        // Label
        g.setFont (juce::Font (11.0f));
        g.setColour (RekordboxColours::textSecondary);
        g.drawText (caption, labelArea, juce::Justification::centred, true);
    }

private:
    juce::String caption;

    // Knobs bipolares (EQ, TRIM, FILTER) têm o neutro no centro da faixa:
    // o valor 0 ocupa o ângulo 0 (12h) e o arco cresce para os dois lados.
    bool bipolar = true;

    static constexpr float startAngle = -juce::MathConstants<float>::pi * 0.75f;
    static constexpr float endAngle   =  juce::MathConstants<float>::pi * 0.75f;

    float getRotaryAngle() const
    {
        // valueToProportionOfLength mapeia o valor da faixa para 0..1.
        // Para bipolar, o neutro (0) fica em 0.5 — que deve virar o ângulo 0.
        const auto proportion = (float) valueToProportionOfLength (getValue());

        if (bipolar)
            return (proportion * 2.0f - 1.0f) * (endAngle - startAngle) * 0.5f;

        return startAngle + proportion * (endAngle - startAngle);
    }
};
```

> **`getProportionOfValue()` não existe na JUCE.** A API correta é
> `Slider::valueToProportionOfLength(double value)`, que é pública e
> virtual (`juce_gui_basics/widgets/juce_Slider.h`, linha 830). Ela mapeia o
> valor atual da faixa para 0..1.
>
> Para um knob **bipolar**, o `valueToProportionOfLength` devolve 0.5 quando o
> valor é o centro da faixa — por isso o ângulo é recentrado por
> `(proportion * 2 - 1)`. Sem esse ajuste, o indicador apontaria para baixo
> no neutro.

> **Nota JUCE 9:** `juce::Graphics::drawArc` e `drawPie` **não existem** na
> JUCE 9.0.5 — foram removidos. Use `juce::Path::addCentredArc()` +
> `g.strokePath(path, PathStrokeType)`. As factories `addArc`,
> `addCentredArc` e `addPieSegment` estão em
> `juce_graphics/geometry/juce_Path.h`.
>
> `juce::PathStrokeType(float thickness, JointStyle jointStyle, EndCapStyle endStyle = butt)` —
> `JointStyle` tem `mitered`, `curved`, `beveled`; `EndCapStyle` tem `butt`,
> `square`, `rounded`. Está em `juce_graphics/geometry/juce_PathStrokeType.h`.

#### Ângulos

O Rekordbox usa um arco de aproximadamente **270°**, com a posição neutra
apontando para cima. Os knobs bipolares (EQ, TRIM, FILTER) têm o centro
como neutro.

```cpp
// Slider rotativo com arco customizado
slider.setRotaryParameters (startAngleRadians, endAngleRadians, stopAtEnd);
```

> `juce::Slider::RotaryParameters` tem `startAngleRadians`, `endAngleRadians`
> e `stopAtEnd`. Os ângulos são em radianos, **sentido horário a partir do
> topo**. `setRotaryParameters(float, float, bool)` é o atalho.

### 6.2 Slider

Fader linear — usado no canal de volume (vertical) e no crossfader
(horizontal).

#### Vertical (fader de canal)

- Trilho: 4 px de largura, cor `canvas`
- Preenchimento: `accent`, da posição atual até a base
- Handle: retângulo arredondado de 18 px de altura, `textSecondary`, com
  uma linha central escura

#### Pinos de referência (slider de pitch)

O slider de pitch do deck (`DeckComponent::pitchSlider`, nomeado `"pitch"`)
recebe marcas fixas de referência, em vez de apenas o marcador de posição:

- 3 pinos horizontais de 28 px (4 px mais largos que o handle de 24 px, para
  continuarem visíveis sob ele): **mínimo**, **0%** e **máximo** da faixa
- Posições derivadas do range REAL do slider via
  `valueToProportionOfLength()` — nunca de proporções fixas, para que o pino
  central caia sempre no 0% e os extremos nos limites do range
- O pino central (0%) usa `textTertiary`; os demais, `textDisabled`
- Desenhados ANTES do preenchimento, para que a linha azul de valor os
  atravesse sem interrompê-los

Os demais sliders verticais (volume, EQ) não recebem pinos.

#### Horizontal (crossfader)

- Trilho: 4 px de altura
- Handle: losango ou cápsula, 24 px de largura

Implementação com `juce::Slider` + `LookAndFeel`:

```cpp
class RekordboxLookAndFeel : public juce::LookAndFeel_V4
{
public:
    void drawLinearSlider (juce::Graphics& g, int x, int y, int width, int height,
                           float sliderPos, float minSliderPos, float maxSliderPos,
                           juce::Slider::SliderStyle style, juce::Slider& slider) override
    {
        const auto isVertical = style == juce::Slider::LinearVertical;
        const auto centre = juce::Point<float> (x + width * 0.5f, y + height * 0.5f);

        if (isVertical)
        {
            // Trilho
            g.setColour (RekordboxColours::canvas);
            g.fillRoundedRectangle (centre.x - 2.0f, (float) y, 4.0f, (float) height, 2.0f);

            // Preenchimento
            const auto handleY = juce::jlimit (bounds.getY(), bounds.getBottom(), sliderPos);
            g.setColour (RekordboxColours::accent);
            g.fillRoundedRectangle (centre.x - 2.0f, handleY, 4.0f,
                                    (float) (y + height) - handleY, 2.0f);

            // Handle
            auto handle = juce::Rectangle<float> (centre.x - 12.0f, handleY - 9.0f, 24.0f, 18.0f);
            g.setColour (RekordboxColours::textSecondary);
            g.fillRoundedRectangle (handle, 3.0f);
            g.setColour (RekordboxColours::canvas);
            g.fillRect (handle.getCentreX() - 1.0f, handle.getY(), 2.0f, handle.getHeight());
        }
        else
        {
            // Versão horizontal, espelhada
            const auto handleX = x + width * sliderPos;
            g.setColour (RekordboxColours::canvas);
            g.fillRoundedRectangle ((float) x, centre.y - 2.0f, (float) width, 4.0f, 2.0f);

            g.setColour (RekordboxColours::accent);
            g.fillRoundedRectangle ((float) x, centre.y - 2.0f, handleX - x, 4.0f, 2.0f);

            auto handle = juce::Rectangle<float> (handleX - 9.0f, centre.y - 12.0f, 18.0f, 24.0f);
            g.setColour (RekordboxColours::textSecondary);
            g.fillRoundedRectangle (handle, 3.0f);
            g.setColour (RekordboxColours::canvas);
            g.fillRect (handle.getX(), handle.getCentreY() - 1.0f, handle.getWidth(), 2.0f);
        }
    }
};
```

> A assinatura exata de `LookAndFeel_V4::drawLinearSlider` em JUCE 9.0.5:
> ```cpp
> void drawLinearSlider (juce::Graphics&, int x, int y, int width, int height,
>                        float sliderPos, float minSliderPos, float maxSliderPos,
>                        juce::Slider::SliderStyle, juce::Slider&) override;
> ```

### 6.3 Jog wheel

O disco de manipulação. É o controle mais identificável de um software DJ e
o mais difícil de acertar.

#### Especificação

```
        ┌───────────────┐
     ╱   anel BRANCO     ╲    ← gira com a batida, com um gap no topo
    │   banda PRETA       │   ← retângulo VERMELHO = tempo da faixa
    │   anel AZUL fechado │   ← parado
    │      126.54         │   ← BPM efetivo, 15 px, branco
    │       0.00%         │   ← pitch %, 9 px
     ╲                   ╱
        └───────────────┘
```

- Disco com 102 px de diâmetro (medida do Figma)
- Quatro camadas, de fora para dentro: anel **branco** com um corte/gap
  no topo (gira com o tempo da música), banda **preta** com um retângulo
  **vermelho** (marca o tempo da faixa), anel **azul** fechado e parado,
  fundo preto
- O anel externo gira pela rotação musical: uma volta por compasso de
  4 batidas, velocidade angular constante proporcional ao BPM. O arrasto
  (scratch) soma nesse ângulo porque o `DeckComponent` move a posição do player
- O retângulo vermelho usa `positionRelative` — anda junto com a agulha móvel
  da mini waveform, não com a batida
- BPM efetivo (`bpm × (1 + pitch/100)`) no centro e pitch % abaixo: o centro
  **não gira**
- CUE button ao lado (esquerda no deck 1, direita no deck 2)
- Play/Pause abaixo do CUE

#### Comportamento

O jog wheel tem **dois modos**, alternados pelo clique no disco:

| Modo | Arrasto | Efeito |
|---|---|---|
| **Touch** (padrão) | circular | faz "scratch" — move a posição da áudio |
| **Pitch** | vertical | ajusta a velocidade de reprodução |

No modo touch, o ângulo de arrasto do mouse mapeia para deslocamento de
posição. É o inverso do que parece natural: girar o disco **para a direita**
avança a áudio.

#### Implementação

O jog wheel **não** é um `juce::Slider` — o `Slider` não tem o conceito de
rotação livre com inércia. É um `Component` customizado que captura os
eventos de mouse.

```cpp
class JogWheelComponent : public juce::Component
{
public:
    explicit JogWheelComponent (bool mirroredToUse)
        : mirrored (mirroredToUse)
    {
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (djdeck::layout::colours::Panel);
        const auto centre = getLocalBounds().getCentre().toFloat();

        // Quatro camadas — ver drawJogRings() em JogWheelComponent.cpp:
        // anel branco com gap (rotacao musical) / banda preta com retangulo
        // vermelho (tempo da faixa) / anel azul parado / fundo preto.
        drawJogRings (g, centre, 46.0f, 32.0f,
                      getPlatterAngle(), getTrackProgressAngle());

        // BPM efetivo e pitch % no centro — nao giram com o prato.
        g.setFont (juce::Font (juce::FontOptions (
            djdeck::layout::typography::fontFamily,
            djdeck::layout::jogWheel::bpm::sizePx,
            djdeck::layout::jogWheel::bpm::weight)));
        g.setColour (djdeck::layout::colours::Primary);
        g.drawText (bpmText, bpmArea, juce::Justification::centred, true);
        // pitchText vai logo abaixo, com a cor conforme o sinal
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        lastAngle = getAngleAt (e.position);
        dragging = true;
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (! dragging)
            return;

        const auto angle = getAngleAt (e.position);

        // Diferença com wrap em ±pi
        auto delta = angle - lastAngle;
        if (delta > juce::MathConstants<float>::pi)  delta -= 2.0f * juce::MathConstants<float>::pi;
        if (delta < -juce::MathConstants<float>::pi) delta += 2.0f * juce::MathConstants<float>::pi;

        lastAngle = angle;

        // Modo pitch: arrasto vertical
        if (mode == Mode::pitch)
        {
            pitchChange = juce::jlimit (-1.0f, 1.0f, pitchChange - e.getDistanceFromDragStartY() * 0.005f);
            return;
        }

        // Modo touch: arrasto circular vira deslocamento de posição.
        // Girar para a direita (delta > 0) AVANÇA a áudio.
        if (onScratch)
            onScratch (delta * 0.15f);   // ~0.15 s por radiano
    }

    void mouseUp (const juce::MouseEvent&) override { dragging = false; }

private:
    bool mirrored;
    bool dragging = false;
    float lastAngle = 0.0f;
    float pitchChange = 0.0f;

    juce::String bpmText = "--.--";
    juce::String pitchText = "0.00%";

    enum class Mode { touch, pitch };
    Mode mode = Mode::touch;

    std::function<void (float)> onScratch;

    // Ângulo do ponteiro em torno do centro, em radianos, 0 = topo
    float getAngleAt (juce::Point<float> position) const
    {
        auto area = getLocalBounds().toFloat();
        const auto centre = area.getCentre();
        const auto delta = position - centre;

        auto angle = std::atan2 (delta.x, -delta.y);   // 0 = topo, horário
        return angle;
    }
};
```

> `juce::Path::addCentredArc` usa **0 = topo, sentido horário** — o mesmo
> sistema do `getAngleAt` acima, o que evita conversões.

**O `mirrored` só afeta a posição dos botões laterais** (CUE e play/pause ao
lado do disco), não o sentido da rotação.

#### Marcadores de faixa do pitch

A borda do disco mostra a faixa de pitch disponível. O segmento atual é
destacado em vermelho:

```cpp
// Segmento ativo (vermelho) na borda do disco
juce::Path pitchSegment;
pitchSegment.addCentredArc (centre.x, centre.y, radius - 1.0f, radius - 1.0f, 0.0f,
                            startAngle, endAngle, true);
g.setColour (RekordboxColours::cue);
g.strokePath (pitchSegment, juce::PathStrokeType (3.0f));
```

### 6.4 Botões

Botões retangulares com cantos levemente arredondados. Estados:

| Estado | Fundo | Texto |
|---|---|---|
| Normal | `panelRaised` (#282828) | `textSecondary` |
| Hover | `hover` (#2A2A2A) | `textPrimary` |
| Pressionado | `accent` (#007DE1) | `textPrimary` |
| Toggle on | `accent` (#007DE1) | `textPrimary` |
| Desabilitado | `panel` | `textDisabled` |

```cpp
class RekordboxLookAndFeel : public juce::LookAndFeel_V4
{
public:
    void drawButtonBackground (juce::Graphics& g, juce::Button& button,
                               const juce::Colour& backgroundColour,
                               bool shouldDrawButtonAsHighlighted,
                               bool shouldDrawButtonAsDown) override
    {
        auto area = button.getLocalBounds().toFloat().reduced (1.0f);
        const auto cornerSize = 3.0f;

        juce::Colour fill = backgroundColour;
        if (shouldDrawButtonAsDown)
            fill = RekordboxColours::accent;
        else if (shouldDrawButtonAsHighlighted)
            fill = RekordboxColours::hover;

        g.setColour (fill);
        g.fillRoundedRectangle (area, cornerSize);

        g.setColour (RekordboxColours::separator);
        g.drawRoundedRectangle (area, cornerSize, 1.0f);
    }

    void drawButtonText (juce::Graphics& g, juce::TextButton& button,
                         bool isMouseOverButton, bool isButtonDown) override
    {
        g.setFont (getTextButtonFont (button, button.getHeight()));

        auto colour = button.findColour (button.getToggleState()
                                            ? juce::TextButton::textColourOnId
                                            : juce::TextButton::textColourOffId);
        if (! button.isEnabled())
            colour = colour.withMultipliedAlpha (0.5f);

        g.setColour (colour);
        g.drawFittedText (button.getButtonText(), 2, 2,
                          button.getWidth() - 4, button.getHeight() - 4,
                          juce::Justification::centred, 2);
    }
};
```

> `LookAndFeel_V4::drawButtonBackground` em JUCE 9.0.5:
> ```cpp
> void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour& backgroundColour,
>                            bool shouldDrawButtonAsHighlighted, bool shouldDrawButtonAsDown) override;
> ```
> `drawButtonText(juce::Graphics&, juce::TextButton&, bool isMouseOverButton, bool isButtonDown)`
> vem de `juce::Button::LookAndFeelMethods`.

### 6.5 Pads (Hot Cue / Beat Jump)

Grade de 8 pads, 4×2, no deck. As cores de `RekordboxColours::hotCue[]`.

```
  ┌────┬────┐
  │ A  │ E  │
  ├────┼────┤
  │ B  │ F  │
  ├────┼────┤
  │ C  │ G  │
  ├────┼────┤
  │ D  │ H  │
  └────┴────┘
```

Cada pad mostra a **letra** e, quando definido, o **timestamp** da posição
de cue.

```cpp
class HotCuePadsComponent : public juce::Component
{
public:
    HotCuePadsComponent()
    {
        for (int i = 0; i < 8; ++i)
        {
            padButtons[i] = std::make_unique<juce::TextButton> (juce::String ((char) ('A' + i)));
            padButtons[i]->setClickingTogglesState (true);
            padButtons[i]->addListener (this);
            addAndMakeVisible (*padButtons[i]);
        }
    }

    void resized() override
    {
        auto area = getLocalBounds();
        const auto padW = area.getWidth() / 4;
        const auto padH = area.getHeight() / 2;

        for (int i = 0; i < 8; ++i)
        {
            const auto row = i / 4;
            const auto col = i % 4;

            auto r = area.removeFromTop (padH).removeFromLeft (padW);
            padButtons[i]->setBounds (r.reduced (2));
        }
    }

private:
    std::unique_ptr<juce::TextButton> padButtons[8];
};
```

Para colorir cada pad individualmente, defina a cor **no próprio botão** —
o LookAndFeel global não distingue um pad de outro:

```cpp
padButtons[i]->setColour (juce::TextButton::buttonOnColourId,
                          RekordboxColours::hotCue[i]);
```

O **Beat Jump** tem a mesma estrutura de grade, mas os rótulos são
fracões de batida (1/8, 1/4, 1/2, 1, 2, 4, 8) em vez de letras.

---

## 7. Deck

### 7.1 Cabeçalho do deck

```
┌────────────────────────────────────────────────────────────┐
│ (1) ▣  Título da Faixa                     140.00  │ Gm    │ [SYNC]   │
│        Artista                                        │       │ [MASTER] │
│                                    -05:10.5  00:00.4  │       │          │
└────────────────────────────────────────────────────────────┘
```

| Elemento | Posição | Estilo |
|---|---|---|
| Número do deck | topo esquerdo | 14 px, bold, branco |
| Capa/arte | após o número | placeholder de 36×36 px com ícone de disco |
| Título | após a capa | 15 px, bold, branco |
| Artista | abaixo do título | 11 px, plain, cinza |
| BPM | coluna esquerda do nó BPM/key (70%) | 11 px, plain, branco; `--.--` se desconhecido |
| Tom | coluna direita do nó BPM/key (30%) | 11 px, plain, cinza; `--` se desconhecido |
| Tempo decorrido | abaixo | 14 px, bold, cinza |
| Tempo regressivo | abaixo | 14 px, bold; laranja nos últimos 10 s |
| SYNC | topo direito | 64×20 px; azul quando ativo |
| MASTER | abaixo do SYNC, mesma coluna | 64×20 px; laranja quando ativo |
| GRID | imediatamente à esquerda do MASTER, mesma linha | 52×20 px; abre/fecha o editor de grade |

As posições de SYNC, MASTER e GRID vêm da função pura
`djdeck::headerLayout::calculate()` em `Source/DeckHeaderLayout.h`, usada
tanto por `DeckHeaderComponent::resized()` quanto por `DeckComponent::resized()`.
O GRID fica a 4 px à esquerda do MASTER, na mesma linha; as coordenadas antigas
do Figma o colocavam sobreposto a SYNC/MASTER.

### 7.2 Layout do deck

O deck 1 e o deck 2 são o **mesmo componente**, com `mirrored` invertido.
Dentro do deck:

```
┌──────────────────────────────────────────┐
│  DeckHeaderComponent                     │  ← info da faixa
├──────────────────────────────────────────┤
│  MiniWaveformComponent                   │  ← onda estática, agulha móvel, sem grade
├────────────────────┬─────────────────────┤
│                    │                     │
│  BeatJumpComponent │  JogWheelComponent  │  ← deck 1: beat jump à esquerda
│  OU                │      + CUE          │
│  HotCuePadsComponent│     + Play         │  ← deck 2: hot cue à direita
│                    │                     │
├────────────────────┴─────────────────────┤
│  Rodapé: slider de posição na faixa (seek)│
└──────────────────────────────────────────┘
```

As geometrias do slider e da grade de pads vêm de
`Source/DeckTransportLayout.h` (`DeckTransportLayout::calculate`), uma função
pura coberta por `tests/test_deck_transport_layout.cpp`. Antes os componentes
de pads existiam como membros do deck mas nunca entravam na árvore e não
recebiam bounds — por isso não apareciam.

### 7.3 Espelhamento

O `mirrored` controla:

| Elemento | `mirrored = false` (deck 1) | `mirrored = true` (deck 2) |
|---|---|---|
| Grade de pads | à esquerda | à direita |
| Jog wheel | à direita | à esquerda |
| CUE / Play | à esquerda do jog | à direita do jog |
| Rótulos de EQ | à direita | à esquerda |

### 7.4 Estado atual

O cabeçalho atual está implementado em `Source/DeckHeaderComponent.cpp` e usa
as coordenadas de `Source/layout.json`. Ele inclui:

- placeholder de capa/arte;
- número do deck;
- título e artista;
- BPM e tom em colunas separadas de 70% / 30%;
- tempo decorrido e regressivo;
- botões SYNC e MASTER empilhados no canto direito.

A cobertura automatizada está em `tests/test_deckheader.cpp`.

---

## 8. Biblioteca

### 8.1 Estrutura

```
LibraryComponent
├── LibraryTreeView        (árvore, 249 px)
│   └── LibraryTreeModel
└── PlaylistComponent      (lista, 1203 px)
    ├── TableListBox com cabeçalho e sete colunas
    └── LibraryStore / LibraryDatabase (persistência SQLite)
```

### 8.2 Árvore de navegação

O `juce::TreeView` da JUCE 9 usa `juce::TreeViewItem` — a classe está em
`juce_gui_basics/widgets/juce_TreeView.h` (não em arquivo separado), e
`setRootItem()` recebe um `TreeViewItem*`.

```cpp
class LibraryTreeModel : public juce::TreeViewItem
{
public:
    LibraryTreeModel (const juce::String& name) : title (name) {}

    void paintItem (juce::Graphics& g, int width, int height) override
    {
        // Desenha o ícone + o texto
    }

    void itemClicked (const juce::MouseEvent&) override { }
    void itemDoubleClicked (const juce::MouseEvent&) override { }

    juce::String title;
};

void LibraryComponent::buildTree()
{
    auto root = std::make_unique<LibraryTreeModel> ("Collection");
    root->addSubItem (std::make_unique<LibraryTreeModel> ("Playlists"));
    root->addSubItem (std::make_unique<LibraryTreeModel> ("Explorer"));

    treeView.setRootItem (root.get());
    treeRoot = std::move (root);   // o TreeView não toma posse
}
```

> `juce::TreeViewItem` tem `addSubItem(TreeViewItem*, int insertPosition = -1)`,
> `paintItem(Graphics&, int width, int height)`, `itemClicked(...)`,
> `itemDoubleClicked(...)` e `createItemComponent()`. **O `TreeView` não tem
> posse do root** — guarde-o como member.
>
> O método de desenho chama-se **`paintItem`**, não `paintTreeItem`. Se
> quiser desenhar o botão de expandir, há
> `paintOpenCloseButton(Graphics&, const Rectangle<float>&, Colour, bool)`.

Nós esperados, espelhando o Rekordbox:

| Nó | ícone | expansível |
|---|---|---|
| Collection | nota musical | não |
| Playlists | lista | sim |
| Explorer | pasta | sim |
| Devices | — | não |
| Histories | — | não |
| Recordings | — | não |

### 8.3 Tabela de faixas

O `juce::TableListBox` com um `TableListBoxModel`. O modelo atual do djdeck
(`Source/PlaylistComponent.cpp`) implementa cinco colunas: Título / Artista,
Álbum, Gênero, Rating e Duração.

As colunas são declaradas no **header** do `TableListBox`, não no modelo:

```cpp
// No construtor do componente. fromUTF8() e obrigatorio em C++17:
// o construtor String(const char*) da JUCE 9 assume ASCII.
playlistTable.getHeader().addColumn (juce::String::fromUTF8 (u8"Título / Artista"), infoColumn, 300);
playlistTable.getHeader().addColumn (juce::String::fromUTF8 (u8"Álbum"), albumColumn, 180);
playlistTable.getHeader().addColumn (juce::String::fromUTF8 (u8"Gênero"), genreColumn, 150);
playlistTable.getHeader().addColumn (juce::String::fromUTF8 (u8"Rating"), ratingColumn, 90);
playlistTable.getHeader().addColumn (juce::String::fromUTF8 (u8"Duração"), lengthColumn, 80);
```

> `juce::TableListBox::getHeader()` retorna um
> `juce::TableHeaderComponent&`, que tem
> `addColumn(const String& columnName, int columnId, int width)` e
> `setColumnWidth(int columnId, int newWidth)`.

Colunas alvo, da referência:

| Coluna | Conteúdo |
|---|---|
| # | número + marcador de cue |
| Preview | miniatura da waveform, colorida, com hot cues A–H |
| Title | título branco, artista cinza |
| Artist | |
| BPM | "140.00" + key "Gm" |
| Album | |
| Genre | |
| Rating | 5 estrelas, preenchidas em âmbar `#DEAB38` |
| Time | duração |

```cpp
void TrackListModel::paintCell (juce::Graphics& g, int rowNumber, int columnId,
                                int width, int height, bool rowIsSelected)
{
    if (rowNumber < 0 || rowNumber >= tracks.size())
        return;

    const auto& track = tracks[rowNumber];

    switch (columnId)
    {
        case columnTitle:
            // Título branco, artista cinza
            break;

        case columnRating:
        {
            // 5 estrelas
            for (int i = 0; i < 5; ++i)
            {
                g.setColour (i < track.rating ? RekordboxColours::rating
                                              : RekordboxColours::textDisabled);
                // desenho da estrela
            }
            break;
        }
    }
}
```

### 8.4 Mini waveform na coluna Preview

A prévia é a mesma waveform da big waveform, reduzida. O `AudioThumbnail`
desenha em qualquer resolução — basta dar a ele a área pequena da coluna:

```cpp
void TrackPreviewComponent::paint (juce::Graphics& g)
{
    auto area = getLocalBounds();

    g.setColour (RekordboxColours::canvas);
    g.fillRect (area);

    if (thumbnail.getTotalLength() > 0.0)
    {
        g.setColour (RekordboxColours::waveMid);
        thumbnail.drawChannel (g, area, 0.0, thumbnail.getTotalLength(), 0, 1.0f);
    }

    // Marcadores de hot cue A-H, na cor de cada pad
    for (int i = 0; i < hotCueTimes.size(); ++i)
    {
        const auto x = area.getX() + (int) ((hotCueTimes[i] / thumbnail.getTotalLength())
                                            * area.getWidth());
        g.setColour (RekordboxColours::hotCue[i]);
        g.fillRect (x, area.getY(), 2, area.getHeight());
    }
}
```

### 8.5 Divisor redimensionável

**`juce::SplitterComponent` não existe na JUCE 9.** A implementação atual usa
larguras explícitas, alinhadas ao Figma: a árvore ocupa 249 px e a lista de
faixas usa o restante da largura. Um divisor redimensionável poderia ser
adicionado futuramente com `juce::StretchableLayoutManager` +
`juce::StretchableLayoutResizerBar`, mas não é usado na release `v0.7.1`.

A geometria canônica é gerada a partir de `Source/layout.json`; o exemplo
abaixo documenta a alternativa da JUCE 9, não o código vigente.

```cpp
class LibraryComponent : public juce::Component
{
private:
    juce::StretchableLayoutManager layoutManager;

    void resized() override
    {
        layoutManager.setItemLayout (0, 150, 600, 300);   // árvore
        layoutManager.setItemLayout (1, 200, -0.5, -0.7); // lista

        Component* comps[] = { &treeView, &trackList };
        layoutManager.layOutComponents (comps, 2,
                                       0, 0, getWidth(), getHeight(),
                                       false,  // vertically = false → lado a lado
                                       true);  // preenche a altura toda
    }
};
```

> `juce::StretchableLayoutManager::setItemLayout(int itemIndex, double minimumSize,
> double maximumSize, double preferredSize)` — números **negativos** são
> proporções do espaço disponível.
>
> `layOutComponents` tem **dois parâmetros `bool` no final**, além dos
> inteiros:
> ```cpp
> void layOutComponents (Component** components, int numComponents,
>                        int x, int y, int width, int height,
>                        bool vertically, bool resizeOtherDimension);
> ```
> - `vertically = false` → os componentes são distribuídos **ao longo do eixo
>   X**, cada um recebendo a sua **largura**. É o caso da biblioteca, onde
>   árvore e lista ficam lado a lado.
> - `vertically = true` → distribute ao longo do **eixo Y**, cada um
>   recebendo a sua **altura**. É o caso de uma pilha vertical de painéis.
>
> Com `resizeOtherDimension = true`, os componentes também preenchem a
> dimensão perpendicular (a árvore ocupa a altura toda).
>
> `juce::StretchableLayoutResizerBar` fica em
> `juce_gui_basics/layout/juce_StretchableLayoutResizerBar.h`.

### 8.5 Navegação de pastas e playlists

A árvore tem três raízes funcionais — `Biblioteca` (todas as faixas),
`Playlists` (pastas e playlists persistidas em SQLite) e `Explorer` (pastas do
sistema operativo). `Devices`, `Histories` e `Recordings` são nós inertes: não
recebem seleção e têm o texto a 50% de opacidade, para não parecer um bug de
"cliquei e nada aconteceu".

**Quatro modos de visão da tabela** (`PlaylistComponent::ViewMode`):

| Modo | Origem das linhas |
|---|---|
| `all` | todas as faixas da biblioteca |
| `playlist` | faixas de uma playlist, na ordem `playlist_tracks.position` |
| `playlistFolderUnion` | união deduplicada das playlists da pasta **e das subpastas** (CTE recursiva, `ORDER BY track_id`) |
| `path` | faixas cujo caminho está sob a pasta do disco |

`visibleRows` é o mapa **linha visível → índice em `songs`**. Toda a leitura da
tabela passa por ele (`getNumRows`, `paintCell`, duplo-clique, menu de contexto
e sobretudo `getDragSourceDescription`). Sem esse mapa, arrastar a linha 2 de
uma playlist filtrada carregaria a faixa 2 da lista completa — um bug silencioso
que foi coberto por teste de regressão.

**Filtro de caminho** (`LibraryPathFilter.h`): normaliza `\` para `/`, compara
case-insensitive e exige limite de separador no prefixo. Assim `D:\Music` nunca
casa `D:\Music2`. É header-only e puro, sem GUI.

**Drag tipado:** a tabela produz um `PlaylistDragPayload` (com `trackId`,
BPM, tom e grade), não uma `String`. Só um nó `playlist` aceita esse payload;
texto externo arrastado para a árvore é ignorado.

**Explorer assíncrono:** um `juce::TimeSliceThread` partilhado e um
`juce::DirectoryContentsList` por pasta aberta, com
`setDirectory(dir, true, false)` (só diretórios, sem filtro de ficheiros).
A callback `changeListenerCallback` chega na message thread, por isso atualizar
a árvore é seguro. Colapsar descarta o scanner; reexpandir revarre.

**Duas decisões de API que explicam o desenho:**

- `FileTreeComponent` **não foi usado**: é um `TreeView` completo e não cabe
  como nó dentro das nossas três raízes. O ganho real — leitura assíncrona —
  vem de `TimeSliceThread` + `DirectoryContentsList`.
- A ordem de destruição é crítica: `treeView.setRootItem(nullptr)` → os nós
  descartam os `DirectoryContentsList` → `directoryThread.stopThread(2000)`.
  Inverter é use-after-free.

**Fronteira de segurança:** nenhuma operação desta área apaga ou renomeia
ficheiros de áudio no disco. "Excluir" remove apenas o registro virtual do
SQLite (as tabelas `playlist_folders`, `playlists` e `playlist_tracks`).

---

## 9. Arquitetura de componentes

### 9.1 Regras

1. **Um componente por arquivo.** Nome do arquivo = nome da classe.
2. **Sem estado global.** Cada componente recebe o que precisa no
   construtor.
3. **LookAndFeel único**, aplicado no `MainComponent`.
4. **Componentes de deck espelhados** via parâmetro `bool mirrored`, não via
   subclasses duplicadas.
5. **DSP dentro do `DeckPlayer`.** Os componentes de UI não tocam em áudio —
   eles chamam métodos do player (`setTrimDb`, `setEqGain`, `setCrossfadeGain`).

### 9.2 Divisão de responsabilidade

```
DeckComponent  ──UI──▶  DeckPlayer  ──DSP──▶  áudio
       │                              ▲
       └── botões, sliders, pads      │
                                      └── setTrimDb / setEq / setFilter / setCrossfade
```

O `DeckPlayer` é a **única** classe que toca no áudio. A UI só chama
setters. Isso mantém o DSP testável isoladamente e evita que a thread de GUI
escreva em coeficientes de filtro em uso.

### 9.3 Onde cada coisa vive

| Classe | Responsabilidade |
|---|---|
| `MainComponent` | layout raiz, LookAndFeel, ponte com o áudio |
| `DeckPlayer` | áudio do deck: transporte, DSP, ganho |
| `DeckComponent` | UI do deck (header, pads, jog) |
| `MixerComponent` | UI do mixer (strips, crossfader) |
| `ChannelStripComponent` | UI de um canal |
| `BigWaveformComponent` | a onda rolante de topo |
| `LibraryComponent` | biblioteca + árvore |
| `RekordboxLookAndFeel` | desenho de todos os widgets |
| `RekordboxColours` | paleta |

---

## 10. Migração da API JUCE 9: armadilhas conhecidas

Verificadas no código-fonte da JUCE 9.0.5. Estas são APIs que **existiam em
versões anteriores** ou que têm nome parecido — compilam errado ou não
compilam.

| API antiga / inexistente | O que usar em JUCE 9.0.5 |
|---|---|
| `Graphics::drawArc(...)` | `Path::addCentredArc(...)` + `g.strokePath(path, PathStrokeType)` |
| `Graphics::drawPie(...)` | `Path::addPieSegment(...)` + `g.fillPath(path)` |
| `Slider::getProportionOfValue()` | `Slider::valueToProportionOfLength(getValue())` |
| `juce::MapRange<float>` | `juce::jmap(val, srcMin, srcMax, dstMin, dstMax)` |
| `juce::IIR::Filter` (audio_basics) | `juce::IIRFilter` |
| `juce::IIR::Coefficients` (audio_basics) | `juce::IIRCoefficients` |
| `juce::SplitterComponent` | `juce::StretchableLayoutManager` + `StretchableLayoutResizerBar` |
| `Grid::setCol(n, ...)` / `setRow(n, ...)` | `grid.templateColumns` / `grid.templateRows` (arrays de `TrackInfo`) + `GridItem::setArea(...)` |
| `dsp::FFT::getMagnitude()` / `getPhase()` | `performRealOnlyForwardTransform()` / `performFrequencyOnlyForwardTransform()` |
| `setDoubleClickReturnValue(val, bool)` | `setDoubleClickReturnValue(bool enabled, double value)` — **bool primeiro** |
| `juce::String ("Título")` (`const char*`) | `juce::String::fromUTF8 (u8"Título")` — o construtor `String(const char*)` usa `CharPointer_ASCII` |

`String(const char*)` **não decodifica UTF-8**. Em JUCE 9 ele chama
`CharPointer_ASCII`, cujo `operator*` devolve `(juce_wchar) (uint8) *data` —
cada byte do UTF-8 vira um code point Latin-1. Assim `Título` (54 **C3 AD**
...) vira `TÃ` + U+00AD (soft hyphen invisível), exibido como `TÃtulo`; e
`Álbum` (**C3 81** ...) vira `Ã` + U+0081 (caixa de substituição). A flag `/utf-8` do MSVC apenas garante que o compilador
leia o arquivo-fonte corretamente; ela **não** conserta a conversão em runtime.
Só quebra o que tem acento — `Artista`, `BPM` e `Tonalidade` ficam intactos e
esse padrão é o diagnóstico. Todo literal acentuado que chega a `juce::String`
precisa de `fromUTF8(u8"...")`; `tests/test_ui_utf8.cpp` varre `Source/` para
impedir regressões.

### 10.1 Mudanças de módulo

| Classe | Módulo em JUCE 9 |
|---|---|
| `juce::AudioProcessor` | `juce_audio_processors_headless` |
| `juce::AudioTransportSource` | `juce_audio_devices` (era `audio_basics`) |
| `juce::AudioThumbnail` | `juce_audio_utils` |

O `CMakeLists.txt` do djdeck já linka `juce::juce_audio_utils`, que depende
de `juce_audio_processors` → `juce_audio_processors_headless`. Portanto
`juce::AudioProcessor` já está disponível.

### 10.2 `juce::Grid` — a API mudou

Em JUCE 9 o Grid segue o modelo do CSS Grid. Não existem `setCol`/`setRow`:

```cpp
// Definição das tracks (colunas/linhas)
juce::Grid grid;

grid.templateColumns = { juce::Grid::TrackInfo (juce::Grid::Fr (4)),   // deck A
                         juce::Grid::TrackInfo (juce::Grid::Fr (1)),   // mixer
                         juce::Grid::TrackInfo (juce::Grid::Fr (4)) }; // deck B

grid.setGap (juce::Grid::Px (2));

// Itens posicionados
grid.items.add (juce::GridItem (deckA).withArea (juce::GridItem::Property (0),
                                                 juce::GridItem::Property (0)));
grid.items.add (juce::GridItem (mixer).withArea (juce::GridItem::Property (0),
                                                 juce::GridItem::Property (1)));
grid.items.add (juce::GridItem (deckB).withArea (juce::GridItem::Property (0),
                                                 juce::GridItem::Property (2)));

// Layout
grid.performLayout (getLocalBounds());
```

> `juce::Grid::TrackInfo` aceita `Px` ou `Fr`. `juce::Grid::Px` e
> `juce::Grid::Fr` são structs distintas — `Fr` só aceita inteiros.
> `juce::GridItem::Property` aceita `int`, `String`, `Span` ou
> `Keyword::autoValue`. `withArea(Property rowStart, Property columnStart)`
> ocupa 1×1; a sobrecarga de 4 argumentos define o span.
> `juce::Grid` está em `juce_gui_basics/layout/juce_Grid.h` e
> `juce::GridItem` em `juce_gui_basics/layout/juce_GridItem.h`.

### 10.3 FFT — para a onda em 3 camadas (fase futura)

A onda em 3 camadas (low/mid/high) exige análise espectral. Em JUCE 9 o
`juce::dsp::FFT` **não tem** `getMagnitude()`/`getPhase()`:

```cpp
// JUCE 9 — só existem estas
void perform (const Complex<float>* input, Complex<float>* output, bool inverse) const noexcept;
void performRealOnlyForwardTransform (float* inputOutputData,
                                      bool onlyCalculateNonNegativeFrequencies = false) const noexcept;
void performFrequencyOnlyForwardTransform (float* inputOutputData,
                                           bool onlyCalculateNonNegativeFrequencies = false) const noexcept;
int getSize() const noexcept;
```

O tipo complexo é `juce::dsp::Complex<float>` (alias de `std::complex<float>`).

Fluxo para obter as três bandas:

```cpp
// 1) Janela (Hann) para reduzir leakage
juce::dsp::WindowingFunction<float> windowing (fftSize,
                            juce::dsp::WindowingFunction<float>::hann);
windowing.multiplyWithWindowingTable (timeDomain, fftSize);

// 2) FFT
juce::dsp::FFT fft (fftOrder);          // tamanho = 2^order
fft.performRealOnlyForwardTransform (timeDomain, true);

// 3) Magnitudes — o resultado JÁ É a magnitude
//    (performFrequencyOnlyForwardTransform faz isso direto)
```

> `juce::dsp::WindowingFunction<FloatType>` tem
> `WindowingMethod { rectangular, triangular, hann, hamming, blackman,
> blackmanHarris, flatTop, kaiser }` e
> `multiplyWithWindowingTable(FloatType*, size_t)`.
> `juce::dsp::FFT` está em `juce_dsp/frequency/juce_FFT.h`; a
> `WindowingFunction` em `juce_dsp/frequency/juce_Windowing.h`.

**Ordem de execução:** esta seção documenta a API para quando a onda em 3
camadas for implantada. A primeira fase usa a big waveform padrão (min/max),
que não precisa de FFT.

### 10.4 Formato `.dat` — pré-computar picos

Para zoom fluido e para a prévia na biblioteca, o padrão é pré-computar os
picos min/max fora da thread de áudio. O formato `.dat` do
[audiowaveform](https://github.com/bbc/audiowaveform) é a referência padrão
da indústria:

```
Header (v2, 24 bytes, little-endian)
  int32_t   version = 2
  uint32_t  flags        (bit 0: 1 = 8-bit, 0 = 16-bit)
  int32_t   sample_rate
  int32_t   samples_per_pixel
  uint32_t  length       (número de pares min/max por canal)
  int32_t   channels

Dados: pares (min, max) interleaved por canal
  16-bit: int16_t, faixa -32768..+32767
  8-bit:  int8_t,  faixa -128..+127
```

Para o djdeck, um formato próprio simplificado em memória é suficiente — o
`.dat` importa se a compatibilidade com arquivos do Rekordbox for objetivo.

---

## 11. Estado atual vs. alvo

Verificado na release `v0.7.1`.

| Área | Estado | Observação |
|---|---|---|
| Layout raiz | ✅ completo | Big waveforms (137 px), decks+mixer (242 px) e biblioteca (434 px), com medidas do Figma |
| Fonte de verdade do layout | ✅ centralizada | `Source/layout.json` gera `Source/LayoutConfig.hpp` durante o build |
| Big waveform | ✅ presente | `BigWaveformComponent` — agulha fixa no centro, onda rolante, janela simétrica de 30 s |
| Waveform do deck | ✅ presente | `MiniWaveformComponent` — faixa estática, agulha móvel esquerda → direita, **sem grade** (a grade fica só na big waveform) |
| Carregamento da waveform | ✅ OK | Usa `FileInputSource` (não carrega arquivo inteiro em memória) |
| Mixer (UI) | ✅ presente | `MixerComponent` + `ChannelStripComponent` × 2 |
| TRIM | ✅ presente | Knob bipolar ±12 dB |
| EQ 3 bandas | ✅ presente | Low shelf 250 Hz, peak 1 kHz, high shelf 4 kHz — ±12 dB |
| Filtro | ✅ presente | Passa-baixa / passa-alta bipolar |
| Fader de canal | ✅ presente | `volumeFader`, faixa linear 0–1 |
| VU meter | ✅ presente | `VUMeterComponent` — decay em domínio linear, escala dB, LED de clip |
| Crossfader | ✅ presente | `CrossfaderComponent` — curva constant power, aplicado no `DeckPlayer` |
| MIXING / LEVEL (fone) | ✅ presente | `mixingFader` + `levelFader` no `MixerComponent` (segunda saída de áudio ainda não) |
| Knob | ✅ presente | `KnobComponent` — rotativo, bipolar/unipolar, arco de valor |
| Jog wheel | ✅ presente | `JogWheelComponent` — modo touch (scratch) e pitch (vertical); anel branco gira com a batida, retângulo vermelho marca o tempo da faixa, anel azul fechado e parado |
| Pads (hot cue / beat jump) | ✅ visíveis | `HotCuePadsComponent` + `BeatJumpComponent`, adicionados à árvore do deck com bounds espelhados dentro de cada deck |
| Slider de posição | ✅ presente | `positionSlider` no rodapé de cada deck, ligado a `DeckPlayer::setAudiblePosition()`; sem STOP nem setas << / >> |
| Cabeçalho do deck | ✅ presente | `DeckHeaderComponent` — capa/arte, número, título, artista, BPM (70%), tom (30%), tempos e SYNC/MASTER empilhados; GRID à esquerda do MASTER |
| LookAndFeel | ✅ customizado | `RekordboxLookAndFeel` — desenho de knobs, sliders, botões, VU meter |
| Biblioteca em árvore | ✅ presente | `LibraryComponent` + `LibraryTreeModel`; árvore com largura fixa de 249 px e lista ocupando o restante |
| Preview com waveform | ❌ ausente | Coluna Preview na biblioteca não tem miniatura de onda |
| Árvore de navegação | ✅ presente | Collection, Playlists, Explorer, Devices, Histories, Recordings |
| Fonte customizada | ❌ ausente | Fonte do sistema |
| Cor customizada | ✅ presente | `RekordboxColours` — paleta completa medida no Rekordbox |
| Metadados (TagLib) | ✅ presente | `TagLibReader` + `TagLibFileStream` — ID3, Vorbis, MP4, APE, caminhos largos no Windows |
| Detecção de BPM | ✅ presente | **Offline**, nunca no carregamento: `AnalysisService` (Beat This! `small0`, com o `BpmDetector` DSP como *fallback*) persiste em `analysis_results.bpm`; a faixa importada fica `not_analyzed` até o comando explícito "Verificar". O deck só **consome** — o valor vem do banco ou da tag do arquivo, e aparece no cabeçalho e no centro do jog wheel. Desde a **v0.8.1** o jog mostra o mesmo número da coluna BPM da tabela. |

### 11.1 Próximas fases

1. **Preview com waveform na biblioteca** — coluna Preview na tabela de faixas.
2. **Persistência de hot cues** — gravar posição dos cues no arquivo (tag ANLZ do Rekordbox ou similar).
3. **Segunda saída de áudio (fone)** — necessário para PFL/MIXING/LEVEL reais (§5.9).
4. **Fonte customizada** — carregar via `BinaryData` (ex.: XXIIAven).
5. **DVS / timecode** — fora do escopo atual (decisão no ROADMAP.md).
6. **Uma fonte única para o BPM editado** — fechar a lacuna que a v0.8.1 deixou aberta: a edição de BPM no editor de grade grava só `beat_grids.active_grid`, pelo que a tabela continua a mostrar o valor da última análise. Ou a edição passa a actualizar também `analysis_results.bpm`, ou o editor deixa de escrever a exibição.

---

## 12. Referências

## 11. Integração offline e armadilhas encontradas (Tasks 10–12)

### 11.1 Editor de grade por deck

O botão **GRID** de cada deck fica imediatamente à esquerda do MASTER, na
mesma linha (`Source/DeckHeaderLayout.h`), e abre `BeatGridEditor`. Apenas a
geometria do editor vem de `Source/layout.json` (`gridEditor1/2`); a do botão
não. A configuração atual é `y=137`, `altura=44`: o editor **não pode sobrepor a
mini waveform**, que começa em `y=291`. Um gate geométrico em
`tests/test_beat_grid.cpp` detecta regressão no JSON sem captura de tela.

O painel tem um botão **X** no canto direito da linha de título: ele dispara
`BeatGridEditor::onClose`, que esconde o overlay e desmarca o botão GRID
(`DeckComponent`). O clique é verificado em `tests/test_beat_grid.cpp` com
`Button::triggerClick()` + bombeamento do `MessageManager`.

**Armadilha da v0.6.2:** o editor é `addChildComponent`, ou seja, nasce
invisível. `Component::setVisible(true)` **não** dispara `resized()`; se
`setBounds()` só acontecer dentro de `resized()` sob a condição
`isVisible()`, o overlay fica 0×0 e o clique no GRID parece não fazer nada.
`DeckComponent::updateGridEditorBounds()` centraliza a geometria e é chamado
no `resized()` e no handler do botão; `toFront(false)` põe o overlay acima do
cabeçalho. O handler do GRID também não pode ficar atrás do early-return
`player == nullptr`, senão o painel não abre antes de carregar uma faixa.

O editor expõe −10 ms, −1 ms, +1 ms, +10 ms, BPM/2, BPM×2 e o modo
Linear/Dynamic. Toda a aritmética é delegada em `BeatGrid.cpp`; o editor não
duplica regras. A ordem de publicação é **mutar → persistir → publicar**: se
`saveActiveBeatGrid` falhar, a revisão não chega à big waveform.

Clique na mini waveform chama `onDownbeatClicked(seconds)`, calculado como
`(x / largura) * audioThumb.getTotalLength()`. `setDownbeat` escolhe o beat
mais próximo.

### 11.2 Badge Camelot

A tabela canônica Harmonia (12 números × A/B) vive em `Source/MusicalKey.cpp`
e é usada tanto por `KeyAnalyzer` quanto por `CamelotKeyComponent`. Ordem das
classes do treino: `0..11 = 1A..12A` (menores), `12..23 = 1B..12B` (maiores).
Comparação por semitônico resolve `C#/Db`, `D#/Eb`, `F#/Gb` e `A#/Bb`.

### 11.3 Duas armadilhas do JUCE 9 que custaram tempo

1. **`File::getFileExtension()` devolve a extensão com ponto** (`.mp3`). O
   helper de descoberta de áudio comparava com `"mp3"`, não encontrava o
   arquivo real e marcava 6 testes como "SKIP ambiental". Use
   `file.hasFileExtension (".mp3")`.
2. **Leitura MP3: `false` no fim do stream não é erro.**
   `MP3Reader::readSamples()` devolve `false` ao esgotar os frames, e
   `lengthInSamples` é estimativa (pode exceder o decodificável em ~0,62 s no
   arquivo de teste). `TrackAnalysisPipeline` trata `false` após progresso como
   EOF, descarta o último bloco e grava o total realmente decodificado em
   `waveformTotalSamples`.

Além disso, o `AudioBuffer` de 8192 samples é reutilizado entre blocos: no
último bloco parcial é preciso passar a contagem válida a
`WaveformPeakBuilder::addBlock` e `downmixToMono`, senão samples velhos são
injetados nos picos.

### Documentação
- [JUCE — Tutorial: Customise the look and feel of your app](https://juce.com/tutorials/tutorial_look_and_feel_customisation/)
  — a base para `RekordboxLookAndFeel`
- [JUCE — Tutorial: Audio thumbnails](https://juce.com/tutorials/tutorial_audio_thumbnail/)
  — o mecanismo da waveform
- [Fórum JUCE — Custom GUI, Knobs, Buttons and Sliders](https://forum.juce.com/t/custom-gui-knobs-buttons-and-sliders/55449)
  — discussão sobre knobs customizados
- [BBC — audiowaveform: Data Format](https://github.com/bbc/audiowaveform/blob/master/doc/DataFormat.md)
  — formato `.dat` de picos pré-computados

### Código

- `jcurtis4207/Juce-Plugins` (MIT) — referência de VU meter e knobs.
  Adaptado em `Scratch/Meters.h` e `Scratch/GUI-Components.h`.
  Atenção: o código é de 2021, baseado em APIs da JUCE 6 — os exemplos de
  `drawArc` **não compilam** na JUCE 9.

### Dentro do projeto

- `Scratch/Meters.h` — `MeterBand`, `LevelMeter`, `ClipLight`
- `Scratch/GUI-Components.h` — `SmallKnob`, `OuterKnob`, `BigKnob`,
  `VerticalSlider`
- `docs/ROADMAP.md` — decisões de arquitetura e pendências

---

## 11b. Velocidade, Key Lock e SYNC (v0.7.8)

### 11b.1 O slider de pitch é um **trim relativo**

O slider de pitch (−16…+16%) não comanda mais a velocidade absoluta: é um
ajuste fino **por cima** da razão base. A base é 1,0 normalmente, ou a razão que
um comando externo escreveu.

| Chamada | O que faz |
|---|---|
| `DeckPlayer::setSpeed(ratio)` | define a **base** (1,0, ou a do sync) |
| `DeckPlayer::setSpeedTrim(pct)` | trim do slider (+−16%) por cima da base |
| `DeckPlayer::getSpeed()` | a razão actual: `base × (1 + trim/100)` |

Isto importa porque um comando externo pode querer uma razão fora da faixa do
slider: com a velocidade absoluta, um toque no slider cancelaria o comando sem
querer, e o slider passaria a mostrar um valor que não é o real.

### 11b.2 Dois motores, um por bloco

`DeckPlayer::SpeedMode { vinyl, keyLock }`:

- **vinyl** — `ResamplingAudioSource`: a taxa muda e o **pitch sobe** com ela.
- **keyLock** — `TimeStretchAudioSource`: a taxa muda e o **pitch fica intacto**.

Os dois são fontes *paralelas* do mesmo transporte; **apenas uma corre por
bloco**. Encadear os dois faria o sinal passar por dois estágios de velocidade.

### 11b.3 O BPM efectivo tem uma fonte de verdade única

`DeckPlayer::getEffectiveBpm()` = BPM da faixa × a razão do player. O jog wheel
recebe esse valor por `setEffectiveBpm()` e deixa de o calcular a partir do
valor do slider.

Desde a **v0.8.1** há também **uma fonte para o BPM mostrado**: o jog e o
cabeçalho leem `DeckPlayer::getBpm()` — o mesmo valor que a coluna BPM da
tabela (`analysis_results.bpm`, com prioridade sobre `tagged_bpm` pelo
`LEFT JOIN` de `loadTracks`). A **grade não escreve a exibição**: `applyBeatGrid`
só entrega os marcadores à mini waveform. O BPM dentro do blobo da grade
(`active_grid.bpm`) é o da **grade** — de que o beat jump e a fase do sync se
servem —, e nas faixas com activa `userEdited` diverge do analisador (medido em
17 faixas reais: 7 divergem; nas duas da captura do utilizador, 145,20 contra
139,98 e 130,86 contra 131,95). Sobrescrever a exibição com o da grade punha o
disco a mostrar um número que não existe em nenhuma coluna do banco, e o pitch
passava a escalar esse número.

### 11b.4 SYNC e MASTER

O **MASTER** escolhe o mestre (`DeckMasterState`). O **SYNC** no escravo:

1. pede a razão ao `DeckSyncController` (matemática pura);
2. aplica-a com `DeckComponent::applySpeedRatio (ratio, true)` — **key lock**;
3. regista no log quando houve truncamento.

Sem o key lock, o SYNC seria o *one-shot* de ±16% que era, com o pitch a subir e
a faixa desafinada.

### 11b.5 O botão do Key Lock (o cadeado)

Desde a **v0.7.9** o modo tem botão: um **cadeado ao lado do slider de
pitch**, como no Serato. Sem moldura — o glifo *é* o botão.

| | |
|---|---|
| **Onde** | nós do Figma `keyLock1`/`keyLock2` (12×12 px), no **terço superior** do fader, **imediatamente à direita** do slider |
| **Porquê à direita** | à esquerda do fader está a jog wheel (11 px de folga no deck 1, 7 px no deck 2); à direita há espaço nos dois decks |
| **Desligado** | `#AEAEAE` (cinzento do texto terciário) |
| **Ligado** | `#007DE1` (o accent — o mesmo do botão SYNC ligado) |
| **Forma** | cadeado **fechado e preenchido**: corpo + haste em arco **rectangular** (um arco circular a 10 px lê-se como uma diagonal) |
| **Efeito** | alterna o modo do deck entre `vinyl` e `keyLock`; o botão comanda o **modo**, o modo é a verdade de baixo |

O botão **reflete** o estado: quando o SYNC aplica a razão em key lock, o
cadeado acende sem o utilizador tocar nele.

```cpp
// O caminho por API continua disponível (o botão usa-o):
player->setSpeedMode (DeckPlayer::SpeedMode::keyLock);
player->setSpeed (1.16);   // 16% mais rápido, pitch intacto
```

## 12. Navegação da biblioteca (v0.7.0)

### 12.1 Árvore

`LibraryComponent` monta a raiz `Collection` com os filhos `Playlists`, `Explorer`, `Devices`, `Histories` e `Recordings`. Pastas e playlists vêm do SQLite (`playlist_folders`, `playlists`); o `Explorer` usa um `DirectoryContentsList` por pasta aberta, alimentado por um `TimeSliceThread` único. `Devices`, `Histories` e `Recordings` são nós inertes (`isSelectable() == false`) com texto a 50% de opacidade.

**Armadilha do `paintItem`:** `juce::Rectangle::removeFromLeft(n)` **encolhe** o retângulo e devolve a **faixa removida**. O texto tem de ser desenhado no `area` restante; usar o valor devolvido desenha o rótulo num rect de ~12 px sobre o ícone e a árvore parece vazia. Regressão em `tests/test_library_tree.cpp`.

### 12.2 Modos de visão da tabela

`LibraryViewMode` (`Source/LibraryVisibleRows.h`): `all`, `playlist`, `playlistFolderUnion` (união deduplicada das playlists descendentes) e `path` (prefixo de diretório com limite de separador). `buildVisibleRows()` devolve índices em `songs` sem alterar a lista — o `visibleRows` é o mapa linha visível → faixa, usado também no arraste para os decks para evitar carregar a faixa errada com filtro ativo.

### 12.3 Arraste e menu

- `PlaylistDragPayload` é um `ReferenceCountedObject` transportado num `juce::var` com token de tipo, o que distingue o arraste interno de um drop de arquivos do sistema. `trackId` identifica a primeira faixa (usada pelos decks); `trackIds` transporta **todas** as faixas selecionadas (usadas pela árvore).
- `PlaylistComponent::getDragSourceDescription()` percorre todos os intervalos da `SparseSet`; antes usava só `rows.getRange(0).getStart()`, pelo que arrastar várias faixas inseria apenas uma.
- `LibraryTreeModel::itemDropped()` aceita apenas nós `playlist` e repassa a lista completa via `onTracksDropped`. Arrastar para uma pasta é ignorado por design — pastas organizam playlists, não contêm faixas (mesmo modelo do Rekordbox/Mixxx).
- O clique direito numa linha preserva seleções múltiplas; "Adicionar à playlist" / "Remover da playlist" aplicam-se a todas as faixas selecionadas. No JUCE 9, `PopupMenu::addSubMenu()` não aceita callback — os itens são numerados `1000+n` e tratados no callback de `showMenuAsync`.

### 12.4 Banco

Schema v3 com `playlist_folders` (auto-referente), `playlists` (com `folder_id`) e `playlist_tracks` (`playlist_id`, `track_id`, `position`, PK composta). A migração é idempotente e transacional. `PRAGMA foreign_keys = ON` e `PRAGMA busy_timeout = 5000` têm de ser reexecutados em **toda** abertura de conexão — não persistem no arquivo. Excluir uma playlist/pasta remove só o registro virtual: nenhum arquivo de áudio é apagado.

### 12.5 Verificação

`tests/test_library_tree.cpp` (rótulo da árvore) e `tests/test_playlist_drag.cpp` (drop multi-faixa, compatibilidade com payload de uma faixa e nós não-playlist). Suíte completa: 220 casos / 130.646 asserções em Debug e Release.






# Referência: XDJ-RX3 + Nexus — tela enxuta para djdeck com DDJ-400

> **Lido a:** 2026-12-16.
> **Porque existe este documento:** o utilizador apontou o **XDJ-RX3** como
> referência visual/arquitetural principal, com o **Nexus DJ** como prova de
> que a linguagem do RX3 pode virar software enxuto para DDJ. A direção pedida
> é: **RX3 → Nexus → djdeck com DDJ-400**.
> **Não é aprovação de implementação.** Este documento regista o que é facto,
> o que é inferência de design e o que continua por decidir.

---

## 1. Direção escolhida

A referência deixa de ser "XDJ genérica" ou "XDJ-XZ" e passa a ser o
**XDJ-RX3**, que tem a tela como a grande superfície de interação. O Nexus DJ é
usado como referência de produto enxuto: ele se apresenta com suporte a
DDJ-400 e com interface "inspirada em XDJ"[8]. O DDJ-400 entra como
**superfície física de controle** e fonte de restrições; a tela do djdeck é
onde a experiência XDJ é reconstruída.

---

### 1.1 Páginas e línguas do Nexus (levantamento independente)

O Nexus DJ App tem três páginas públicas equivalentes — `/` (pt), `/en/` e
`/es/` — e um seletor PT/EN/ES. Os três idiomas usam a mesma promessa
"Sua/Your/Tu DDJ. Agora/Now/Ahora es una XDJ" e a mesma expressão "interface
inspirada em XDJ". O site declara produto independente, não oficial da
Pioneer DJ, e ainda sem venda aberta.

**Fato verificável:** em nenhum dos três idiomas o nome "XDJ-RX3" aparece.
A home fala em XDJ genérico [8]. Portanto, a escolha do RX3 como
referência principal é uma **decisão de projeto do utilizador**, corroborada
pela semelhança de recursos — não uma declaração de que o Nexus copiou o RX3.

### 1.2 Galeria de telas do Nexus

A home tem uma galeria por abas com 8 telas: Biblioteca, Playlists, Faixas,
Decks, Browse, Controladora, Efeitos e Mixagem. As imagens são WebP
1600×1000 (a de mixagem, 1920×1200), o que sugere alvo de tela grande /
tablet em paisagem. Todas as capturas públicas foram feitas com a
**DDJ-FLX4**, não com a DDJ-400.

---

## 2. Cadeia de referência e status

| Elo | Papel | Status |
|---|---|---|
| **XDJ-RX3** | referência oficial de telas, browse, decks, FX e settings | facto do manual oficial[11] |
| **Nexus DJ** | referência de app enxuto para DDJ, incluindo DDJ-400 | facto da home: "Interface inspirada em XDJ", suporte a DDJ-400[8]; não é produto oficial Pioneer[8] |
| **DDJ-400** | controlador alvo | facto: manual, hardware diagram e suporte a MIDI[1][2][4]; **sem display/touchscreen**[3][14] |
| **djdeck atual** | base de código que vai receber eventualmente um modo enxuto | facto lido em `Source/` |

**Ressalva importante:** a home do Nexus diz "inspirada em XDJ", não
"inspirada especificamente no XDJ-RX3"[8]. A asserção de que o Nexus copiou
diretamente o RX3 é **direção dada pelo utilizador**, não facto verificado
neste levantamento. O que se pode afirmar é que RX3 e Nexus pertencem à mesma
família de linguagem visual e de fluxo.

---

### 2.1 O DDJ-400 não tem display: a tela XDJ vive no PC/tablet

Este é o facto de hardware mais consequente para o âmbito.

O DDJ-400 é um **controlador DJ de 2 canais com placa de som USB**, sem ecrã
e sem touchscreen. O manual oficial descreve os controlos físicos — secção
browser, dois decks, mixer e efeitos — e manda explicitamente para o manual
do rekordbox dj para a operação de software[14]. A lista de "Names of Parts"
do quick start confirma que os únicos elementos visíveis são controlos
físicos (jog, pads, knobs, faders, botões e terminais); a única "display
resolution" citada é a do **PC/Mac**, 1280×768 ou superior[3].

Consequências diretas:

- **A tela XDJ compacto do djdeck é software no PC/tablet**, não um painel no
  controlador.
- O DDJ-400 fornece **áudio USB + MIDI**; o djdeck fornece a tela e o motor.
- O manual do rekordbox exige 1280×768 ou superior[3]. O canvas atual do
  djdeck é 1452×813 e **não cabe inteiro** em 1366×768 sem escala ou corte —
  o que reforça a necessidade do modo compacto.
- Como o controlador não tem display, **nenhuma função essencial pode depender
  de ler algo que só exista na tela durante a execução**; o estado crítico
  tem de existir em LED, som ou retorno visual no ecrã do PC.

### 2.2 O browser do DDJ-400 é codificável

A secção browser do DDJ-400 tem um seletor rotativo e dois botões `LOAD`
(2‑L / 2‑R)[14][4]:

- **Rotativo**: roda para percorrer lista/árvore; pressiona para alternar
  entre árvore e lista e para abrir/fechar pasta[14].
- **LOAD 2‑L / 2‑R**: carrega a faixa selecionada no deck correspondente;
  premir duas vezes faz Instant Doubles a partir da mesma posição[14].
- `[SHIFT] + LOAD 2‑L`: cursor para "Faixas relacionadas"[14].

Isto dá um contrato de software limpo para o browse compacto: o **cursor de
browse** e o **carregamento no deck** são operações explícitas, com
confirmação física — não cliques de toque acidentais.

### 2.3 O MIDI do DDJ-400 é fixo e não-remapeável

A lista oficial de MIDI define canais e mensagens fixas: browser em canal 7,
deck 1 em canal 1, deck 2 em canal 2, efeito em canal 5, pads em canais
8/10 (9/11 com `SHIFT`)[2]. Faders, crossfader, TRIM, EQ, filtro, level
master, CUE e pads têm CC/notes definidos[2]. Não há botões atribuíveis
pelo utilizador.

Três notas que interessam ao djdeck:

- **Vinyl mode** não tem interruptor físico no DDJ-400: o manual de MIDI
  documenta que só se desliga por mensagem MIDI enviada pela aplicação
  (`0x9n, 0x17, 0x00`)[2].
- **MIDI OUT** envia apenas estado limitado (faixa carregada, level meter,
  setting, vinyl mode, fader start, crossfader reverse, cut-lag, back-spin),
  não uma superfície de display[2].
- O **BEAT JUMP mode** do deck esquerdo, ligado, força o DDJ-400 a falar MIDI
  geral mesmo com rekordbox aberto[14] — o djdeck pode pedir esse estado ao
  utilizador, mas não o impõe.

### 2.4 O djdeck ainda não recebe MIDI

O `SettingsDialog` mostra as opções de MIDI do `AudioDeviceSelectorComponent`
(`Source/SettingsDialog.h:26-33`), mas **nenhum callback MIDI está ligado**:
não há `juce::MidiInput`, `addListenerToAllMidiInputs` nem consumidor de
mensagem em `Source/` (verificado por busca em 2026-12-16).

Portanto, a afirmação "o djdeck ajuda o DDJ-400 a emular uma XDJ" tem duas
metades:

1. **Tela compacta XDJ** — rearranjo de apresentação e fluxo; testável sem
   hardware; usa o mouse/teclado e, mais tarde, os comandos MIDI.
2. **Mapeamento DDJ-400** — camada de entrada que traduz o MIDI fixo do
   controlador em comandos do djdeck (navegar, carregar, jogar, pads, faders,
   cue, sync).

Metade 1 sem metade 2 produz uma tela bonita que o controlador não move.
Metade 2 sem metade 1 produz um controlador que move o layout grande. São
incrementos distintos e devem ser planos distintos.

---

## 3. O que o RX3 define como referência

### 3.1 Barra/menu alto: fonte, browse, tag, playlist, busca

O manual do RX3 descreve a tela inicial por contextos: `[SOURCE]`,
`[BROWSE]`, `[TAG LIST]`, `[PLAYLIST]` e `[SEARCH]` abrem a tela de
navegação/browse[11]. A ordem mental é: **escolher origem → escolher lista →
escolher faixa → carregar no deck**.

Uma reconstrução pública do RX3 em tela cheia deixa isso especialmente claro:
a barra superior oferece `BACK`, `SOURCE`, `BROWSE`, `TAG LIST`, `PLAYLIST`,
`SEARCH`, menu e atalho, com relógio/restante à esquerda e `INFO` à
direita[12][13]. Essa é uma evidência de implementação/adaptação, não do
manual oficial.

### 3.2 Browse é lista curta, não biblioteca pesada

O manual descreve a tela de browse com categoria, dispositivo, nível acima,
lista de faixas com prévia de waveform e artwork, contagem/restante, Master
Rec e `INFO` para detalhes[11]. O foco é selecionar rápido e carregar; não é
gestão profunda de biblioteca durante a performance.

### 3.3 Decks leem estado essencial

A captura do projeto de tela cheia do RX3 mostra os dois decks com `DECK1`,
`DECK2`, origem, título, estado tipo `SINGLE`, `QUANTIZE`, timer, `BEAT FX`,
`MASTER`, BPM master e navegação de faixa[12]. Ou seja: o deck de tela grande
prioriza **o que o DJ precisa decidir agora**, não todos os parâmetros.

### 3.4 FX ficam disponíveis, mas não dominam a tela

O RX3 expõe Beat FX e Sound Color FX na sua interface e em painéis[11][12].
Para uma tela enxuta, isso deve ser secundário: painel/bank enxuto, não uma
parede de efeitos.

---

## 4. O que o Nexus confirma e o que limita

### 4.1 Confirma o caminho

A home do Nexus declara, e a sua própria captura de mixagem mostra dois
decks, waveform em destaque e FX ativos na descrição pública da imagem[9].

- suporte a **DDJ-FLX4, DDJ-400 e DDJ-FLX2**[8];
- "Visual e fluxo de XDJ", waveforms em destaque, decks lado a lado e leitura
  rápida de BPM/tom[8];
- navegação por playlist, artista, álbum, gênero, tom, BPM, cor, histórico,
  pastas, Tag List e busca[8];
- duas waveforms em 3 bandas, zoom de 8 a 32 s, contagem de compassos e BPM
  master sempre visíveis[8];
- biblioteca vinda de pendrive rekordbox, com playlists, beat grid e hot cues,
  além de MP3/WAV/FLAC/M4A locais[8].

Isso sustenta a direção: uma tela com **dois decks, waveform dominante,
browse no estilo XDJ e leitura imediata de BPM/tom**.

### 4.2 Limita e diferenças de produto

O Nexus é um app Android, não oficial da Pioneer, e ainda depende de lista de
espera na home consultada[8]. Portanto, ele não deve ser tratado como
especificação normativa; ele é **evidência de mercado e de intenção de
produto**.

O Nexus também foi apresentado com DDJ-FLX4, FLX2 e 400[8]; recursos de
4 canais/Quad/Split aparecem na home em relação à FLX4[8]. Isso **não**
significa que o DDJ-400 tenha a mesma arquitetura de áudio. Para o djdeck, a
referência de entrada/saída tem de continuar a ser o manual e o hardware
diagram do DDJ-400[1][4].

---

## 5. Regras de tela enxuta para o djdeck/DDJ-400

Estas são **inferências de design derivadas das referências**, não factos dos
manuais.

1. **Barra superior permanente e curta**
   - `SOURCE`, `BROWSE`, `TAG LIST`, `PLAYLIST`, `SEARCH`, `INFO`.
   - Estado global à vista: BPM master, contagem/compasso, restante, origem e
     gravação ativa.
   - Sem submenus profundos durante a performance.

2. **Waveform e deck antes de biblioteca**
   - Duas waveforms devem mandar na hierarquia visual.
   - A lista de faixas entra como overlay/browse, não como painel fixo
     ocupando metade da janela.
   - BPM, tom, título, estado de sync, master e quantize precisam estar
     legíveis sem entrar em menu.

3. **Interação pensada para DDJ-400 físico**
   - O DDJ-400 é o controle: browse/load, jog, pads, trim/EQ/filter, faders,
     cue/pfl, crossfader.
   - A tela do djdeck deve funcionar como **estado + destino**, sem exigir
     toque fino no meio da mixagem.
   - Toda metáfora de toque do RX3/Nexus precisa de equivalente em controle
     físico ou mouse/teclado; não pode depender de touchscreen no DDJ-400.

4. **Minimalismo operativo, não estético**
   - Esconder o que não decide ação agora.
   - Não esconder o que o DJ precisa sob stress: faixa carregada, BPM
     efetivo, tom, sync/master, tempo restante, origem e alerta de áudio.

5. **Biblioteca continua sendo dados, não tela**
   - Playlists, beat grid, hot cues e metadados vêm do modelo persistido.
   - O modo enxuto muda a **apresentação e o fluxo**, não a semântica dos
     dados da faixa.

---

## 6. Estado atual do djdeck vs. alvo enxuto

| Item | djdeck hoje | Leitura |
|---|---|---|
| Estrutura raiz | `MainComponent` cria `bigWaveforms`, `mixer`, `deck1`, `deck2`, `library` em `Source/MainComponent.cpp:27-72` | base reutilizável |
| Tela raiz | `setSize(djdeck::layout::screenWidth, djdeck::layout::screenHeight)` em `Source/MainComponent.cpp:385` | hoje existe um canvas fixo |
| Layout | `resized()` posiciona waveforms, decks, mixer e biblioteca por coordenadas do Figma em `Source/MainComponent.cpp:863-904` | layout fixo, sem modo alternativo |
| Biblioteca | documentada com `434 px`, cerca de `53%` da tela em `docs/DOCUMENTACAO_LAYOUT_UI.md:216-220` | precisa deixar de dominar a tela no modo enxuto |
| Header global | `GlobalHeaderComponent` existe em `Source/GlobalHeaderComponent.h:7-40`, mas não foi encontrado instanciado em `MainComponent` | peça potencial, hoje não aplicada na raiz |
| Entrada MIDI | o seletor de áudio expõe opções MIDI (`Source/SettingsDialog.h:26-33`), mas não há `juce::MidiInput` nem consumidor de mensagens em `Source/` | a camada DDJ-400 não existe; é um incremento separado |
| Browse no estilo XDJ | árvore/biblioteca e playlists existem, mas não foi encontrada uma barra `SOURCE/BROWSE/TAG LIST/PLAYLIST/SEARCH/INFO` equivalente | lacuna de UX |
| Waveform 3 bandas / compassos | documentação atual trata principalmente waveform em camadas/min-max; não foi confirmado contador de compasso nem zoom 8–32 s no produto atual | lacuna a medir antes de prometer |
| Touch dependencies | componentes têm interação por mouse/teclado; nenhuma dependência de touchscreen deve ser introduzida para o modo DDJ-400 | restrição de desenho |

---

## 7. Fora de escopo nesta leitura

- Não copiar telas de gestão de USB/source do RX3 como produto final.
- Não assumir recursos de áudio do DDJ-FLX4 para o DDJ-400.
- Não transformar o Nexus em especificação: ele é produto comercial externo,
  Android, não oficial e com escopo próprio[8].
- Não reescrever a biblioteca do djdeck apenas para caber numa tela menor.

---

## 8. Comparação RX3 vs Nexus (sem confundir as classes)

| Aspecto | RX3 oficial | Nexus observado | Leitura para o djdeck |
|---|---|---|---|
| Natureza | hardware all-in-one com tela de 10,1" [15][11] | app Android companheiro de DDJ [8] | o RX3 dá o **alvo visual**; o Nexus dá o **caminho de software** |
| Menção ao RX3 | — | **zero menções** a RX3 em pt/en/es [8] | a ponte RX3→Nexus é inferência, não facto |
| Browse | 12 faixas, categorias configuráveis, Tag List, History, Touch Preview [11] | 12 linhas, Playlist/Track/Artist/Album/Genre/Key/BPM/Rating/Color/History/Folder, Tag List, busca [8] | família e densidade alinham; Touch Preview/Playlist Bank não comprovados |
| Waveform | 3Band, zoom, contagem de compassos, key, BPM [11] | 3 bandas, zoom 8–32 s, compassos, BPM master [8] | correspondência alta |
| FX | 14 Beat FX, 6 Sound Color FX, Beat FX Bank, X-Pad [11] | 13 nomes publicados, X-Pad 1/16–4, FX LEVEL [8] | família corresponde; contagem exacta não confirmada |
| Controlador | é o próprio hardware | FLX4 nas capturas; 400/FLX2 só anunciados [8] | o DDJ-400 precisa de prova própria de mapeamento |
| Áudio | mixer com booth/aux, 3 USB | 4 canais, Quad/Split/Stereo demonstrados no FLX4 [8] | **não assumir 4 canais no DDJ-400** |

---

## 9. O que o DDJ-400 não tem (restrições duras do hardware)

Estas peças aparecem no RX3 e no Nexus, mas **não existem no DDJ-400**
segundo os manuais [1][14]:

| Peça | RX3 / Nexus | DDJ-400 |
|---|---|---|
| Display / touchscreen | sim [11] | **não** [1][14] — a tela vive no computador |
| Channel fader / crossfader na tela | sim [8] | o mixer é físico [14] |
| Performance Pads | sim [11] | **sim** [14] — Hot Cue / Beat Loop / Pad FX |
| Knobs de FX (trim/EQ/filter, nível) | sim | **sim** [14] |
| X-Pad (superfície touch) | sim [11][8] | não no painel — **entra no ecrã do Compact** (§9.1) |

O DDJ-400 **tem** knobs de FX (trim/EQ/filter do canal e o knob de nível do
Beat FX) e **tem** Performance Pads[14]. O que lhe falta é o ecrã — e é
justamente o ecrã do Compact que o substitui.

### 9.1 Porquê que o X-PAD entra no Compact

O X-PAD do RX3 é uma **superfície touch no ecrã**: o manual diz "Touch to
turn an effect on and off. You can adjust the time and quantitative
parameters when you touch or slide your finger on X-PAD"[11], e há uma
secção "X-Pad status" que mostra a posição do dedo no pad. É por isso que o
RX3 o tem e o Nexus o herdou — o Nexus corre num ecrã touch (Android)[8].

O DDJ-400 não tem ecrã nenhum[14], mas o ecrã do Compact vive no **PC ou
tablet**, e um tablet é touch. O X-PAD é, por isso, a forma de **dar ao
DDJ-400 uma capacidade que o seu painel físico não tem**: um X-PAD de verdade,
em vez de um rodapé de botões.

A distinção que importa: o X-PAD não é um controlo do DDJ-400, é uma
capacidade do **ecrã**. O que o DDJ-400 tem é o knob de nível e a selecção
do efeito — e o ecrã mostra o efeito activo, o nível, e o X-PAD para o
ajuste fino por toque.

A lista de efeitos segue a homepage do Nexus[8]: Beat FX tem Flanger, Phaser,
Roll, Triple Roll, Helix, Mobius e Delay; Color FX tem Space, Dub Echo,
Crush, Sweep, Noise e Filter; o X-Pad vai de 1/16 a 4 batidas.

## 10. Decisões fechadas eIncremento restante

### 10.1 Decisões fechadas pelo utilizador (2026-12-16)

1. **Modo alternado `XDJ COMPACT`** — o layout atual continua e o modo
   entra por comando/atalho.
2. **Mixer escondido por padrão** — decks, waveforms e browse mandam; o
   DDJ-400 tem mixer físico.
3. **Browse em painel/overlay inferior** — os decks e waveforms permanecem
   visíveis durante a navegação.

### 10.2 O incremento que falta decidir

Com o DDJ-400 sem display e o djdeck sem entrada MIDI, a frase "emular uma
XDJ" tem dois incrementos possíveis, e a ordem importa:

- **A — Tela compacta primeiro**: entrega o modo `XDJ COMPACT` navegável por
  mouse/teclado, com a hierarquia do RX3 (barra superior, decks, browse em
  overlay), e uma API de comandos (`browseUp`, `browseDown`, `loadToDeck`,
  `toggleCompactMode`) que o mapeamento MIDI consumirá depois.
  - Testável sem o controlador plugged in.
  - O hardware continua a funcionar como um app de mouse/teclado.
- **B — Mapeamento DDJ-400 primeiro**: entregar a camada MIDI (browser
  rotativo, LOAD 2‑L/2‑R, transport, pads, faders, cue, sync) sobre o layout
  atual.
  - Entrega o "controlador que move o djdeck", mas a tela continua a ser a
  grande, com biblioteca a ocupar 53%.

**Recomendação:** A antes de B, com a API de comandos de A desenhada
explicitamente para B. A ordem inversa amarra o mapeamento MIDI à geometria
do layout grande e obriga a refazer parte dele quando o modo compacto entrar.

### 10.3 Desenho proposto para a tela compacta (a aprovar)

- `MainComponent` ganha um estado de UI: `Full` vs `XdjCompact`; `resized()`
  tem um ramo por estado e o ramo `Full` mantém as coordenadas do Figma
  intactas.
- Barra superior permanente e curta:
  `SOURCE · BROWSE · TAG LIST · PLAYLIST · SEARCH · INFO`, com estado global
  mínimo (BPM master, compasso/batida, restante, origem, gravação ativa).
- Corpo: waveforms em cima; decks enxutos no meio, sem mixer; browse/overlay
  na metade inferior.
- Browse: lista curta no estilo RX3/Nexus, com categorias à esquerda e
  faixas à direita, reaproveitando a biblioteca e o caminho de carga
  existentes — sem segunda semântica de faixa, grade, cue ou análise.
- A carga no deck é uma **ação explícita** (`LOAD 2‑L` / `LOAD 2‑R`), para
  alinhar com a confirmação física do DDJ-400[14].
- Rótulo honesto nos documentos: o djdeck **não emula um XDJ**; oferece uma
  **experiência de software inspirada no XDJ-RX3** para uso com um
  controlador DDJ.

---

## Sources

[1]: https://downloads.support.alphatheta.com/manuals/dj-controllers/DDJ-400/DDJ-400_DRI1551B_manual.pdf — DDJ-400 Operating Instructions (EN)
[2]: https://downloads.support.alphatheta.com/software_info/dj-controllers/DDJ-400/DDJ-400_MIDI_Message_List_E1.pdf — DDJ-400 MIDI Message List
[3]: https://downloads.support.alphatheta.com/manuals/dj-controllers/DDJ-400/DDJ-400_DRH1505B_quickstart-manual.pdf — DDJ-400 Quick Start Guide
[4]: https://downloads.support.alphatheta.com/software_info/dj-controllers/DDJ-400/DDJ-400_HardwareDiagram_rekordboxdj_E1.pdf — DDJ-400 Hardware Diagram
[8]: https://nexusdjapp.com — Nexus DJ App homepage
[9]: https://nexusdjapp.com/assets/08-mix.webp — Nexus DJ App, captura de tela de mixagem descrita pela home
[11]: https://downloads.support.alphatheta.com/manuals/all-in-one-dj-systems/XDJ-RX3/XDJ-RX3_DRI1702C_manual.pdf — XDJ-RX3 Instruction Manual
[12]: https://github.com/wilfredilagan/full-touch-ui-xdj-rx3 — Full Touch UI for XDJ-RX3 README
[13]: https://raw.githubusercontent.com/wilfredilagan/full-touch-ui-xdj-rx3/main/docs/images/top-bar.png — RX3 top bar image
[14]: https://downloads.support.alphatheta.com/manuals/dj-controllers/DDJ-400/DDJ-400_DRI1557B_manual.pdf — DDJ-400 Manual de instruções (PT)
[15]: https://www.pioneerdj.com/en/product/all-in-one-dj-systems/xdj-rx3/ — Pioneer DJ XDJ-RX3 product page
# djdeck

Aplicação de DJ para desktop com **dois decks**, mixer, equalizador de 3 bandas, crossfader, playlist e seletor de dispositivo de áudio, escrita em C++17 sobre o framework [JUCE](https://juce.com).

> Projeto **independente**, com identidade e roadmap próprios. A estrutura dos decks e da playlist foi inspirada no [TheAudioProgrammer/juceDjApp](https://github.com/TheAudioProgrammer/juceDjApp).

![Janela principal do djdeck](docs/screenshots/main-window.png?v=2026-11-29)

> **Status:** `v0.10.5` — release documental; a rama `main` já inclui a
> unificação da geometria do layout (v0.10.6, aguarda tag): `DeckComponent`,
> `MixerComponent` e `ChannelStripComponent` delegam o `resized()` nos motores
> puros (`DeckLayout`/`MixerLayout`/`ChannelStripLayout::calculate`) e a
> identidade da imagem foi provada por diff de pixeis (antes/depois = 0
> diferenças). Produto: **separadores entre modulos** (estilo Rekordbox 7): linhas
> finas de 1px na cor preta (`#000000`) dividem bigwaveform|decks+mixer,
> decks+mixer|biblioteca, deck1|mixer e mixer|deck2, desenhadas por
> `paintOverChildren()` para ficarem visiveis por cima dos componentes.
> **Paleta de cores padronizada**: fundos de modulos em `#1e1e1e` (mixer,
> display do deck, zona dos pads, sidebar do browse, retangulo ao redor do jog,
> header da tabela), fundos de waveform em `#000000` (big e mini), anel externo
> do jog em `#ffffff`, anel interno do jog em `#1473eb` com preenchimento preto,
> pads de hot cue em `#0f0f0f`, texto primario em `#ffffff`, zebrado da tabela
> em `#0f0f0f` / `#1e1e1e`. O layout desktop novo e' o produto: bandas
> 232 (waveforms azuis) | 274 (decks + mixer 94 fixo) | biblioteca flex
> (arvore 218 | tracklist), interior do deck com display 40 + mini
> waveform 34 + zona 412|261 (o deck 2 troca as zonas, sem espelho),
> CUE/PLAY circulares, Q do quantize visivel, pads cinza A-H, jog com
> corte a girar e retangulo vermelho a comecar no topo, mixer mock 10
> com VU central, browser mock 11 com sidebar expandida, janela
> auto-ajustavel com piso 1024x640 e gate de pixels multi-tamanho.
> Paleta centralizada em `MockColors.h`. Detalhes em
> [CHANGELOG](CHANGELOG.md).
>
> ## Cores da UI (padronizadas em v0.10.2)
>
> Todas as cores vivem em [`Source/layout.json`](Source/layout.json) (sistema),
> [`Source/MockColors.h`](Source/MockColors.h) (mocks) e literais em
> [`Source/JogWheelComponent.cpp`](Source/JogWheelComponent.cpp) (jog wheel).
>
> ## Divisorias entre modulos (padronizadas em v0.10.4)
>
> Linhas finas de 1px na cor preta (`#000000`) separam os modulos principais
> da UI, no estilo do Rekordbox 7:
>
> | Divisoria | Posicao |
> |---|---|
> | bigwaveform | decks+mixer | Horizontal, entre a area de ondas (topo) e os decks (centro) |
> | decks+mixer | biblioteca | Horizontal, entre a area dos decks (centro) e o navegador (inferior) |
> | deck1 | mixer | Vertical, entre o deck esquerdo e o mixer central |
> | mixer | deck2 | Vertical, entre o mixer central e o deck direito |
>
> As cores vivem em [`Source/MockColors.h`](Source/MockColors.h)
> (`mock::moduleSeparator`).
>
> | Elemento | Hex | Onde |
> |---|---|---|
> | Texto primario | `#ffffff` | `layout.json` → `text.primary` |
> | Fundo bigwaveform / miniwaveform | `#000000` | `Canvas` |
> | Jog: anel externo | `#ffffff` | `JogWheelComponent.cpp` |
> | Jog: preenchimento central / retangulo | `#1e1e1e` | `JogWheelComponent.cpp` |
> | Jog: elipse interna (fill) | `#000000` | `JogWheelComponent.cpp` |
> | Jog: elipse interna (contorno) | `#1473eb` | `JogWheelComponent.cpp` |
> | Jog: anel azul parado | `#1473eb` | `JogWheelComponent.cpp` |
> | Mixer / display / pads zona / sidebar / header tabela / linhas ímpares | `#1e1e1e` | `MockColors.h` |
> | Fundo pads / linhas pares da tabela | `#0f0f0f` | `MockColors.h` |
>
> A paleta morta `RekordboxColours.h` foi **removida** na v0.10.6; nenhum componente a referencia.
> **v0.8.0** — **o detector de tom dava o tom errado, o beat jump aterrava entre batidas e o sync não recuperava sozinho.** O CQT passa a ser a transformada que o modelo foi treinado para receber — o anterior era uma aproximação com a magnitude interpolada, 37× fora de escala, e uma faixa a 48 kHz saía **+1,47 semitons deslocada** (o analisador inicializava a 44,1 kHz fixo); a base de wavelets está verificada contra o `librosa.cqt` a **0,99997** de correlação. O **beat jump** passa a saltar **sobre a grade** (contando marcadores, não `fração × 60/BPM`, que numa grade dinâmica aterrava entre batidas) e a usar `setAudiblePosition`, que realinha o motor de tempo. Mexer no pitch deixa de arrastar a fase: a latência desconta a taxa **actual** do motor e não a pedida, o que recuava o playhead 14,4 ms sem que o conteúdo se mexesse — um erro de posição de 2,9% de batida que a velocidade não fecha. E o **watchdog de fase** passa a correr no `timerCallback`: abaixo de ¼ de batida de desvio é o servo que afina, acima é um **único seek** que salta — a recuperação deixa de depender de o utilizador religar o SYNC. Uma faixa a 48 kHz em silêncio deixa de gastar 2,5 s num reamostrador que nunca arrancava.
> **v0.7.13** — duas correcções medidas nas faixas reais: a **fase do SYNC** passa a medir-se pelo **primeiro pico da grade** (a âncora — só 1 das 17 faixas da biblioteca a tem em 0, e ia de 0,045 s a 4,5 s; nas duas faixas do relato do utilizador a diferença era 169 ms), e a **grade ganha um snap ao áudio** — botões `Ataque` e `Pico` no editor de grade, que alinham a grade pelos picos do envelope (medido: a grade estava 12,4 ms antes do ataque). Mantém a v0.7.12 (o BPM do escravo é o do mestre e a razão aplica-se por evento), a v0.7.11 (o SYNC contínuo) e a v0.7.10 (caminhos Unicode).
> **v0.7.12** — correcção do SYNC contínuo: com o SYNC ligado, o BPM efectivo do escravo passa a ser **exactamente** o do mestre (na v0.7.11 ficava 2% abaixo, porque a correcção de fase corrigia a velocidade com um erro de posição). A razão passa a ser aplicada **por evento** — só quando o BPM do mestre ou do escravo muda — em vez de ser reescrita a cada quadro, e a fase alinha-se com um **seek único** no momento de ligar o SYNC. Mantém a v0.7.11 (o SYNC contínuo, a máquina de estado única para SYNC/MASTER, o SYNC a mandar no tempo) e a v0.7.10 (caminhos Unicode).
> **v0.7.11** — o **SYNC passa a ser contínuo**: o escravo recalcula a razão a cada quadro (30 Hz) e segue o mestre quando ele muda de faixa, sem novo clique; e entra **na fase** das batidas por deriva (uma velocidade relativa somada à razão, com banda morta e saturação) em vez de saltar o transporte. A release fecha ainda uma dívida que a v0.7.8 julgava fechada: o botão SYNC do cabeçalho ainda usava o *one-shot* pelo slider de pitch, que truncava a ±16% em silêncio e desafinava a faixa do escravo — passa a usar a mesma máquina de estado do MASTER. Com o SYNC ligado, o SYNC é quem manda no tempo: o pitch do escravo é compensado na base e o slider fica desactivado enquanto o sync está ligado. Desligar o SYNC não dá tranco. Mantém a v0.7.10 (validação dos caminhos Unicode) e a v0.7.9 (o **botão** do Key Lock, o SYNC funcional, os dois trancos da troca de motor corrigidos e a latência do motor convertida pela taxa do dispositivo).
> **v0.7.10** — a validação dos **caminhos Unicode** no Windows fecha o último item pendente do relatório de auditoria: o adaptador de caminho largo (`_wfopen`) do TagLib existia desde o início mas nunca tinha sido exercitado por um teste, e um adaptador que nunca corre pode estar errado na mão, no nome ou na codepage. A release entrega o teste com uma faixa real num directório e num ficheiro acentuados (e com caracteres fora do Latin-1), incluindo a ida e volta pelo SQLite, e estende a guarda de UTF-8 aos ficheiros de teste — o que apanhou um nome de ficheiro temporário que nascia em mojibake (`djdeck_hotfix_a2_estÃ©reo.wav`). Mantém a v0.7.9: o **botão** do Key Lock (um cadeado ao lado do slider de pitch, como no Serato), o SYNC funcional, os dois trancos da troca de motor corrigidos e a latência do motor convertida pela taxa do dispositivo.
> **v0.7.9** — hotfixes de integridade: a biblioteca não pode mais ser apagada por uma leitura falha do banco (A1), o EQ não mistura mais o canal direito com o esquerdo (A2), a falha de abertura do banco passa a avisar o utilizador (M4), a análise sem grade volta a ser persistida (M7) e a documentação passa a declarar apenas a plataforma que o build realmente aceita — Windows x64/MSVC (M10). Esta release fecha a higiene do build (os testes compilam sempre contra o `layout.json` atual — M14 — e um `tests/test_*.cpp` novo entra automaticamente na suíte — M17) e torna o toolchain Python reproduzível (pins versionados e gate de contrato — H2). Esta release entrega o **motor de Key Lock / Master Tempo** e o **SYNC funcional** (§7 da auditoria): o tempo muda com o pitch intacto, e o deck escravo segue o mestre sem o limite de ±16% que truncava o comando em silêncio. O modo tem agora **botão**: um cadeado ao lado do slider de pitch, como no Serato — cinzento quando desligado, a cor de destaque quando ligado. A v0.7.9 fecha ainda os **dois trancos** da troca de motor (o áudio saltava ~150 ms ao ligar e ao desligar o key lock) e corrige a **latência do motor**, que era convertida pela taxa do ficheiro em vez da do dispositivo (13,4 ms de playhead errado quando as duas diferiam). Mantém a navegação real da biblioteca (árvore com pastas e playlists persistidas em SQLite, Explorer assíncrono, quatro modos de visão da tabela, arraste multi-faixa para playlists), além da análise offline (Beat This! `small0`, tonalidade e picos de waveform) persistida em SQLite, editor de grade Linear/Dynamic por deck (com botão X para fechar), tabela Camelot canônica, alinhamento entre waveform/VU e áudio audível, transporte completo por deck (Play/Pause + seek) e jog wheel redesenhado com anel branco girando na batida e marcador vermelho do tempo da faixa correndo na calha preta.
> A referência visual da aplicação é o canvas de `1452×813`; o build e a suíte Catch2 podem ser reproduzidos pelos comandos abaixo.

O [roadmap completo](docs/ROADMAP.md) está em [`docs/ROADMAP.md`](docs/ROADMAP.md). O guia detalhado de layout, cores e componentes está em [`docs/DOCUMENTACAO_LAYOUT_UI.md`](docs/DOCUMENTACAO_LAYOUT_UI.md).

### Configuração de UI centralizada (layout.json)

Todas as proporções, cores e tipografia da UI vivem em [`Source/layout.json`](Source/layout.json), editável sem recompilar o C++ (as regras de espelhamento saíram do JSON na v0.10.6 — o espelhamento actual vive no código: o deck 2 troca as zonas, sem espelhar o interior). Um script Python ([`tools/layout_codegen.py`](tools/layout_codegen.py)) converte esse JSON em [`Source/LayoutConfig.hpp`](Source/LayoutConfig.hpp) em tempo de build via CMake, injetando `constexpr`/`inline const` direto no binário — zero parsing de JSON em runtime.

Para regenerar o header após editar o JSON:

```bash
python tools/layout_codegen.py
```

Ou deixe o CMake fazer isso automaticamente (o target `djdeck` depende de `djdeck_layout_codegen`).

--- 

## Funcionalidades

| Recurso | Situação |
|---|---|
| Dois decks independentes (Play/Pause + seek por slider) | ✅ Funcionando |
| Mixer de 2 canais com crossfader | ✅ Funcionando |
| Gain por deck (0.0 – 1.0) | ✅ Funcionando |
| Equalizador de 3 bandas (LOW/MID/HIGH) | ✅ Funcionando |
| Filtro passa-baixa / passa-alta bipolar | ✅ Funcionando — knob `FILTER` bipolar no mixer de cada canal (liga o estágio `DeckPlayer::setFilterAmount`) |
| Velocidade de reprodução (0.5× – 3.0×) | ✅ Funcionando |
| Posição da faixa (seek pelo slider inferior do deck) | ✅ Funcionando |
| Waveform com playhead em tempo real | ✅ Funcionando |
| Big waveform (agulha fixa, onda rolante) | ✅ Funcionando |
| Mini waveform (faixa estática, agulha móvel, sem grade — a grade fica só na big) | ✅ Funcionando |
| Detecção de BPM por áudio (TagLib → análise de áudio → `--.--`) | ✅ Funcionando — execução em segundo plano e persistência na biblioteca |
| Key musical no cabeçalho do deck (clássica e Camelot) | ✅ Funcionando — propagada ao carregar ou arrastar uma faixa |
| Cabeçalho do deck com capa/arte placeholder, BPM e tom separados | ✅ Funcionando — BPM 70% / tom 30%, SYNC e MASTER empilhados (MASTER define quem é o master: o escravo segue o tempo do master) |
| Layout centralizado em JSON com codegen C++ | ✅ Funcionando — `Source/layout.json` → `Source/LayoutConfig.hpp` |
| Carregamento via FileInputSource (sem ler arquivo inteiro em memória) | ✅ Funcionando |
| Playlist com título / artista, álbum, gênero, rating e duração | ✅ Funcionando (via TagLib) — metadados extraídos e persistidos em `library.sqlite` |
| Arrastar faixa da playlist para um deck | ✅ Funcionando |
| Navegação da biblioteca por pastas (Biblioteca / Playlists / Explorer) | ✅ Funcionando — `Explorer` lê o disco em thread separada, sem congelar a interface |
| Playlists e pastas persistidas em SQLite | ✅ Funcionando — criar, renomear, mover e excluir pelo menu de contexto (só registro virtual; nenhum áudio é apagado) |
| Tabela filtrada pelo nó selecionado | ✅ Funcionando — modos `all`, `playlist`, união da pasta e pasta do disco |
| Arrastar faixa da tabela para uma playlist | ✅ Funcionando — payload tipado com **todas** as faixas selecionadas; texto externo é ignorado |
| Adicionar / remover seleção da playlist pelo menu da linha | ✅ Funcionando — clique direito dentro da seleção não a colapsa |
| Duplo-clique na playlist carrega no Deck 1 | ✅ Funcionando |
| Arrastar arquivo do Explorer para a playlist | ✅ Funcionando |
| Arrastar arquivo do Explorer para um deck | ✅ Funcionando |
| Diálogo de configuração de áudio (device / sample rate / buffer size) | ✅ Funcionando |
| Detecção de troca de dispositivo de áudio | ✅ Funcionando (apenas loga) |
| Verificação offline sob comando explícito (`Verificar`) | ✅ Funcionando — uma decodificação, BPM/tom/grade/picos, cache por `content_hash`, com indicador animado de atividade na playlist |
| Grade Linear/Dynamic editável por deck | ✅ Funcionando — nudge, ×2/÷2, troca de modo, clique na mini waveform, botão GRID à esquerda do MASTER e botão X para fechar o painel |
| Tabela Camelot canônica (Harmonia 1..12) | ✅ Funcionando — compartilhada entre analisador e badge |
| Testes automatizados (Catch2) | ✅ Implementados — 410 casos, zero SKIPs (9 asserções do gate da linha de decks são pré-existentes, a aguardar decisão de design) |

> **Auditoria de código (2026-11-30):** `D:\Documentos\MAIN\05_WORK\Projetos\Projetos_REA\rekordbox\auditoria-2026-11-30.md` (fora do repo público).
> A `v0.7.1` corrige os achados A1 (perda irreversível de biblioteca), A2 (crosstalk
> estéreo no EQ) e A6 (configure quebrado com testes desligados); a `v0.7.2` e a
> `v0.7.3` fecharam mais achados (A3-A5, M1-M16 — ver CHANGELOG).

### Formatos de áudio suportados

O `AudioFormatManager` registra os formatos básicos do JUCE:

- WAV / AIFF
- FLAC
- Ogg Vorbis
- MP3

---

## Como usar

1. **Adicionar faixa** — clique em `Adicionar faixa` e escolha um ou mais arquivos. Também é possível arrastar arquivos do Explorer para a playlist.
2. **Carregar num deck** — arraste a linha da playlist até o deck desejado (o deck em destaque mostra “Solte para carregar”), ou dê duplo-clique para carregar no Deck 1.
3. **Reproduzir** — `Play` inicia e pausa (o mesmo botão alterna os dois estados). Não há botão STOP nem setas de seek: a posição é ajustada no slider inferior.
4. **Ajustar** — o slider esquerdo do mixer é o **gain**, o vertical ao lado do jog é a **velocidade** (±16%) e o slider inferior de cada deck é a **posição** na faixa. O jog tem um anel branco que gira com a batida (com um corte no topo), um retângulo vermelho que marca a posição da faixa e um anel azul parado.
5. **Mixer** — use os controles de crossfader, TRIM, EQ (LOW/MID/HIGH) e FILTRO (passa-baixa/passa-alta bipolar) de cada canal.
6. **Configurar áudio** — o botão `Settings` abre o seletor de dispositivo, sample rate e tamanho do buffer.

---

## Requisitos

| Item | Versão |
|---|---|
| CMake | ≥ 3.25 |
| Compilador | C++17 — **MSVC 2019+ (Visual Studio 2022 recomendado)** |
| Arquitetura | **x64** |
| JUCE | 9.0.5 (baixada automaticamente via `FetchContent`) |
| SO | **Windows** |

Não é preciso instalar o JUCE manualmente — o `CMakeLists.txt` faz o download automaticamente na primeira configuração.

> **Plataforma suportada: apenas Windows x64 com MSVC.** O detetor Beat This! (`BeatThisDetector`) usa o ONNX Runtime distribuído como pacote NuGet para
> Windows x64, e o `CMakeLists.txt` (linhas 89-94) aborta a configuração com
> `FATAL_ERROR` em qualquer outra plataforma — falhar claramente é melhor do
> que selecionar uma biblioteca inválida. **Linux e macOS não compilam.**
> As instruções que existiam aqui para essas plataformas (e o `apt install`
> de dependências de áudio do Linux) foram removidas na v0.7.4 porque
> descreviam um caminho que o build rejeita.

> **Nota sobre o Windows:** o projeto usa runtime estático do MSVC (`/MT`), então o `.exe` gerado não depende de DLLs redistribuíveis do Visual C++.

---

## Compilando

### Windows (Visual Studio 2022)

```powershell
cmake -B Builds -G "Visual Studio 17 2022" -A x64
cmake --build Builds --config Release --target djdeck
```

O executável fica em:

```
Builds/djdeck_artefacts/Release/djdeck.exe
```

### Plataformas não suportadas

`cmake` em Linux ou macOS aborta com `FATAL_ERROR` (o ONNX Runtime do Beat
This! só existe para Windows x64). Não há caminho de compilação suportado
fora do Windows — ver "Requisitos" acima.

### Testes automatizados

O projeto inclui uma suíte de testes com Catch2 (opcional, ativada por padrão):

```bash
cmake -B Builds -DJDECK_ENABLE_TESTS=ON
cmake --build Builds --config Debug --target djdeck_tests
```

### Dependências (Windows)

Nenhuma instalação manual: JUCE, Catch2, TagLib, SQLite e o ONNX Runtime são
trazidos pelo `FetchContent` na primeira configuração.

---

## Estrutura do projeto

```
djdeck/
├── CMakeLists.txt              # build FetchContent do JUCE + módulos
├── Source/
│   ├── Main.cpp                # ponto de entrada (JUCEApplication)
│   ├── MainComponent.h/.cpp    # janela, mixer, layout, drag-and-drop
│   ├── DeckTransportLayout.h   # geometria pura do slider de posicao e dos pads
│   ├── DeckLayout.h            # motor de geometria do deck (fonte unica)
│   ├── MixerLayout.h           # motor de geometria do mixer e do canal
│   ├── ResponsiveLayout.h      # motor responsivo das bandas da janela
│   ├── MockColors.h            # paleta viva dos mocks (mock::*)
│   ├── DeckComponent.h/.cpp    # UI de um deck (transport, pads, jog)
│   ├── DeckHeaderComponent.h/.cpp # cabeçalho: capa, título, artista, BPM, tom, tempos, SYNC/MASTER
│   ├── DeckPlayer.h/.cpp       # áudio de um deck (transporte, DSP, ganho)
│   ├── BigWaveformComponent.h/.cpp  # onda rolante, agulha fixa no centro
│   ├── MiniWaveformComponent.h/.cpp # onda estática, agulha móvel
│   ├── MixerComponent.h/.cpp   # UI do mixer (strips, crossfader)
│   ├── ChannelStripComponent.h/.cpp # UI de um canal (VU, TRIM, EQ, fader)
│   ├── LibraryComponent.h/.cpp# biblioteca (árvore + lista de faixas)
│   ├── LibraryTreeModel.h/.cpp # árvore de navegação da biblioteca
│   ├── PlaylistComponent.h/.cpp # tabela de faixas, importação e persistência
│   ├── PlaylistDragPayload.h   # payload de drag-and-drop com arquivo, BPM, título, artista e key
│   ├── LibraryStore.h/.cpp     # persistência XML da biblioteca
│   ├── Song.h/.cpp             # modelo de uma faixa
│   ├── BpmDetector.h/.cpp      # detecção de BPM por análise de áudio
│   ├── CamelotKeyComponent.h/.cpp # conversão e exibição de key musical
│   ├── GlobalHeaderComponent.h/.cpp # cabeçalho global
│   ├── RekordboxLookAndFeel.h/.cpp# LookAndFeel customizado
│   ├── SettingsDialog.h        # diálogo de dispositivo de áudio
│   ├── TagLibReader.h/.cpp     # leitura de metadados (ID3, Vorbis, MP4, APE)
│   ├── layout.json             # configuração centralizada de UI (cores, proporções, tipografia)
│   └── LayoutConfig.hpp        # GERADO a partir de layout.json (não editar à mão)
├── tests/
│   ├── main.cpp                # ponto de entrada dos testes (inicializa JUCE)
│   ├── test_song.cpp           # testes de Song / metadados
│   ├── test_deckplayer.cpp     # testes de DeckPlayer (ganho, cue, speed, posição)
│   ├── test_crossfader.cpp     # testes de CrossfaderComponent (curva constant power)
│   ├── test_waveform.cpp       # testes de waveform (MP3, FileInputSource, caches)
│   ├── test_bpm_detector.cpp   # testes do detector de BPM por áudio
│   └── test_deckheader.cpp     # testes do cabeçalho dos decks (BPM/tom, capa, SYNC/MASTER)
├── docs/
│   ├── ROADMAP.md              # planejamento e decisões de arquitetura
│   └── DOCUMENTACAO_LAYOUT_UI.md # guia de estilo, layout e componentes
├── tools/
│   └── layout_codegen.py       # codegen: layout.json -> LayoutConfig.hpp
├── cmake/
│   └── LayoutCodegen.cmake    # módulo CMake do codegen
└── Builds/                     # artefatos de build (ignorado pelo git)
```

### Como as peças se conectam

```
Main.cpp (DJApplication)
  └── MainWindow (DocumentWindow)
        └── MainComponent (AudioAppComponent + DragAndDropContainer)
              ├── mixerSource (MixerAudioSource)  ← saída para o dispositivo
              │     ├── deckPlayer1 (DeckPlayer)
              │     └── deckPlayer2 (DeckPlayer)
              ├── deck1 / deck2 (DeckComponent)   ← UI + alvo de drop
              ├── mixer (MixerComponent)          ← UI do mixer
              ├── library (LibraryComponent)      ← árvore + lista de faixas
              └── settingsDialog (SettingsDialog) ← config de áudio
```

O fluxo do áudio por deck é:

```
arquivo → AudioFormatReader → AudioFormatReaderSource → AudioTransportSource
        → ResamplingAudioSource (gain + velocidade) → [Trim/EQ/Filtro/Crossfade]
        → MixerAudioSource → saída
```

---

## Notas de implementação

Alguns pontos que exigem atenção ao mexer no código:

- **Versão:** `CMakeLists.txt` (`project(djdeck VERSION ...)`) e `Source/Main.cpp` (`ProjectInfo::versionString` / `versionNumber`) mudam em conjunto — estão em `0.10.0` / `1000`: a série 0.10.x não sobe a versão in-app desde a v0.10.0; as releases (v0.10.1…v0.10.5) são tags git.
- **Uma fonte para o BPM: a persistida.** O jog e o cabeçalho leem `DeckPlayer::getBpm()` — o mesmo valor que a coluna BPM da tabela (`analysis_results.bpm`, com prioridade sobre a tag). A grade **não** escreve a exibição: `applyBeatGrid` só entrega os marcadores à mini waveform. O BPM dentro do blobo da grade (`active_grid.bpm`) é o da **grade**, e nas faixas com activa `userEdited` diverge do analisador — era essa divergência que punha o disco a mostrar um número que não existe em nenhuma coluna do banco.
- **Com o SYNC ligado, o SYNC é quem manda no tempo.** O slider de pitch do escravo fica desactivado enquanto o sync está ligado: o trim é compensado na base (`DeckPlayer::applyCurrentSpeed` multiplica a base pelo trim), por isso mexer no pitch já não muda o que se ouve. Desligar o SYNC congela o tempo audível na base (`freezeAudibleSpeedIntoBase`) — sem isso o tempo saltaria pelo factor do trim.
- **O escravo do sync não pode derivar do mestre.** O trim multiplica a base do escravo, e a compensação que a razão faz é uma *fotografia* do trim no momento da escrita: se o trim mudar depois, o tempo efetivo foge do mestre sem que nada dê pelo (medido: 0,2% = 0,119 s por minuto = uma batida numa faixa de 4 minutos). Por isso a razão é **re-derivada** sempre que o BPM efetivo do escravo se afasta do mestre (`DeckSyncController::needsRatioUpdate`) — como o Mixxx, que repõe o `rate_ratio` do seguidor sempre que o líder muda.
- **A fase do sync mede-se pelos marcadores da grade de CADA deck**, não pelo 0 do ficheiro e nunca pelo período do outro deck: `BeatGrid::beatPhaseAt` dá a fracção da posição audível dentro do beat que a contém (o beat anterior e o seguinte *daquela* grade, com o período local). Medir os dois decks pelo período do MESTRE era o defeito — com BPMs nativos diferentes (130/126) a fracção do escravo saía errada 16 ms e o erro CRESCIA com a posição, pelo que a grade do escravo nunca batia com a do mestre. Em 17 faixas reais a âncora ia de 0,045 s a 4,5 s e só 1 estava em 0.
- **A fase alinha-se com um seek único, e o servo de fase segura-a depois.** Uma diferença de *posição* só se fecha movendo a posição: a v0.7.11 tentou alinhá-la com uma correcção de velocidade (deriva) e falhou — a latência do motor do escravo (key lock, ~150 ms) difere da do mestre (vinyl, ~13 ms) e a diferença permanente aparecia no erro, pelo que a correcção saturava e afastava o BPM em vez de aproximar. O **seek único** (`setAudiblePosition`, que compensa a latência do motor) continua a ser o que ALINHA — no clique do SYNC, e só com os dois a tocar. Depois disso o servo (`DeckSyncController::phaseServoFactor`) corrige a fase por **razão**, com o erro medido em **fração de batida** (limitado por construção a ±1/2 batida) e não em posição absoluta: banda morta de 1% de batida, ganho 0,7, passo máximo 2%, tecto 0,95–1,05. É por isso que ele CONVERGE em vez de saturar — e volta a 1,0 sozinho na banda morta, sem desvio de tom residual. A escrita da razão continua a ser por **evento** (o factor do servo mudou mais de 0,05%), não a cada quadro. Depois do seek, o **watchdog de fase** toma conta da recuperação no `timerCallback`: enquanto o desvio é inferior a **¼ de batida** é o servo que continua a afinar (por razão, sem salto audível); acima disso, um **único seek** salta até à batida da grade mais próxima (`BeatGrid::nearestBeatTo`), limitado a **meia batida**. Mede o desvio em **batidas**, não em segundos, e não quantiza o destino — o djdeck corrige a fase *relativa* entre os dois playheads, não uma posição absoluta de grade.
- **Literal com acento: `u8"..."` + `juce::String::fromUTF8`.** Um literal `const char*` cru é lido pelo MSVC na codepage do sistema — o texto nasce em mojibake antes de qualquer código correr. A guarda de UTF-8 (`tests/test_ui_utf8.cpp`) varre `Source/` **e** `tests/` para apanhar isto; nos testes, o *nome* de um caso pode ter acentos (vai para o relatório do Catch2), mas um *valor* não.
- **Caminho do TagLib:** o `TagLibFileStream` abre por caminho largo (`_wfopen`) — é o que faz os caminhos acentuados funcionarem no Windows. E o `TagLibReader` lê as tags pela **tag ID3v2** (UTF-8), não pelo mapa de propriedades fundido: em WAV, o TagLib escreve os mesmos caracteres duas vezes (no frame ID3v2 e no chunk RIFF INFO, que é Latin-1), e no mapa fundido o chunk INFO vem à frente.
- **`Rectangle::removeFromLeft()` devolve a faixa removida, não o restante.** Em `LibraryTreeModel::paintItem`, desenhar o texto no valor devolvido colocava o rótulo num rect de ~12 px sobre o ícone e a árvore parecia vazia. Usar `getReference()`/`getUnchecked()` no JUCE 9 também devolve por valor — nunca tire `&` desses acessores.
- **`MainComponent` herda de `juce::DragAndDropContainer`.** Ele é um *mixin* (não deriva de `Component`), então convive com `juce::AudioAppComponent`. É ele que fornece `startDragging()` e roteia os eventos de drop.
- **`setSize()` vem depois de `addAndMakeVisible()`.** `setSize()` dispara `resized()`, e é `resized()` que distribui os bounds entre os filhos. Chamar `setSize()` antes dos filhos existirem resulta em **tela preta**.
- **`juce::Array::getUnchecked()` e `operator[]` retornam por valor** no JUCE 9. Pegar o endereço (`&`) de um deles gera um ponteiro para um temporário. Use `getReference()`.
- **O `AudioThumbnail` não copia o buffer.** Ele mantém o ponteiro e o lê numa thread de background, então o `AudioBuffer` precisa viver enquanto o thumbnail o usa — por isso `waveformBuffer` é um member de `WaveformDisplay`.
- **`thumbnailCache` é declarado antes dos decks.** Membros são destruídos na ordem inversa da declaração, e o `AudioThumbnail` de cada deck acessa esse cache no shutdown.
- **Não redeclare `deviceManager` em `MainComponent`.** `AudioAppComponent` já expõe `protected AudioDeviceManager& deviceManager`; declarar outro member com o mesmo nome cria dois managers distintos e um gerencia um device morto.
- **`DeckComponent` usa `setInterceptsMouseClicks(true, true)`.** O JUCE localiza o alvo do drop via `getComponentAt()` → `hitTest()`. Com `false`, o hit-test falha nas áreas do deck sem filho e o drop é ignorado silenciosamente.
- **Waveform carrega via `FileInputSource`, não via `AudioBuffer` inteiro.** Isso evita carregar arquivos longos na memória. O `AudioThumbnail` assume a posse do source e o destrói quando substituído.
- **Caches separados:** `miniThumbnailCache` e `bigThumbnailCache` são instâncias distintas de `juce::AudioThumbnailCache` em `MainComponent`, evitando corrupção entre a mini e a big waveform do mesmo arquivo.
- **Sincronização deck↔waveform:** `DeckComponent` expõe um callback `onTrackLoaded` para que o `MainComponent` possa atualizar a UI quando uma faixa é carregada, evitando includes circulares.
- **Análise offline:** `AnalysisService` usa uma única worker e uma conexão SQLite separada da GUI. A importação nunca dispara análise — só o comando explícito "Verificar" (`PlaylistComponent::submitVerificationFor`) muda o status para `queued`. Reabrir o app não repete análise válida.
- **`File::getFileExtension()` no JUCE 9 devolve a extensão COM ponto** (`.mp3`). Comparar com `"mp3"` nunca casa: foi o que fez os 6 testes de waveform saltarem como "ambientais" com o arquivo real presente em disco. Use `hasFileExtension (".mp3")`.
- **Fim de arquivo MP3 não é erro.** `MP3Reader::readSamples()` devolve `false` quando não há mais frames, e `lengthInSamples` é uma estimativa que pode exceder o decodificável (medido: 27.136 samples ≈ 0,62 s a mais). `TrackAnalysisPipeline` trata `false` após progresso como EOF, descarta o último bloco e reporta o total realmente decodificado.
- **Bloco parcial:** `AudioBuffer` é reutilizado; `WaveformPeakBuilder::addBlock` e `downmixToMono` recebem a contagem válida para não arrastar samples da iteração anterior.
- **BPM no jog:** ao carregar uma faixa, header e jog leem `player->getBpm()` **após** o fallback do TagLib — atualizar só o header deixa o jog em `--.--`. A **grade não escreve a exibição**: `applyBeatGrid` só entrega marcadores à mini waveform. O BPM que o jog mostra é o da tabela (o persistido), e é ele que o pitch escala — a partir da v0.8.1, o caminho de carga e o tardio (`applyLateBpm` + `applyLateGrid`) convergem para o mesmo número.
- **BPM efetivo no jog:** o valor desenhado no disco é `bpm × (1 + pitch/100)`, com `bpm` = o persistido da faixa. O slider de pitch precisa chamar `jogWheel.setPitchPercent()` para o disco acompanhar.
- **Grade no drag:** o `PlaylistDragPayload` carrega a grade ativa e o `trackId`; `itemDropped` precisa repassá-los — omiti-los deixa a faixa sem barras de beat apesar da análise concluída.
- **Tom no deck:** a coluna Tom do cabeçalho é sempre Camelot (`setKey`/`setRawKey` convertem; `setCamelotCode` sobrepõe).
- **Overlay do editor de grade:** `gridEditor` é `addChildComponent` (nasce oculto). `setVisible(true)` **não** chama `resized()` — um componente que só recebe bounds dentro de `resized()` quando visível fica 0×0 e nunca aparece. `DeckComponent::updateGridEditorBounds()` é chamado no clique do GRID e no `resized()`; use `toFront(false)` para sobrepor o cabeçalho.
- **Visibilidade de componentes:** `addAndMakeVisible()` chama `setVisible(true)`; para um overlay que começa oculto use `addChildComponent()`.

---

## Estado do projeto

Os itens planejados — extração de metadados com TagLib, BPM, detecção de BPM por áudio, fonte customizada, interpolação de pitch, espectro em tempo real, segunda saída de áudio (fone), DVS — estão detalhados em [docs/ROADMAP.md](docs/ROADMAP.md).

O **layout é inspirado na temática do Rekordbox**: biblioteca de faixas à esquerda, decks lado a lado à direita, tema escuro e alto contraste entre a waveform e o fundo. O `LookAndFeel` próprio é o que vai concretizar isso.

Também está implementada a análise offline com cache: Beat This! `small0`
(beats/downbeats e BPM), detecção de tonalidade, fallback DSP quando o ONNX
falta, banco SQLite local sem criptografia e grades Linear/Dynamic editáveis
por deck. A tabela Camelot é canônica (Harmonia 1..12 com A/B) e compartilhada
entre analyzer e badge.

Duas decisões de arquitetura já tomadas:

- **TagLib** será a biblioteca de metadados (substitui a leitura manual atual).
- **Xwax não será usado.** O projeto não vai trabalhar com timecode, então não há motivo para trazer essa dependência — e com ela, o DVS/vinyl control fica fora do escopo por ora.

### Pendências conhecidas

- **Acentuação em textos da interface — resolvida.** Os literais acentuados que chegam a `juce::String` usam `juce::String::fromUTF8(u8"...")`; a flag `/utf-8` garante que o MSVC leia os fontes como UTF-8. O teste `test_ui_utf8.cpp` verifica os cabeçalhos da playlist byte a byte e varre todos os literais não-ASCII de `Source/` para impedir regressões.
- **Segunda saída de áudio (PFL / fone).** Ainda não implementada — em aberto no [roadmap](docs/ROADMAP.md).

---

## Agradecimentos

- [JUCE](https://github.com/juce-framework/JUCE) — framework de áudio e GUI.
- [TheAudioProgrammer/juceDjApp](https://github.com/TheAudioProgrammer/juceDjApp) — projeto de referência usado como base para a estrutura dos decks e da playlist.
- [Rekordbox 6.6.8](https://rekordbox.com/) — o comportamento observado nesta aplicação serviu de **inspiração** para o desenho do watchdog de fase, do beat jump sobre a grade e da correcção da latência ao mexer no pitch. **Não houve cópia nem portagem de código**: o que se tomou como referência foi o *comportamento*, e as implementações do djdeck são de raiz, com aritmética, limiares e estruturas de dados próprios.
- [Mixxx](https://mixxx.org/) — a leitura do código (GPLv2 ou posterior) mostrou um mecanismo que resolve o mesmo problema de `Grade que encaixa`: a taxa de reprodução multiplica a escala de pixels e a waveform e a grade partilham o eixo. O djdeck aplicou o **conceito**, não o código — três linhas de aritmética e uma condição, reimplementadas de raiz com uma diferença deliberada (a taxa rampada, não a alvo). Nenhum ficheiro do Mixxx foi copiado, derivado ou ligado, pelo que nenhuma obrigação de licenciamento se aplica; a atribuição fica registada aqui e no CHANGELOG.

---

## Licença

Este projeto está sob a licença **AGPL-3.0** — a mesma do JUCE — para que a combinação com o framework permaneça compatível com a distribuição.

O framework [JUCE](https://juce.com/legal/juce-9-licence/) é duamente licenciado: **AGPLv3** ou licença comercial da JUCE. Se você pretende distribuir esta aplicação de forma fechada, é necessário obter uma licença comercial da JUCE.

O texto completo da licença está em [`LICENSE`](LICENSE).
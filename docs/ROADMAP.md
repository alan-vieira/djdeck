# Roadmap

Planejamento do projeto. A ordem dos itens reflete a prioridade atual.

> **Guia visual e de construção:** ver
> [`DOCUMENTACAO_LAYOUT_UI.md`](DOCUMENTACAO_LAYOUT_UI.md) — paleta de cores
> medida, divisão de layout, especificação dos componentes (big waveform,
> mixer, EQ, VU meter, jog wheel, knobs, biblioteca) e as armadilhas da API
> JUCE 9.

> **Entregue na v0.7.0: navegação da biblioteca.** Árvore com `Biblioteca` / `Playlists` / `Explorer`, quatro modos de visão (`all`, `playlist`, `playlistFolderUnion`, `path`), schema SQLite v3, CRUD virtual de pastas e playlists, arrastar a seleção inteira faixa→playlist e menu de contexto na linha. Ver o plano em `docs/superpowers/plans/2026-11-30_biblioteca-navegacao-plano.md`.

> **Release atual:** `v0.10.5` — **separadores entre módulos** (estilo Rekordbox 7): linhas finas de 1px na cor preta dividem bigwaveform|decks+mixer, decks+mixer|biblioteca, deck1|mixer e mixer|deck2. **Paleta de cores padronizada**: fundos de módulos em `#1e1e1e`, waveforms em `#000000`, jog em `#ffffff`/`#1473eb`/`#000000`, pads em `#0f0f0f`, texto primário em `#ffffff`. Interior do deck com display 40 + mini waveform 34 + zona 412|261 (deck 2 troca as zonas, sem espelho); CUE/PLAY circulares, Q do quantize visível, pads cinza A-H, jog com corte a girar e retângulo vermelho a começar no topo; mixer mock 10 com VU central e knob FILTRO por canal; browser mock 11 com sidebar expandida; janela auto-ajustável com piso 1024×640 e gate de pixels multi-tamanho. Paleta centralizada em `MockColors.h`. Ver [CHANGELOG](../CHANGELOG.md) §[0.10.4]. A `main` já inclui a v0.10.6 (unificação da geometria do layout + reorganização da documentação; por taguar) e regista a decisão de **separação simétrica** da linha de decks (implementação pendente) — ver [CHANGELOG](../CHANGELOG.md) §[0.10.6].
>
> **Releases intermédias não detalhadas abaixo:** `v0.9.0` (auditoria completa) e `v0.10.0`–`v0.10.4` (migração do layout desktop, paleta padronizada, separadores, mocks 10/11) — notas completas no [CHANGELOG](../CHANGELOG.md).
> **Release anterior:** `v0.8.1` — **o BPM do jog não era o BPM da tabela.** A mesma faixa tinha dois números persistidos em colunas diferentes (`analysis_results.bpm` e `active_grid.bpm`), e `applyBeatGrid` sobrescrevia a exibição com o da grade depois de o caminho de carga publicar o persistido. Medido em 17 faixas: **7 divergiam**, todas com grade activa `userEdited`. Agora o jog e o cabeçalho mostram o **persistido**, escalado temporariamente pelo pitch, e a grade fica com os marcadores (beat jump e fase do sync).
>
> **Release anterior:** `v0.8.0` — **o detector de tom dava o tom errado, o beat jump aterrava entre batidas e o sync não recuperava sozinho.** O CQT passa a ser a transformada que o modelo foi treinado para receber (verificada contra o `librosa.cqt` a 0,99997) e o analisador reamostra a taxa nativa — uma faixa a 48 kHz saía **+1,47 semitons deslocada**; o **beat jump** passa a contar os **marcadores da grade** e a usar `setAudiblePosition`; mexer no pitch desconta a latência da taxa **actual** do motor; e o **watchdog de fase** recupera o sync com um **único seek** no `timerCallback`, em vez de deixar o servo levar ~12 s a fechar meia batida.
>
> **Release anterior:** `v0.7.15` — **BPM, grade e fase do sync corrigidos em conjunto**: o BPM deriva dos timestamps dos beats (o histograma trocava a oitava), a grade Dynamic detectada deixa de ser substituída por uma Linear na reanálise (a manual é preservada byte a byte) e a fase mede-se na grade de cada deck. Acrescenta o **servo de fase contínua** (recupera a fase depois de um seek, por razão, sem salto audível). Backfill idempotente da biblioteca à abertura do banco.
>
> **Release anterior:** `v0.7.14` — **o escravo do sync já não deriva do mestre**: a razão é re-derivada sempre que o BPM efectivo do escravo se afasta do mestre (a compensação do trim deixou de ser uma fotografia), o slider de pitch do escravo ficou morto enquanto o sync manda no tempo (o timer re-activava-o 30 vezes por segundo), e o pitch do jog deixou de ser aplicado duas vezes. Medido na captura: 130,60 contra 130,86 = 0,2% = 0,119 s por minuto = 1 batida numa faixa de 4 minutos.
>
> **Release anterior:** `v0.7.13` — terceiro bloco de hotfixes da auditoria: MASTER e CUE ligados, dados da playlist (M5/M6/M8), integridade das tags e thread-safety do ganho (M13).
>
> **Release anterior:** `v0.7.2` — segundo bloco de hotfixes da auditoria: cancelamento de análise (A4), cache por conteúdo (A5), ganho inicial do crossfader (M12) e testes sem SKIP ambiental (M16). O filtro LP/HP foi deixado para ser exposto na UI em versão posterior (achado A3).
>
> **Release anterior:** `v0.7.1` — hotfixes de integridade resultantes da auditoria de código de 2026-11-30: a biblioteca não é mais apagada quando a leitura inicial do banco falha (A1), o EQ não compartilha estado entre os canais esquerdo e direito (A2) e o projeto volta a configurar e compilar com `-DDJDECK_ENABLE_TESTS=OFF` (A6).
>
> **Release anterior:** `v0.7.0` — navegação real da biblioteca com persistência em SQLite, filtros por nó e arraste multi-faixa para playlists; corrige também os rótulos da árvore e o drop de seleções múltiplas.
>
> **Release anterior:** `v0.6.4` — ajustes de interface sobre a v0.6.3: marcador
> do jog correndo na calha preta, grade de beats apenas na big waveform, botão
> GRID ao lado do MASTER e botão X para fechar o painel da grade. A `v0.6.3`
> trouxe slider de posição e pads visíveis, jog wheel redesenhado com anel
> branco girando na batida e anel azul parado; a `v0.6.2` corrigiu a abertura
> do painel de ajuste da grade, a `v0.6.1` trouxe a grade no arraste, o tom
> Camelot no deck e o BPM efetivo no jog; a `v0.6.0` trouxe a análise offline.

---

## Decisões de arquitetura

| Decisão | Motivo |
|---|---|
| **TagLib** para extração de metadados | Biblioteca C++ open source e multiplataforma, com suporte a tags ID3 (MP3), Vorbis Comments (OGG/FLAC), MP4 e APE. Substitui a leitura manual de metadados. |
| **Não usar Xwax** | Xwax é escrito em C e focado no controle via *timecode* (vinyl control). Como o projeto **não vai trabalhar com timecode**, não há razão para trazer essa dependência. |
| **Sem DVS por enquanto** | O Digital Vinyl System exige timecode. Fica para uma fase futura, caso o controle por vinyl seja realmente desejado. |
| **SQLite local, sem criptografia do banco** | Decisão do usuário: arquivo único em `%APPDATA%/djdeck/library.sqlite`, sem SQLCipher, sem `PRAGMA key` e sem senha de abertura. Não registrar credenciais em nenhum artefato. |
| **Schema próprio** | `tracks`, `analysis_results`, `beat_grids` e `waveform_levels` (não `waveform_mipmaps`). Grids detectado/ativo e níveis de waveform persistidos em transações atômicas. |
| **Beat This! `small0` como extrator** | Beats + downbeats com o contrato de pré-processamento validado contra Python; o BPM global é derivado dos beats. `model_id=beat_this_small0`. |
| **Fallback DSP `BpmDetector`** | Falha ou ausência do ONNX degrada para o detector DSP; a importação da faixa nunca é bloqueada. `bpm_source` no banco distingue `beat_this_ml` de `dsp_fallback`. |
| **Grades Linear e Dynamic** | Aritmética canônica em `BeatGrid.cpp`; o editor `BeatGridEditor` apenas delega. `active_grid` guarda o modo escolhido sem corromper `detected_grid`. |
| **Cache por conteúdo** | A invalidacao usa `content_hash` (SHA-256) + tamanho + mtime. Reabrir o app não repete análise válida; importar a mesma faixa modificada invalida o cache. |

### Alternativas avaliadas para DVS / vinyl control

| Opção | Situação |
|---|---|
| **Ms Pinky** | Não suporta M1 (Protocolo de Vinil Subtrativo). |
| **Xwax** | Escrito em C. Descartado — o projeto não vai usar timecode. |
| **Implementação própria** | Em aberto. Só faz sentido se o vinyl control entrar no escopo. |

---

## Geral

- [x] **Esquema de cores e gráficos de UI customizados** — `RekordboxColours` + `RekordboxLookAndFeel` implementados, paleta medida no Rekordbox (`RekordboxColours` removido na v0.10.6 — a paleta vive em `MockColors.h`/`layout.json`; o `RekordboxLookAndFeel` mantém-se).
- [x] **Migracao do layout desktop (fases 1-6 e 8-9)** — topologia nova
  em producao (bandas 232|274|flex, mixer 94, arvore 218), interior do
  deck refeito (display 40, zonas 412|261, deck 2 troca zonas), mocks
  07/08/10/11 aplicados, janela auto-ajustavel e gate de pixels
  multi-tamanho. Ver [GUIA_MIGRACAO_LAYOUT_DESKTOP.md](GUIA_MIGRACAO_LAYOUT_DESKTOP.md).
  Entrega na v0.10.0.
- [x] **Layout centralizado em `Source/layout.json`** — geometria, cores, tipografia e regras de espelhamento são geradas para `Source/LayoutConfig.hpp` durante o build por `tools/layout_codegen.py`.
- [ ] **Fonte customizada** (open source) — hoje usa a fonte padrão do sistema.
- [x] **Key Lock / Master Tempo + lógica de interpolação** — entregue na v0.7.8
  (`TimeStretchAudioSource`, Signalsmith Stretch 1.4.0). O modo altera o tempo com
  o **pitch intacto** e duração constante. O **botão** chegou na v0.7.9: um
  cadeado ao lado do slider de pitch (nós `keyLock1`/`keyLock2` do Figma), que
  alterna o modo do deck.
- [x] **SYNC e MASTER funcionais** — o escravo segue o mestre pelo
  `DeckSyncController` (matemática pura), sem o limite de ±16% que truncava o
  comando em silêncio. Ver `D:\Documentos\MAIN\05_WORK\Projetos\Projetos_REA\rekordbox\auditoria-2026-11-30.md`, §6.3.
- [x] **Sync contínuo + alinhamento de fase** — entregue na v0.7.11 e
  corrigido na v0.7.12: com o SYNC ligado, o BPM efectivo do escravo passa a ser
  o do mestre e a razão só é aplicada **por evento** (quando o BPM do mestre ou
  do escravo muda), não a cada quadro. A fase alinha-se com um **seek único** no
  momento de ligar o SYNC, e só com os dois decks a tocar — com o escravo parado
  o SYNC acerta o tempo e a fase alinha-se na mão, como no Serato. Com o SYNC
  ligado, o SYNC é quem manda no tempo: o pitch do escravo é compensado na base
  e o slider fica desactivado enquanto o sync está ligado. Desligar o SYNC não dá
  tranco — o tempo audível é congelado na base e o trim continua onde estava.
  A limitação que aqui se registava ("a fase é alinhada pelas posições") está
  resolvida: a fase mede-se entre os marcadores da grade de cada deck, o que
  também resolve a diferença de âncoras (0,045 s a 4,5 s em 17 faixas reais).
  Nem todas as faixas têm *downbeat* persistido — sem ele o primeiro beat faz
  de âncora.
  **Lição da v0.7.12:** a correcção da fase por *velocidade* (deriva) não
  funciona — um erro de posição não se fecha com velocidade; a diferença
  permanente da latência entre os dois motores (key lock ~150 ms, vinyl ~13 ms)
  aparecia no erro e afastava o BPM em vez de aproximar.
- [x] **Detecção e edição de grade** — a análise (Beat This! `small0`) dá a
  grade em ms, o editor de grade (botão GRID no deck) tem nudge ±1/±10 ms,
  ×2/÷2, Linear/Dynamic, clique na mini waveform para o downbeat e — desde a
  **v0.7.13** — snap ao envelope do áudio pelos botões `Ataque` e `Pico`
  (medido: a grade ficava 12,4 ms antes dos picos; o snap corrige o sistemático
  pela mediana das diferenças). **Limitação:** o envelope persistido é de nível
  1024 (23,2 ms por ponto a 44,1 kHz), pelo que o snap alinha o sistemático e
  **não** o milímetro — para isso é preciso um nível mais fino ou o áudio, e o
  ajuste fino continua a ser da mão (±1 ms).
- [x] **Testes automatizados** — suíte com Catch2 v3.5.2 (`tests/`):
  `test_song.cpp`, `test_deckplayer.cpp`, `test_crossfader.cpp`,
  `test_waveform.cpp`, `test_bpm_detector.cpp` e `test_deckheader.cpp`.
  Ponto de entrada em `tests/main.cpp` que inicializa
  o JUCE dentro de `main()`. Ativado por padrão via
  `DJDECK_ENABLE_TESTS`.
- [ ] **Digital Vinyl System (DVS)** — ver [Alternativas avaliadas](#alternativas-avaliadas-para-dvs--vinyl-control).
  Bloqueado por depender de timecode.

---

## Mixer

- [x] **Filtro (controle de UI)** — knob bipolar `FILTER` por canal no mixer, ligado a `DeckPlayer::setFilterAmount`. O estágio passa-baixa/passa-alta existia no motor desde a auditoria (achado A3) e agora está exposto na UI (mock 10).
- [x] **Equalizador de 3 bandas** (low / mid / high).
- [x] **Controle de crossfade** entre os decks.
- [x] **Gain por player** — o ganho já existe por deck (slider de 0.0 a 1.0); o balanceamento de crossfade entre eles está implementado via `MixerComponent`.

---

## Display do playhead

- [x] Atualizar a posição da faixa — o playhead já se move em tempo real
      (timer de ~30 fps no `DeckComponent`).
- [x] **Sincronização visual das waveforms com o áudio audível** — VU e waveforms
  derivam da mesma posição audível; `getAudiblePositionInSeconds()` no deck.
- [x] **Feedback visual de amplitude ou “power spectrum”** — **descartado**
  (2026-12-03, pelo utilizador): não é uso comum em software de DJ. O VU meter
  por canal já dá o nível de que o DJ precisa.

---

## Área de “Playlist”

- [x] **Arrastar “track” para o player** — implementado na v0.1.0 com
      drag-and-drop nativo do JUCE e payload tipado. O `PlaylistDragPayload`
      agora transporta `bpm`, `title`, `artist` e `key` além do `file`, de modo que o
      BPM detectado e a key musical apareçam no cabeçalho do deck e no centro do jog wheel após
      o drop.
- [x] **Biblioteca para metadados** → **TagLib** (decidido).
      TagLib v2.3.2 integrado via `FetchContent`, com build estático e o
      mesmo runtime `/MT` do app. Le e escreve tags ID3 (MP3), Vorbis
      Comments (OGG/FLAC/Opus), MP4 (M4A) e APE.
- [x] **Persistir a biblioteca** — gravada em SQLite em
      `%APPDATA%/djdeck/library.sqlite`, com tabelas `tracks`,
      `analysis_results`, `beat_grids` e `waveform_levels`. O `library.xml`
      legado do próprio djdeck é migrado uma vez, sem apagar o original
      (renomeado para `.migrated`). Faixas cujo arquivo não existe mais são
      ignoradas na carga. Banco padrão local, sem criptografia.

#### Como os projetos de referência persistem

Comparação com `TheAudioProgrammer/juceDjApp` e `dubstep-warrior/DJDecks`
(ambos JUCE C++), verificados no código:

| | juceDjApp | DJDecks | djdeck |
|---|---|---|---|
| Formato | XML (`XmlElement`) | XML (`ValueTree` → `writeToStream`) | SQLite (tabelas normalizadas) |
| Local | `~/Music/TAP DJ App/Playlist.xml` | caminho **hardcoded** `C:/Otodecks/...` | `%APPDATA%/djdeck/library.sqlite` |
| Grava quando | ao adicionar faixa | só no destructor | ao adicionar **e** no destructor |
| Metadados | TagLib (`TagReader`) | — | TagLib (`TagLibReader`) |
| Estrutura | `TABLE_DATA` → `HEADERS`/`COLUMN` + `LIBRARY`/`AUDIOFILE` | `ValueTree("main")` → pastas → faixas | `djdeckLibrary` → `track` |

Lições aplicadas (a comparação acima registra o estado histórico dos projetos de referência):
1. **Gravar ao adicionar, não só no destructor** — o DJDecks perde a lista
   montada se o app cair; o djdeck grava nos dois momentos.
2. **Banco próprio para dados derivados** — o SQLite permite gravar análise,
   grade e picos atomicamente, o que XML não oferece.
3. **Migração do próprio `library.xml`**, nunca de biblioteca de software de DJ externo.

O `juce::ValueTree` do DJDecks é uma abstração de árvore mais elegante que o
`XmlElement` cru. Fica como melhoria futura se a biblioteca ganhar playlists
e folders aninhados.

- [x] **Listar metadados na playlist** — colunas de título / artista, álbum,
      gênero, rating (5 estrelas), duração, **BPM** e **Tonalidade**. O BPM tem
      duas casas e desconhecido mostra `--.--`; a tonalidade mostra o Camelot.
      A linha anterior dizia que BPM e key "ainda não possuem colunas próprias" —
      estava desactualizada: as colunas existem (`bpmColumn` = 4,
      `tonalityColumn` = 6) e a afirmação só se manteve porque nenhuma release a
      confrontou. Corrigida na varredura da v0.9.0.
- [x] **Caminhos Unicode no Windows** — o `FileStream` do próprio TagLib
      usa `fopen(const char*)`, que depende da codepage ANSI. O djdeck usa um
      adaptador (`TagLibFileStream`) que abre por caminho largo (`_wfopen`).
      **Validado na v0.7.10** com `tests/test_unicode_paths.cpp`: uma faixa
      real num directório e num ficheiro acentuados (e com caracteres fora do
      Latin-1), lida, reescrita e relida — e o caminho a ir e vir do SQLite
      sem mojibake. A guarda de UTF-8 passou a varrer também `tests/`, o que
      apanhou um nome de ficheiro temporário que nascia em mojibake.
- [ ] **Segunda saída de áudio (PFL/fone)** — ausente (§7 do relatório de
  auditoria; não há entrada na interface).
- [ ] **Reordenar faixas dentro de uma playlist** — a ordem vem da `position`
  de `playlist_tracks` (ordem de importação) e a tabela reordena a vista por
  colunas. Mover uma faixa para cima/baixo **na ordem persistida** ficou fora
  da v0.9.0: a decisão do utilizador foi tratá-la como arranjo de vista, pelo
  que nada é gravado no banco. Sem API nem UI, uma ordem feita à mão não
  sobrevive a uma reabertura.
- [ ] **Campo de busca na biblioteca** — não existe `TextEditor` no bloco de
  faixas; o Mixxx e o rekordbox filtram a cada tecla. Nada foi feito na v0.9.0.
- [ ] **Interpolar os tempos de batida a precisão sub-frame** — o limite actual
  da fase: os marcadores vêm da rede Beat This a 50 fps (20 ms), e a fracção
  medida não é melhor do que uma rede. O servo de fase ficou com a banda morta
  acima desse piso (20 ms), o que limpa o ajuste contínuo, mas fechar o limite
  exigiria estimar os tempos a precisão sub-frame na análise — e obrigaria a
  reanalisar a biblioteca (bump do analisador).
- [ ] **Hot cue persistente** — os pads já guardam a posição em memória;
      gravar no arquivo depende de definir em qual tag (o Rekordbox usa o
      banco `ANLZ`, não tags de texto). Escopo de hardware fixado a 2026-12-29:
      **A–H por deck (8)** — o DDJ-400 só tem 8 pads por deck; A–P é só
      software. Ver [references/ddj-400-capability-envelope.md](references/ddj-400-capability-envelope.md) §6.
- [x] **Detecção de BPM por áudio** — detector próprio em JUCE (`Source/BpmDetector.h/.cpp`):
  envelope de onsets por fluxo espectral + autocorrelação (60–200 BPM), com
  fallback tag → áudio → placeholder `--.--`, usado também quando o modelo ML
  não está disponível (`bpm_source=fallback_dsp`).
- [x] **BPM e grade detectados carregados nos decks** — `Task 9`: o deck
  restaura BPM e grade persistidos ao carregar uma faixa.
- [x] **Editor de grade Linear/Dynamic** — `Task 10`: nudge, ×2/÷2, troca de
  modo e clique na mini waveform; mutar → persistir → publicar.
- [x] **A grade encaixa com SYNC ligado** — `v0.9.0`: a grande waveform desenha
  no tempo que se OUVE (a taxa do motor multiplica a janela de ficheiro), e a
  onda e a grade partilham o eixo. Duas grades coincidem se e só se os BPMs
  efectivos coincidirem, que é o que o sync escreve — sem seek nem offset.
- [x] **CRUD completo de playlists** — `v0.9.0`: criar/renomear/excluir pasta e
  playlist, **mover** uma playlist entre pastas, adicionar faixas por arrasto ou
  menu, e **remover** uma faixa de uma playlist escolhida a partir de qualquer
  vista (na vista "Biblioteca" a remoção não existia).
- [x] **Tabela Camelot canônica** — `Task 11`: uma única roda Harmonia compartilhada.

---

## Análise offline (implementada)

**Entregas da v0.6.0 (v0.6.1 corrige a apresentação; v0.6.2 abre o painel de grade):**

- [x] Pipeline de uma decodificação com fallback DSP (Task 7)
- [x] Detecção de tonalidade offline via KeyNet/ONNX (Task 7b)
- [x] `AnalysisService` e persistência transacional (Task 8)
- [x] Verificação final, documentação e artefato Release (Task 12)

O fluxo roda em `AnalysisService` (uma worker, conexão SQLite própria) e
publica o resultado na message thread. A faixa é decodificada **uma vez por
job**, em blocos sequenciais — nunca carregada inteira em memória. O cache
evita re-inferência de análise válida após reabrir o app.

**Entregues da v0.7.14 (o escravo não deriva do mestre):**

- [x] **O slider de pitch do escravo fica morto enquanto o sync manda no
      tempo** — o timer re-activava-o 30 vezes por segundo sem perguntar quem
      era o dono (`DeckSyncController::pitchOwnedByUser`).
- [x] **A razão é re-derivada, não escrita uma vez** — a compensação do trim
      deixou de ser uma fotografia (`DeckSyncController::needsRatioUpdate`); o
      invariante "o tempo efetivo do escravo é o do mestre, com qualquer trim"
      fica num teste.
- [x] **O pitch do jog aplica-se uma vez** (o caminho antigo punha o trim *e*
      a base: +1% no jog tocava a +2,01%).
- [x] **O servo de fase contínuo** (o `calcSyncAdjustment` do Mixxx):
      `DeckSyncController::phaseServoFactor`, com a correcção por razão
      limitada à **fração de batida** (banda morta de 1%, ganho 0,7, passo
      máximo 2%, tecto 0,95–1,05). Recupera a fase depois de um seek — ou de
      um salto pedido pelo utilizador — sem salto audível, e volta a 1.0
      sozinho. Busca exercitada com `grep -rn "phaseServoFactor" tests/` e
      prova de convergência por simulação a 60 Hz (não oscila).
      ENTREGUE na branch `feature/sync-local-phase` (commits `fa16ee8`,
      `698dc39`, `cc49258`), pendente de release: o servo só actua com os dois
      decks a tocar (§5.5) e o seek único continua a ser o que ALINHA.

**Entregues da v0.8.0 (o CQT certo, o beat jump sobre a grade e o watchdog):**

- [x] **O CQT do detector de tom passa a ser o do upstream** — o modelo
      (`openkeyscan3.onnx`) foi treinado sobre `librosa.cqt(sr=44100,
      hop_length=8820, n_bins=105, bins_per_octave=24, fmin=65)` com
      `log1p`, e o C++ fazia uma FFT fixa com a magnitude **interpolada**
      na frequência central do bin. Medido contra o `librosa.cqt` 1.0.1:
      correlação dos espectros log **0,278** e escala média **37× maior**.
      Agora é uma base de wavelets de comprimento **variável** (um por bin,
      norma L1, `N = 32768`), verificada a **0,99997** — no modelo,
      `max |logits|` 0,057 e o top-5 idêntico.
- [x] **O analisador de tom reamostra a taxa nativa** — era inicializado a
      44,1 kHz *fixo* e o reamostrador nunca arrancava, pelo que uma faixa
      a 48 kHz era analisada como se fosse a 44,1 kHz: **+1,47 semitons**.
      Em silêncio isso custava 2,5 s de trabalho inútil.
- [x] **A compactação do buffer já não destrói dados** —
      `AudioBuffer::setSize(..., keepExistingContent=false)` realoca sem
      copiar; no frontend do Beat This os frames de mel divergiam até 7,68.
- [x] **O beat jump segue a grade** (`BeatGrid::jumpTarget`) e usa
      `setAudiblePosition` — o BPM nominal não diz onde estão as batidas
      numa grade dinâmica, e o salto usava o *read head*.
- [x] **O watchdog de fase** (`MainComponent::timerCallback`): desvio em
      **batidas**, banda morta de ¼ de batida, salto único limitado a meia
      batida, destino **não** quantizado.
- [x] **"Verificar novamente" reexecuta o detector** (`AnalysisService::submit`
      com `force`) e o versionador do analisador passou a 3 — as faixas já
      analisadas são reanalisadas e o tom guardado é substituído.

**Entregues da v0.7.13 (fase pelo primeiro pico + snap da grade):**

- [x] **A fase do SYNC deixa de se medir pelas posições cruas** — mede-se
      pelos marcadores da SUA grade (`BeatGrid::beatPhaseAt` +
      `DeckSyncController::alignPhaseByBeatFraction`): o beat anterior e o
      seguinte à posição audível, com o período LOCAL, nunca o do mestre. Em
      17 faixas reais a âncora ia de 0,045 s a 4,5 s e só 1 estava em 0. Com
      BPMs nativos diferentes (130/126) a fase errava 16 ms e o erro CRESCIA
      com a posição — a grade do escravo nunca batia com a do mestre.
- [x] **Snap da grade ao envelope** — `snapGridToEnvelope` (mediana das
      diferenças) + `buildEnvelopeFromPeaks` (o envelope derivado dos pares
      min/max do "jatm") + os botões `Ataque`/`Pico` no editor de grade.
- [x] Versão 0.7.13 / `versionNumber = 713` em `CMakeLists.txt` e `Source/Main.cpp`.

**Entregues da v0.7.12 (correcção do SYNC contínuo):**

- [x] **O BPM do escravo é o do mestre** — a invariant pedida pelo utilizador
  ("deveria apenas setar o mesmo número de BPM"), com teste que a fixa.
- [x] **A razão aplica-se por evento** — só quando o BPM do mestre ou do escravo
  muda; o motor deixa de levar uma escrita 30 vezes por segundo.
- [x] **A fase alinha-se com um seek único** — `phaseAlignedPosition` +
  `setAudiblePosition` (que compensa a latência do motor), no clique do SYNC, e
  só com os dois a tocar. (A função foi substituída pelo contrato dos
  marcadores em `feature/sync-local-phase`; a nota acima descreve a entrega.)
- [x] **Removida a correcção de fase por deriva** (`phaseCorrectionRatio`): verde
  nos testes, zero chamadores em produção e matematicamente incapaz de fechar um
  erro de posição.
- [x] Versão 0.7.12 / `versionNumber = 712` em `CMakeLists.txt` e `Source/Main.cpp`.

**Entregues da v0.7.11 (SYNC contínuo + alinhamento de fase):**

- [x] **Um caminho só** — o botão SYNC do cabeçalho passou a usar a máquina de
  estado do MASTER (`DeckMasterState::setSyncFollower`), em vez do *one-shot*
  de ±16% em silêncio (e sem key lock) que a v0.7.8 dizia ter substituído.
- [x] **Contínuo** — o `timerCallback()` (30 Hz) repete o que o clique faz:
  o escravo segue o mestre quando ele muda de faixa, sem novo clique.
- [x] **Fase por deriva** — `DeckSyncController::phaseCorrectionRatio` (puro,
  testado): banda morta de 10 ms, saturação em ±2%, catch-up em 8 batidas.
  O desalinhamento é fechado por uma velocidade relativa somada à razão, não
  por um salto do transporte.
- [x] **O SYNC manda no tempo** — com o sync ligado, o trim do escravo é
  compensado na base; o slider de pitch fica desactivado enquanto o sync manda
  (e o LookAndFeel diminui-o — antes só os botões eram diminuídos).
- [x] **Sem tranco ao desligar** — `DeckPlayer::freezeAudibleSpeedIntoBase()`
  congela o tempo audível na base; o trim continua onde o utilizador o deixou.
- [x] Versão 0.7.11 / `versionNumber = 711` em `CMakeLists.txt` e `Source/Main.cpp`.

**Entregues da v0.7.10 (validação dos caminhos Unicode):**

- [x] **Teste do caminho Unicode** — `tests/test_unicode_paths.cpp`: uma faixa
      real (WAV de 1 s) num directório e num ficheiro acentuados, com
      caracteres fora do Latin-1 (`Ç`, `ü`, `Á`, `日本`). Cobre a leitura, a
      reescrita das tags no mesmo caminho e a ida e volta pelo SQLite.
- [x] **O `TagLibReader` passa a ter cobertura** — era o único componente sem
      um teste sequer; o caminho largo (`_wfopen`) do `TagLibFileStream` fica
      agora exercitado a sério.
- [x] **A guarda de UTF-8 varre também `tests/`** — antes só varria `Source/`.
      Um literal cru com acentos num teste nasce em mojibake (o MSVC lê na
      codepage do sistema): num valor esperado, fabrica um bug que não existe;
      num valor lido de um ficheiro, masca um bug que existe.
- [x] **Diagnóstico da guarda** — a falha passou a dizer *qual* ficheiro e
      *qual* literal (o `INFO` dentro do `for` fechava o escopo antes do
      `CHECK`), e a distinguish *nome* de caso de teste de *valor*.
- [x] **Um bug real apanhado pela guarda estendida** —
      `tests/test_hotfix.cpp` criava `djdeck_hotfix_a2_estéreo.wav`; em disco
      o ficheiro chamava-se `djdeck_hotfix_a2_estÃ©reo.wav`.
- [x] Versão 0.7.10 / `versionNumber = 710` em `CMakeLists.txt` e `Source/Main.cpp`.

**Entregues da v0.7.9 (botão do Key Lock e correcções da troca de motor):**

- [x] **Botão do Key Lock** — `Source/KeyLockButton.{h,cpp}`, o cadeado ao lado do
  slider de pitch (como no Serato): cinzento → cor de destaque, sem moldura.
  Geometria nos nós `keyLock1`/`keyLock2` do Figma → `layout.json` → codegen.
- [x] **Tranco ao desligar o Key Lock** — o transporte passa a andar pelo que a
  latência do motor mudou (medido: salto de 0,1096 → 0,0078; a posição audível
  fica idêntica).
- [x] **Tranco ao ligar o Key Lock** — o shift desconta o **pré-roll** do motor,
  que cancela a latência dele (medido: deslocamento 0,000 s com a sonda do
  impulso).
- [x] **Latência do motor convertida pela taxa do dispositivo** — não pela do
  ficheiro (medido: 13,4 ms de playhead errado quando as duas diferiam).
- [x] **Pré-roll pendente** — o playhead já não recua ~150 ms durante um frame
  quando o key lock arranca.
- [x] Versão 0.7.9 / `versionNumber = 709` em `CMakeLists.txt` e `Source/Main.cpp`.

**Correções da v0.7.8 (primeiro incremento de funcionalidade — Key Lock):**

- [x] Motor de time-stretch (`Source/TimeStretchAudioSource.{h,cpp}`) sobre o Signalsmith Stretch 1.4.0
- [x] Modo Key Lock no `DeckPlayer` (`SpeedMode`), com latência dependente da taxa compensada na posição audível
- [x] `DeckSyncController` — matemática pura de BPM Match e alinhamento de fase
- [x] SYNC/MASTER funcionais: o escravo segue o mestre em key lock, sem o truncamento silencioso a ±16%
- [x] O slider de pitch passa a trim relativo; o BPM efectivo passa a vir do player
- [x] Versão 0.7.8 / `versionNumber = 708` em `CMakeLists.txt` e `Source/Main.cpp`

**Correções da v0.7.7 (sétimo bloco de hotfixes da auditoria):**

- [x] D5 — os dois caminhos de "detetar BPM ao carregar" (`BpmDetector::detectAsync` e `DeckPlayer::detectBpm`) estavam mortos e a documentação dizia duas coisas opostas: removidos, com o comentário contraditório de `loadFile`. O comportamento real (banco/tag + análise explícita) fica fixado por testes novos.
- [x] M15 (final) — os 10 `.cpp` do produto que faltavam entram no target de testes (`Main.cpp` fica fora: colide com o `main()` do Catch2). Todos os 41 fontes do produto agora compilam lá.
- [x] Versão 0.7.7 / `versionNumber = 707` em `CMakeLists.txt` e `Source/Main.cpp`

**Correções da v0.7.6 (sexto bloco de hotfixes da auditoria):**

- [x] D1 — o VU mede **pico** (não RMS): código, header e guia de layout corrigidos, semântica fixada por teste
- [x] D2 — `BpmDetector::detectAsync()` estimava na message thread (bloqueava a UI): passa a estimar em thread de fundo
- [x] D3 — os 19 avisos de compilação pré-existentes eliminados (zero avisos em Debug e Release), incluindo o `replace` ignorado em `insert()` e o `_wfopen` deprecado
- [x] Versão 0.7.6 / `versionNumber = 706` em `CMakeLists.txt` e `Source/Main.cpp`

**Correções da v0.7.5 (quinto bloco de hotfixes da auditoria):**

- [x] M14 — `djdeck_layout_codegen()` corre depois de os targets existirem: o target de testes compila sempre contra o `LayoutConfig.hpp` atual
- [x] M17 — `tests/test_*.cpp` entram na suíte por glob: um teste novo não pode ficar de fora sem aviso
- [x] H1 — o docstring de `verify_keynet_parity.py` descreve o gate real (paridade de implementação, não rótulo absoluto)
- [x] H2 — pins versionados (`tools/requirements-keynet.txt`, `tools/requirements-beat_this.txt`), manifestos derivados do ambiente e gate `tools/verify_toolchain_contract.py`
- [x] Versão 0.7.5 / `versionNumber = 705` em `CMakeLists.txt` e `Source/Main.cpp`

**Correções da v0.7.4 (quarto bloco de hotfixes da auditoria):**

- [x] M4 — a falha de abertura do banco da GUI deixa de ser silenciosa: aviso ao utilizador (`LibraryOpenReport`)
- [x] M7 — a análise sem grade volta a ser persistida (bind de blobo vazio ligava NULL e revertia a transação inteira)
- [x] M9 — os `catch (...)` do `PlaylistComponent` deixam de engolir exceções sem registo
- [x] M10 — o README declara apenas Windows x64/MSVC; as instruções de Linux/macOS foram removidas
- [x] Versão 0.7.4 / `versionNumber = 704` em `CMakeLists.txt` e `Source/Main.cpp`

**Correções da v0.7.3 (terceiro bloco de hotfixes da auditoria):**

- [x] M1 — botão **MASTER** ligado: define qual deck é o master; o escravo segue o tempo do master
- [x] M2 — botão **CUE** ligado: o clique chega ao `DeckPlayer` (`setCue`) e o estado é refletido na UI
- [x] M3 — `AnalysisService` recusa submissões quando a base de dados não abre
- [x] M5 — a biblioteca mostra o BPM e a tonalidade **analisados**; a tag do ficheiro deixa de ser sobrescrita
- [x] M6 — a faixa importada aparece na tabela (o mapa de linhas visíveis era reconstruído)
- [x] M8 — ordenar por uma coluna passa a ordenar a tabela
- [x] M11 — warnings C4458/C4244 eliminados no build Release
- [x] M13 — o ganho é publicado num atómico e aplicado na thread de áudio (sem corrida de dados)
- [x] M15 (parcial) — `PlaylistComponent` e `ChannelStripComponent` passam a ter testes de regressão

**Correções da v0.7.2 (hotfixes da auditoria de 2026-11-30):**

- [x] A4 — flag de cancelamento passada por referência e lida a cada bloco do pipeline
- [x] A5 — `hasReusableAnalysis()` consultada antes da análise; chave com SHA-256 e `model_id`
- [x] M12 — `setGainsCallback()` publica 0,707/0,707 ao registrar o callback
- [x] M16 — WAV sintético substitui o SKIP ambiental; `DJDECK_TEST_FORCE_SYNTHETIC=1` força o fallback
- [x] A3 — documentação corrigida: o estágio LP/HP existe no motor, mas não tem knob na UI
- [x] Versão 0.7.2 / `versionNumber = 702` em `CMakeLists.txt` e `Source/Main.cpp`

**Correções da v0.7.1 (hotfixes da auditoria de 2026-11-30):**

- [x] A1 — `replaceTracks(allowRemovals)` só executa o `DELETE` quando a leitura inicial da biblioteca completou; `loadTracks(out)` reporta a falha explicitamente
- [x] A2 — conjunto de `IIRFilter` por canal no `DeckPlayer` (`eqFilters[2]`): o canal direito não herda o estado `v1/v2` do esquerdo
- [x] A3 — divergência de documentação resolvida: o estágio LP/HP do motor é mantido (com reset do filtro inativo ao trocar de modo) e agora está exposto na UI via knob bipolar `FILTER` por canal (v0.10.0).
- [x] A6 — o `POST_BUILD` de `djdeck_tests` está dentro de `if(DJDECK_ENABLE_TESTS)`; configurar e compilar com testes desligados funciona
- [x] Testes de regressão em `tests/test_hotfix.cpp` (4 casos)
- [x] Versão 0.7.1 / `versionNumber = 701` em `CMakeLists.txt` e `Source/Main.cpp`
- [x] Todos os achados da auditoria de 2026-11-30 foram fechados — v0.7.2 (A3–A5, M12, M16), v0.7.3 (M1–M3, M5, M6, M8, M11, M13), v0.7.4 (M4, M7, M9, M10), v0.7.5 (M14, M17, H1, H2), v0.7.6 (D1–D4), v0.7.7 (D5, M15). Ver `D:\Documentos\MAIN\05_WORK\Projetos\Projetos_REA\rekordbox\auditoria-2026-11-30.md`, secções 12–18.
  O estado depois da v0.7.8 (primeiro incremento de funcionalidade: Key Lock e SYNC)
  está na secção 19 do relatório — que também corrige duas linhas erradas da secção 7.

**Entregues da v0.7.0 (navegação da biblioteca):**

- [x] Árvore com `Biblioteca` / `Playlists` / `Explorer` e nós inertes em Devices/Histories/Recordings
- [x] Schema SQLite v3 (`playlist_folders`, `playlists`, `playlist_tracks`) com migração transacional
- [x] CRUD virtual de pastas e playlists, com guarda de ciclo no reparenting
- [x] Quatro modos de visão da tabela (`all`, `playlist`, `playlistFolderUnion`, `path`)
- [x] Arraste de **todas** as faixas selecionadas para uma playlist e menu de contexto na linha
- [x] Versão 0.7.0 / `versionNumber = 700` em `CMakeLists.txt` e `Source/Main.cpp`

**Correções da v0.6.4:**

- [x] Retângulo vermelho do jog centralizado na calha preta (raio 39), sem invadir o anel azul
- [x] Grade de beats removida da mini waveform — fica apenas na big waveform
- [x] Botão GRID reposicionado à esquerda do MASTER, sem sobrepor SYNC/MASTER
- [x] Botão X no painel da grade para fechar o overlay e desmarcar o GRID
- [x] Versão 0.6.4 / `versionNumber = 604` em `CMakeLists.txt` e `Source/Main.cpp`

**Correções da v0.6.3:**

- [x] Slider de posição no rodapé de cada deck (seek com compensação de latência; sem STOP nem setas << / >> por decisão do usuário)
- [x] `BeatJumpComponent` e `HotCuePadsComponent` adicionados à árvore do deck, com bounds espelhados dentro de cada deck
- [x] Jog wheel redesenhado: anel branco gira com a batida, retângulo vermelho marca o tempo da faixa, anel azul permanece fechado e parado
- [x] Rótulos acentuados da UI corrigidos (`TÃtulo` / `Ã□bum`) com `juce::String::fromUTF8(u8"...")` e teste de regressão varrendo `Source/`

**Correção da v0.6.2:**

- [x] Painel de edição da grade abre ao clicar GRID (overlay oculto recebia bounds apenas quando visível)

**Correções de apresentação da v0.6.1:**

- [x] Grade de beats reapassada no arraste playlist → deck (antes sumia)
- [x] Drop de arquivo do Explorer passa a resolver grade e picos no banco
- [x] Tom do deck em notação Camelot
- [x] BPM efetivo no jog acompanha o pitch
- [x] SYNC casa o tempo dos decks (tempo, não fase)

**Limitações conhecidas / adiadas:**

- **Sincronização dinâmica entre decks fica adiada.** Esta fase entrega
  dados, persistência e visualização (mini + big waveform); o motor deve
  consumir a grade em uma fase separada para evitar saltos audíveis.
- **Beat This! não é classificador de BPM.** O BPM derivado dos beats pode
  ter ambiguidade de oitava; o resultado guarda confiança e candidatos.
- **Licença dos dados de treino.** Código/pesos MIT, mas avaliar os dados de
  treino antes de distribuição comercial.
- **Mamdóm e Spleeter foram descartados** (pesos CC BY-NC-SA / custo de stems).
- Artefato maior por causa do ONNX Runtime CPU; empacotar modelo e DLL com
  hashes e avaliar build estático para remover a DLL.

---

## Fora do escopo

- Timecode / vinyl control (decisão explícita — ver acima). O hardware confirma: o DDJ-400
  não tem entrada de timecode e o rekordbox 7 não o lista em DVS.
- Controlo hardware de 4 decks, RMX/Color FX, STEMS, vídeo/lighting, cloud/sync/assinaturas —
  sem caminho no DDJ-400 (única controladora do projeto) ou fora do modelo local-only.
  Fundamentação completa em
  [references/ddj-400-capability-envelope.md](references/ddj-400-capability-envelope.md).

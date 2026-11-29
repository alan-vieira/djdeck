# djdeck — Key Lock (Master Tempo) + Sincronizacao entre Decks: Plano de Implementacao

> **Para agentes executores:** SUB-SKILL OBRIGATORIA: usar `superpowers:subagent-driven-development`
> (recomendado) ou `superpowers:executing-plans` para executar este plano tarefa por tarefa.
> Os passos usam checkbox (`- [ ]`) para acompanhamento.

**Goal:** Entregar, em etapas independentes e verificaveis, (1) o motor de Key Lock
(tempo alterado com pitch preservado) usando Signalsmith Stretch, e (2) a
sincronizacao de BPM e de fase entre o Deck 1 e o Deck 2, com os botoes SYNC e
MASTER ja existentes no `DeckHeaderComponent`.

**Architecture:** O `DeckPlayer` hoje tem a cadeia
`readerSource -> transportSource -> resampleSource -> EQ/filtro`. O Key Lock e
implementado como uma **fonte de audio alternativa** (`TimeStretchAudioSource`)
que substitui o `ResamplingAudioSource` quando o modo Key Lock esta ativo, de
modo que o sinal nunca passa por dois estagios de alteracao de velocidade. A
sincronizacao vive em uma classe pura de matematica (`DeckSyncController`),
sem dependencia de audio ou GUI, e e orquestrada pelo `MainComponent`, que e o
único lugar que enxerga os dois decks. Cada etapa produz software que compila,
passa nos testes e pode ser revertida isoladamente.

**Tech Stack:** C++17, JUCE 9.0.5, Signalsmith Stretch 1.4.0 (MIT, header-only
+ Signalsmith Linear 0.6.4 via CMake), Catch2 v3.5.2, CMake/FetchContent,
Windows x64/MSVC `/MT`.

**Spec:** este documento. O plano de analise offline (Beat This! + SQLite +
grade Linear/Dynamic) vive em
`.hermes/plans/2026-11-21_143343-offline-ml-beat-grid-sqlite.md` e e
**pre-requisito apenas da Etapa 6** (fase dinamica de beat sync).

---

## Contexto verificado (estado atual do repositorio `main` @ `9e5fed6`)

Fatos levantados no codigo real, nao em snippets de IA:

| Fato | Evidencia |
|---|---|
| `DeckPlayer` herda `juce::AudioSource` e hoje faz `resampleSource.getNextAudioBlock(bufferToFill)` | `Source/DeckPlayer.cpp:33-40` |
| A velocidade hoje e **resampling com pitch variando** (`ResamplingAudioSource::setResamplingRatio`), nao time-stretch | `Source/DeckPlayer.cpp:265-271`, `Source/DeckPlayer.h:126` |
| `setSpeed` ja e thread-safe (`SpinLock` dentro do JUCE) e o slider de pitch mapeia `1.0 + pct/100`, com faixa **+-16%** | `Source/DeckPlayer.cpp:265-271`, `Source/DeckComponent.cpp:37`, `Source/DeckComponent.cpp:275-289` |
| O `JogWheelComponent` tem `setPitchPercent()` e `getEffectiveBpm()` (BPM x velocidade), e **hoje já é chamado**: `DeckComponent::sliderValueChanged()` chama `jogWheel.setPitchPercent()` quando o slider de pitch move (corrigido na v0.6.1). O jog também recebe `setPlayhead(relative, seconds)` para girar o anel externo pela batida | `Source/JogWheelComponent.h`, `Source/JogWheelComponent.cpp`, `Source/DeckComponent.cpp` (handler do slider e `applyPlayheadPosition`) |
| Os botoes **SYNC** e **MASTER** ja existem no cabecalho, com `onSyncToggled` / `onMasterToggled`, mas **ninguem** os conecta | `Source/DeckHeaderComponent.h:48-54`, `Source/DeckHeaderComponent.cpp:70-82` |
| O `MainComponent` e o unico que enxerga os dois decks e ja centraliza callbacks (`onTrackLoaded`, `onSongSelected`) | `Source/MainComponent.h`, `Source/MainComponent.cpp:43-80` |
| A posicao atual do deck vem de `transportSource.getCurrentPosition()`, que e o **read head** do transporte (segundos de arquivo) — **adiantado** em relacao ao audio audivel | `Source/DeckPlayer.cpp:292-294`, `juce_AudioTransportSource.cpp:153-159` |
| A grade de beats hoje e apenas um `struct BeatMarker` desenhado na waveform; o modelo canonico `BeatGrid` (em **milissegundos**, `int64`) ja esta especificado no plano offline | `Source/BigWaveformComponent.h:27-32`, plano offline Task 2 (`Source/BeatGrid.h`) |
| O plano de Key Lock **nao cria** um segundo modelo de grade: o `DeckSyncController` trabalha sobre uma *vista* transitoria em segundos, convertida do `BeatGrid` canonico na fronteira | Etapa 4 e Etapa 6 deste plano |
| Nao existe `juce::PhaseVocoder` no JUCE 9 (grep em todo `modules/` = 0 hits) | `Builds/_deps/juce-src/modules` |
| `juce::LinearSmoothedValue` existe no JUCE 9, mas o metodo correto e `setTargetValue`/`getNextValue` (`setValue` esta depreciado) | `juce_SmoothedValue.h:287-325` |
| `juce::Atomic<float>` existe; `juce::Atomic<double>` **nao** e garantido lock-free e falha no `static_assert` do JUCE 9 em 64-bit -> usar `std::atomic<double>` | `juce_Atomic.h:66-72` |
| O `CMakeLists.txt` usa `file(GLOB_RECURSE ... CONFIGURE_DEPENDS)` para `Source/`, mas **lista arquivos explicitamente** no target `djdeck_tests` | `CMakeLists.txt:107-115`, `CMakeLists.txt:214-216` |

### Semantica real do Signalsmith Stretch 1.4.0 (lida do header oficial)

- Classe: `signalsmith::stretch::SignalsmithStretch<float>`.
- `presetDefault(int nChannels, Sample sampleRate, bool splitComputation=false)`
  -> bloco de 120 ms, hop de 30 ms; `splitComputation=true` espalha o custo do
  FFT ao longo do bloco e adiciona **1 intervalo de latencia de saida**.
- `process(inputs, inputSamples, outputs, outputSamples)` produz exatamente
  `outputSamples` por canal. A taxa de reproducao (a velocidade do audio) e
  **`inputSamples / outputSamples`** — confirmado no header oficial (`exact()`:
  `playbackRate = inputSamples / outputSamples`) e **verificado empiricamente**
  (medicao real, ver bloco abaixo): para tocar 1.16x com pitch preservado,
  entregue `116` amostras de entrada e peca `100` de saida.
- Como os tamanhos sao inteiros, o erro de arredondamento precisa ser
  acumulado entre chamadas para a media da taxa se manter correta.
- `inputLatency()` / `outputLatency()`: a entrada deve ser entregue
  `inputLatency()` amostras **a frente** e a saida sai `outputLatency()` atras.
  Valores medidos em 44100 Hz com `presetDefault(2, 44100, split)`:
  `split=true` -> `inputLatency = 2646` (60 ms), `outputLatency = 3969` (90 ms,
  = 60 ms + 1 intervalo de 30 ms do `splitComputation`);
  `split=false` -> `inputLatency = 2646`, `outputLatency = 2646` (60 ms).
- **A latencia total DEPENDE da taxa de reproducao** — este e o ponto mais
  importante e o mais facil de errar. Medido (ver tabela abaixo):
  `latencia_no_dominio_do_arquivo = inputLatency + taxa * outputLatency`,
  onde `taxa = playbackRate = inputSamples / outputSamples`.
  A razao: `outputLatency` e contado em samples de **saida**, e para
  converter para o dominio do **arquivo** (onde a posicao do deck e
  medida) multiplica-se pela taxa.
- `reset()` limpa o estado; `seek()` / `outputSeek()` realinham apos um seek;
  `flush()` drena o fim da faixa e **reseta** o estado.
- Buffers de entrada e saida **nao podem ser o mesmo** ponteiro.
- **Equivalencia com o JUCE (importante):** o `ResamplingAudioSource` do JUCE
  usa a mesma convencao de "samples de entrada por sample de saida"
  (`setResamplingRatio(samplesInPerOutputSample)`: "higher values will speed
  it up"). Portanto `setResamplingRatio(1.16)` e `playbackRate = 1.16` tem o
  **mesmo significado** nos dois motores: 16% mais rapido. A unica diferenca
  e o pitch (no vinyl ele sobe 16%; no Key Lock fica intacto). Isso permite
  reutilizar o mesmo valor de `setSpeed()` nos dois modos, sem inversao de
  sinal — a classe de bug mais comum nesta integracao.
- `flush(outputs, outputSamples, playbackRate=0)` drena o resto e **reseta** o
  estado da phase-vocoder — so use no fim da faixa, nunca durante a
  reproducao.
- `seek(inputs, inputSamples, playbackRateHint)` move a posicao de entrada e
  pre-calcula a saida; `outputSeek(inputs, inputLength)` faz o reset +
  seek combinado (e e o caminho correto logo apos um seek do transporte).

### Verificacao empirica da semantica (feita em 2026-11-21)

Um probe compilado contra o header oficial `signalsmith-stretch.h` (tag
`1.4.0`), usando `exact()` com um tom senoidal de 440 Hz a 44100 Hz e
medindo a frequencia de saida por contagem de passages por zero (descartando
10% de cada borda, para excluir a latencia):

| entrada | saida | duracao da saida | Hz medidos |
|---|---|---|---|
| 44100 (1.0000 s) | 38017 | 0.8621 s | **440.06** |
| 44100 (1.0000 s) | 51156 | 1.1600 s | **439.64** |
| 44100 (1.0000 s) | 44100 | 1.0000 s | **440.00** |
| 44100 (1.0000 s) | 22050 | 0.5000 s | **440.00** |
| 44100 (1.0000 s) | 88200 | 2.0000 s | **440.00** |

Conclusoes que a Etapa 2 assume como verdade:
1. O pitch **nao** se move com a velocidade (440 Hz em todas as linhas).
2. A velocidade e `inputSamples / outputSamples` (1.16x -> 44100 de entrada
   produzem 38017 de saida).
3. O wrapper precisa **acumular o resto fracionario** do arredondamento,
   senao a taxa media deriva com o tempo.

**Armadilha de nomenclatura (frequente):** "playback rate" e "time-stretch
factor" sao **inversos**, e a confusion entre os dois inverte o sinal do
Key Lock.
- `playbackRate` (a convencao do Signalsmith e do `ResamplingAudioSource` do
  JUCE) = `inputSamples / outputSamples` = **quanto mais rapido** o audio toca.
  `playbackRate = 1.16` -> 116 de entrada para 100 de saida -> toca 16% mais
  rapido.
- "time-stretch factor" (a nomenclatura do `cmd/main.cpp` do Signalsmith) = o
  inverso: `--time 2` produz uma saida **duas vezes mais longa** -> o audio
  toca na **metade** da velocidade.
No header oficial, `exact()` calcula `playbackRate = inputSamples/outputSamples`
(`signalsmith-stretch.h:469`) — ou seja, o proprio nome da biblioteca usa a
primeira convencao. O `ResamplingAudioSource` do JUCE tambem:
`setResamplingRatio(samplesInPerOutputSample)`, "higher values will speed it
up" (`juce_ResamplingAudioSource.h:64-72`). **Use `playbackRate`**, e ignore o
"time-stretch factor" do utilitario de linha de comando.
4. `SignalsmithStretch<float>::version` reporta **1.3.2** mesmo na tag `1.4.0`
   (o autor nao atualizou a constante) — confirmar a versao pela **tag do
   CMake**, nunca pelo header.
5. Latencias medidas (44100 Hz, `presetDefault(2, 44100, true)`):
   `inputLatency = 2646` (60 ms) e `outputLatency = 3969` (90 ms).

### Latencia real em funcao da taxa (medida em 2026-11-21)

Medida com um **impulso unico** sobre uma portadora continua (a portadora
impede o "silence mode" do Signalsmith, que corromperia a medicao), alinhando
o indice de entrada do impulso com o centroide de energia do impulso na saida.
`L = posicaoDeEntrada - posicaoDeSaida * taxa` e o atraso no **dominio do
arquivo** (em samples de entrada) — e o que a posicao do deck precisa.

| taxa (R) | split | `inputLatency` | `outputLatency` | L | como obtido |
|---|---|---|---|---|---|
| 1.00 | true | 2646 | 3969 | **6615** | **medido** (erro <= 1 sample) |
| 0.50 | true | 2646 | 3969 | **4630** | **medido** (erro <= 1 sample) |
| 1.00 | false | 2646 | 2646 | **5292** | **medido** (erro <= 1 sample) |
| 1.16 | true | 2646 | 3969 | 7250 | **previsto** pela formula |
| 0.86 | true | 2646 | 3969 | 6059 | **previsto** pela formula |
| 1.50 | true | 2646 | 3969 | 8600 | **previsto** pela formula |
| 1.16 | false | 2646 | 2646 | 5715 | **previsto** pela formula |
| 0.86 | false | 2646 | 2646 | 4922 | **previsto** pela formula |

A formula e `inputLatency + R * outputLatency`. **O que e medido e o que e
previsto esta separado de proposito:** a medicao direta em R = 1.00 e R = 0.50
confirmou a formula com erro <= 1 sample, mas nas taxas acima de 1.0 a
medição por impulso no probe exploratorio foi **inconclusiva** (a deteccao do
impulso falhou em parte das configuracoes — o resampler atenua o impulso e
alguns picos nao foram detectados). Os valores de R != 1.0 sao, portanto,
**previstos**, nao medidos.

**Por que isso importa:** a Etapa 2 tem um teste que **valida a formula** em
1.00, 1.16 e 0.86 com tolerancia de 64 samples. Se a previsao estiver errada
em alguma taxa, esse teste **falha** e aimplementacao para antes de
propagar um numero errado para o alinhamento de fase. Nao assumir a formula
como verdade: o teste e o portao.

Consequencias praticas:

- A latencia **nao e constante**: em 1.16x ela e 7250 samples (164 ms), e
  em 0.86x sao 6059 (137 ms). Um codigo que compense com um valor fixo erra
  em ate 14 ms no dominio do arquivo — o suficiente para o usuario ouvir as
  batidas "de lado".
- A constante `inputLatency + outputLatency` (6615) so vale a **R = 1.0**.
- O `splitComputation=false` economiza 1323 samples (30 ms) de latencia,
  ao custo de picos de CPU.

Nota de medicao: os primeiros impulsos logo apos o inicio podem ser
"engolidos" pelo pre-roll do STFT (que precisa de um bloco inteiro de 5292
samples para analizar). Por isso a medicao usa um unico impulso bem
posicionado dentro do sinal, e nao um trem de impulsos contado por ordem.

### Lead do transporte: MEDIDO na cadeia real do djdeck (2026-11-21)

Medido com um probe compilado contra o **JUCE 9.0.5 real**, montando a
cadeia exata do app (`reader -> AudioTransportSource -> ResamplingAudioSource`,
device 44100 Hz) e comparando a posicao reportada pelo transporte com a
posicao do arquivo que saia no mesmo instante:

| taxa | fileRate 44100 | fileRate 48000 |
|---|---|---|
| 1.00 | **+11.178 ms** (493 samples @44100) | **+11.177 ms** (536 samples @48000) |
| 1.16 | **+13.032 ms** (575 samples @44100) | **+13.008 ms** (624 samples @48000) |

Duas conclusoes que o plano agora usa:

1. **O lead e o mesmo em SEGUNDOS para qualquer sample rate de arquivo**
   (11.18 ms em 44.1k e 48k). Em *samples de arquivo* ele difere, porque o
   arquivo tem densidades diferentes.
2. **O lead CRESCE com a velocidade** (11.18 ms -> 13.03 ms de 1.00x para
   1.16x). Isso **invalida** a premissa de que o lead se cancela na diferenca
   master-escravo: depois do BPM Match os dois decks correm em velocidades
   diferentes, entao os leads sao diferentes.

A correcao de fase, portanto, tem de ser **por deck e pela taxa corrente** de
cada deck — nao uma constante, e nao um termo que se cancela.
- Licenca MIT: o aviso de copyright precisa acompanhar qualquer copia ou parte
  substancial do codigo.
- Tag usada: `1.4.0` (commit `a670068d9aeb64913331d5cc29337b19a457a7df`).
  A tag `1.4.0` usa Signalsmith Linear `0.6.4`.
- Observacao: o header declara `version = {1, 3, 2}` mesmo na tag `1.4.0`
  (constante nao atualizada pelo autor) — por isso a verificacao de versao
  deve usar a **tag do CMake**, nao a constante do header.

---

## Restricoes globais

- C++17 e JUCE 9.0.5; nunca usar `JuceHeader.h`.
- Incluir apenas os headers JUCE usados (`<juce_audio_basics/juce_audio_basics.h>` etc.).
- Nenhuma alocacao de memoria no callback de audio: buffers pre-alocados em
  `prepareToPlay()`.
- Nenhuma operacao bloqueante (mutex, `Sleep`, I/O) na thread de audio.
- O `DeckPlayer` continua sendo o unico que toca audio; a UI so chama setters.
- Toda leitura/escrita de estado compartilhado entre GUI e audio usa
  `juce::Atomic<float>` ou `std::atomic<double>` (double **nao** usar
  `juce::Atomic<double>`).
- Strings do projeto sem acentos no codigo-fonte (UTF-8 do compilador ja
  resolve acentos em literais, mas o codigo existente evita).
- Mudanca por etapa: cada etapa abaixo e um commit (ou PR) independente, com
  build Debug + testes verdes antes de avancar.
- Nao mexer no vendor `Builds/_deps/juce-src` para corrigir comportamento.
- Nao criar branch: o trabalho vai direto no branch corrente; commit e tag
  ficam para o final.

---

## Mapa de arquivos

### Criar
- `Source/TimeStretchAudioSource.h` — wrapper JUCE do Signalsmith: estado,
  buffers, ratio, latencia.
- `Source/TimeStretchAudioSource.cpp` — implementacao do wrapper.
- `Source/DeckSyncController.h` — matematica pura de BPM Match e Beat Sync.
- `Source/DeckSyncController.cpp` — implementacao da matematica.
- `third_party/signalsmith/LICENSE.txt` — aviso MIT obrigatorio.
- `LICENSES.md` — indice de licencas de terceiros (MIT do Signalsmith; a
  entrada da picosha2 entra aqui quando o plano offline for executado).
- `tests/test_time_stretch.cpp` — testes do wrapper de time-stretch.
- `tests/test_deck_sync.cpp` — testes da matematica de sync.

### Modificar
- `CMakeLists.txt` — `FetchContent` do Signalsmith Stretch 1.4.0, link nos
  targets `djdeck` e `djdeck_tests`, novos arquivos de teste.
- `Source/DeckPlayer.h` / `.cpp` — modo Key Lock, `getEffectiveBpm()`,
  integracao da fonte de time-stretch.
- `Source/DeckComponent.h` / `.cpp` — expor callbacks de SYNC/MASTER do header.
- `Source/DeckHeaderComponent.h` / `.cpp` — permitir setar o estado dos botoes
  por codigo (para o `MainComponent` refletir o estado real).
- `Source/MainComponent.h` / `.cpp` — orquestracao master/slave e wiring dos
  botoes.
- `docs/ROADMAP.md` — marcar "logica de interpolacao (pitch e afinacao)" e
  registrar o motor de Key Lock e a hierarquia de sync.
- `docs/DOCUMENTACAO_LAYOUT_UI.md` — documentar SYNC/MASTER agora funcionais.

---

# Etapa 1 — Dependencia e esqueleto do motor de time-stretch

**Objetivo:** o Signalsmith entra no build e um wrapper JUCE existe, testado
**offline**, sem tocar na cadeia de audio do deck. Se a Etapa 1 der errado, o
resto do plano nao comeca.

**Files:**
- Create: `Source/TimeStretchAudioSource.h`, `Source/TimeStretchAudioSource.cpp`,
  `third_party/signalsmith/LICENSE.txt`, `tests/test_time_stretch.cpp`
- Modify: `CMakeLists.txt`

**Interfaces:**
- Produces: `class TimeStretchAudioSource : public juce::AudioSource`
  ```cpp
  TimeStretchAudioSource (juce::AudioSource& inputToUse);
  void prepareToPlay (int samplesPerBlockExpected, double sampleRate) override;
  void releaseResources() override;
  void getNextAudioBlock (const juce::AudioSourceChannelInfo&) override;

  // Ratio de reproducao: 1.0 = normal; 1.16 = 16% mais rapido, pitch intacto.
  void setPlaybackRate (double rate);
  double getPlaybackRate() const noexcept { return targetRate.load(); }

  // Realinha o motor apos um seek do transporte.
  void resetForSeek();

  // Latencia do motor, em samples do dispositivo.
  int getInputLatencySamples() const;
  int getOutputLatencySamples() const;

  // Atraso total entre a entrada e a saida audivel, NO DOMINIO DO ARQUIVO
  // (em samples de entrada) para a taxa de reproducao `rate`.
  //
  // MEDIDO: latencia = inputLatency + rate * outputLatency
  //   (44100 Hz, split=true:  R=1.00 -> 6615 | R=1.16 -> 7250
  //                            R=0.86 -> 6059 | R=1.50 -> 8600)
  // A dependencia da taxa e real: `inputLatency + outputLatency` (6615) so
  // vale a R = 1.0.
  int getLatencyInFileSamples (double rate) const;
  ```

- [ ] **Step 1: Escrever o teste RED do contrato de ratio**

  `tests/test_time_stretch.cpp`:

  ```cpp
  #include <catch2/catch_test_macros.hpp>
  #include <catch2/catch_approx.hpp>

  #include "TimeStretchAudioSource.h"

  using Catch::Approx;

  namespace
  {
      // Fonte artificial: 1.0 constante, 44100 Hz, mono promoted a stereo.
      class ConstantSource : public juce::AudioSource
      {
      public:
          void prepareToPlay (int, double) override {}
          void releaseResources() override {}
          void getNextAudioBlock (const juce::AudioSourceChannelInfo& info) override
          {
              for (int ch = 0; ch < info.buffer->getNumChannels(); ++ch)
                  info.buffer->clear (ch, info.startSample, info.numSamples);
          }
      };
  }

  TEST_CASE ("TimeStretchAudioSource produz exatamente o numero de samples pedido",
             "[TimeStretch]")
  {
      ConstantSource source;
      TimeStretchAudioSource stretch (source);

      stretch.prepareToPlay (512, 44100.0);

      juce::AudioBuffer<float> buffer (2, 512);
      juce::AudioSourceChannelInfo info (&buffer, 0, 512);

      for (int i = 0; i < 8; ++i)
      {
          buffer.clear();
          stretch.getNextAudioBlock (info);
          REQUIRE (buffer.getNumSamples() == 512);
      }
  }

  TEST_CASE ("TimeStretchAudioSource aceita ratio 0.5x .. 2.0x e rejeita fora da faixa",
             "[TimeStretch]")
  {
      ConstantSource source;
      TimeStretchAudioSource stretch (source);
      stretch.prepareToPlay (512, 44100.0);

      stretch.setPlaybackRate (0.5);
      REQUIRE (stretch.getPlaybackRate() == Approx (0.5));

      stretch.setPlaybackRate (2.0);
      REQUIRE (stretch.getPlaybackRate() == Approx (2.0));

      stretch.setPlaybackRate (5.0);
      REQUIRE (stretch.getPlaybackRate() == Approx (2.0));

      stretch.setPlaybackRate (0.1);
      REQUIRE (stretch.getPlaybackRate() == Approx (0.5));
  }

  TEST_CASE ("TimeStretchAudioSource reporta latencia de entrada e saida",
             "[TimeStretch]")
  {
      ConstantSource source;
      TimeStretchAudioSource stretch (source);
      stretch.prepareToPlay (512, 44100.0);

      REQUIRE (stretch.getInputLatencySamples() > 0);
      REQUIRE (stretch.getOutputLatencySamples() > 0);

      // A latencia no dominio do arquivo depende da taxa:
      //   latencia(R) = inputLatency + R * outputLatency
      // Os valores ABSOLUTOS sao verificados na Etapa 2 (teste de impulso);
      // aqui so se verifica a forma da conta.
      const auto inLat = stretch.getInputLatencySamples();
      const auto outLat = stretch.getOutputLatencySamples();

      REQUIRE (stretch.getLatencyInFileSamples (1.0)
               == inLat + outLat);

      REQUIRE (stretch.getLatencyInFileSamples (1.16)
               == inLat + (int) std::lround (1.16 * outLat));

      REQUIRE (stretch.getLatencyInFileSamples (0.86)
               == inLat + (int) std::lround (0.86 * outLat));
  }
  ```

  Nota: o wrapper precisa expor
  `int getLatencyInFileSamples (double rate) const`. O **valor numerico**
  da latencia e verificado na Etapa 2 (teste de impulso), nao aqui — aqui so
  se verifica a consistencia da API e a dependencia da taxa.

- [ ] **Step 2: Registrar o teste no build e confirmar que falha**

  Em `CMakeLists.txt`, dentro de `add_executable(djdeck_tests ...)`, adicionar
  `tests/test_time_stretch.cpp` e `Source/TimeStretchAudioSource.cpp`.

  Run:
  ```bash
  cmake -S . -B Builds -G "Visual Studio 17 2022" -A x64
  cmake --build Builds --config Debug --target djdeck_tests
  Builds/djdeck_artefacts/Debug/djdeck_tests.exe "[TimeStretch]"
  ```
  Expected: falha de compilacao — `TimeStretchAudioSource.h` inexistente.

- [ ] **Step 3: Adicionar o Signalsmith Stretch ao CMake**

  Em `CMakeLists.txt`, depois do bloco do TagLib e antes de `juce_add_gui_app(djdeck)`:

  ```cmake
  #===============================================================================
  # Signalsmith Stretch 1.4.0 — motor de Key Lock (Master Tempo).
  #
  # Licenca MIT (o aviso esta em third_party/signalsmith/LICENSE.txt).
  # A tag 1.4.0 usa Signalsmith Linear 0.6.4 como dependencia (tambem MIT).
  # O target e INTERFACE e adiciona os include dirs; o include no codigo e
  # "signalsmith-stretch/signalsmith-stretch.h".
  #===============================================================================
  FetchContent_Declare(
      SIGNALSMITH_STRETCH
      GIT_REPOSITORY https://github.com/Signalsmith-Audio/signalsmith-stretch.git
      GIT_TAG 1.4.0
      GIT_SHALLOW ON)
  FetchContent_MakeAvailable(SIGNALSMITH_STRETCH)
  ```

  E em `target_link_libraries("${PROJECT_NAME}" PRIVATE ...)`, acrescentar
  `signalsmith-stretch`.

  Criar `third_party/signalsmith/LICENSE.txt` com o texto MIT oficial do
  repositorio (Copyright (c) 2022 Geraint Luff / Signalsmith Audio Ltd.).
  Esse arquivo e **obrigatorio** pela licenca e deve ser commitado.

  Criar tambem `LICENSES.md` na raiz do projeto, como indice de licencas de
  terceiros, com uma entrada por dependencia:

  | Dependencia | Licenca | Aviso |
  |---|---|---|
  | Signalsmith Stretch 1.4.0 | MIT | `third_party/signalsmith/LICENSE.txt` |
  | Signalsmith Linear 0.6.4 | MIT | mesmo aviso (dependencia via FetchContent) |
  | TagLib 2.3.2 | LGPL (link dinamico) | ja referenciada no `README.md` |

  O `LICENSES.md` e o ponto unico onde se olha para saber o que precisa de
  aviso; o plano offline adicionara a picosha2 (dominio publico) e o modelo
  Beat This! (MIT) nele quando for executado.

- [ ] **Step 4: Implementar o wrapper**

  `Source/TimeStretchAudioSource.h`:

  ```cpp
  #pragma once

  #include <juce_audio_basics/juce_audio_basics.h>
  #include <juce_core/juce_core.h>

  #include <atomic>

  //==============================================================================
  // Fonte JUCE que aplica time-stretching preservando o pitch (Key Lock).
  //
  // Contrato do Signalsmith 1.4.0 (verificado empiricamente):
  //     playbackRate = inputSamples / outputSamples
  // Para 1.16x (16% mais rapido, pitch intacto) sao consumidas 116 amostras de
  // entrada para produzir 100 de saida.
  //
  // Sem alocacao no callback de audio: os buffers nascem em prepareToPlay().
  class TimeStretchAudioSource : public juce::AudioSource
  {
  public:
      explicit TimeStretchAudioSource (juce::AudioSource& inputToUse);
      ~TimeStretchAudioSource() override;

      void prepareToPlay (int samplesPerBlockExpected, double sampleRate) override;
      void releaseResources() override;
      void getNextAudioBlock (const juce::AudioSourceChannelInfo& bufferToFill) override;

      void setPlaybackRate (double rate);
      double getPlaybackRate() const noexcept { return targetRate.load(); }

      void resetForSeek();

      int getInputLatencySamples() const;
      int getOutputLatencySamples() const;

  private:
      class Impl;
      std::unique_ptr<Impl> impl;

      std::atomic<double> targetRate { 1.0 };
      std::atomic<bool>  resetRequested { false };

      JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TimeStretchAudioSource)
  };
  ```

  `Source/TimeStretchAudioSource.cpp` — pontos obrigatorios:

  - `#include "signalsmith-stretch/signalsmith-stretch.h"`.
  - `Impl` guarda `signalsmith::stretch::SignalsmithStretch<float> stretcher;`,
    os dois `juce::AudioBuffer<float>` (entrada e saida) e os vetores de
    ponteiros por canal.
  - `prepare()`: `stretcher.presetDefault (2, (float) sampleRate, true)`
    (2 canais = master estereo; `splitComputation = true` para nao ter picos
    de CPU), `stretcher.reset()`, e aloca
    `inputBuffer.setSize (2, samplesPerBlockExpected * 2 + 64, false, true)` e
    `outputBuffer.setSize (2, samplesPerBlockExpected, false, true)`.
    Buffers de entrada e saida **nao podem** ser o mesmo ponteiro.
  -    `process()`: le `targetRate`, suaviza com uma rampa de bloco (20 ms) e
    calcula `inputSamples = round (numOutputSamples * rate)` — **multiplica**
    pela taxa, porque a velocidade e `entrada / saida`. Mantem o **resto
    fracionario acumulado** entre blocos para a taxa media ficar correta
    (ex.: com `numOutputSamples = 512` e `rate = 1.16`, o ideal e 593.92
    samples de entrada; alterna 594/593 para nao derivar). Le a entrada da
    fonte a montante num `AudioSourceChannelInfo` apontando para o
    `inputBuffer`, chama
    `stretcher.process (inPtrs, inputSamples, outPtrs, numOutputSamples)` e
    copia o `outputBuffer` para o buffer de destino.
    Nota de latencia: nas primeiras chamadas o motor ainda nao tem pre-roll
    (faltam `inputLatency()` samples de entrada). O wrapper expoe
    `getInputLatencySamples()` / `getOutputLatencySamples()` para que a UI
    possa compensar; o `resetForSeek()` deve ser seguido de um
    `outputSeek()` quando a posicao importa (ver Etapa 3).
  - `resetForSeek()`: marca `resetRequested`; o proximo `getNextAudioBlock`
    chama `stretcher.reset()` antes de processar.
  - **Puxar a entrada em blocos fixos, nunca "o dobro do pedido":** o
    `TimeStretchAudioSource` consome `rate * numSamples` samples do
    transporte por bloco de saida, mas nao deve pedir ao transporte um bloco
    de tamanho variavel. Puxe sempre um chunk fixo (ex.: 2048 samples) para
    um buffer interno (FIFO) e sirva o stretcher a partir desse FIFO. Isso
    (a) mantem o tamanho de buffer do `ResamplingAudioSource` interno do
    `AudioTransportSource` estavel — se o pedido exceder o bloco preparado,
    o JUCE realoca dentro do callback de audio (ver
    `juce_ResamplingAudioSource.cpp:111-118`), o que produz um clique; e
    (b) evita qualquer alocacao no caminho de audio apos o `prepareToPlay`.
  - Em `prepareToPlay`, o transporte deve ser preparado com folga
    (`samplesPerBlockExpected * 2 + 64`) e **depois** do
    `resampleSource.prepareToPlay()` — este ultimo chama
    `input->prepareToPlay(scaledBlockSize, sampleRate * ratio)` e, se for
    chamado por ultimo, reduz o bloco preparado de volta ao tamanho nominal.
    Verificar no teste de integracao que nenhum bloco Allocate/realoca no
    callback (medir com um contador de alocacoes ou `juce::ScopedNoDenormals`
    + log de tamanho de buffer).
  - `getInputLatencySamples()` / `getOutputLatencySamples()` delegam ao
    `stretcher`.
  - `getLatencyInFileSamples (double rate)` devolve
    `getInputLatencySamples() + (int) std::lround (rate * getOutputLatencySamples())`
    — o atraso total entre a entrada e a saida audivel, em samples de
    ENTRADA (do dispositivo). A Etapa 3 converte esse valor para **segundos
    de arquivo** e soma o lead do transporte; a Etapa 6 usa o resultado em
    segundos para compensar o alinhamento de fase.

- [ ] **Step 5: Rodar o teste e confirmar GREEN**

  Run:
  ```bash
  cmake --build Builds --config Debug --target djdeck_tests
  Builds/djdeck_artefacts/Debug/djdeck_tests.exe "[TimeStretch]"
  ```
  Expected: 3 test cases, 0 failures.

- [ ] **Step 6: Validar o gate negativo**

  Alterar temporariamente `REQUIRE (stretch.getPlaybackRate() == Approx (0.5));`
  para `Approx (0.6)`, rodar, confirmar exit != 0, e restaurar.

- [ ] **Step 7: Build Release e commit**

  ```bash
  cmake --build Builds --config Release --target djdeck
  git add CMakeLists.txt Source/TimeStretchAudioSource.h Source/TimeStretchAudioSource.cpp \
          third_party/signalsmith/LICENSE.txt tests/test_time_stretch.cpp
  git commit -m "feat(audio): add Signalsmith Stretch time-stretch engine"
  ```

**Criterio de aceite da Etapa 1:** build Debug e Release sem erro; suite
`[TimeStretch]` verde; `git status` limpo; nenhuma alteracao no
comportamento audivel do app (o motor ainda nao esta na cadeia).

---

# Etapa 2 — Teste de qualidade do time-stretch (pitch e duracao)

**Objetivo:** provar, com audio sintetico, que o motor faz o que promete:
**pitch preservado** e **duracao alterada na razao correta**. Sem isso, a
Etapa 3 liga um motor nao validado no deck.

**Files:**
- Modify: `tests/test_time_stretch.cpp`

**Interfaces:**
- Consumes: `TimeStretchAudioSource` da Etapa 1.
- Produces: nada novo; apenas prova.

- [ ] **Step 1: Escrever o teste RED de preservacao de pitch**

  Adicionar ao arquivo de teste:

  ```cpp
  namespace
  {
      // Tom de referencia com envelope curto, para o teste nao depender de
      // silencio nem do modo "silence" do Signalsmith (que repete a entrada).
      class ToneSource : public juce::AudioSource
      {
      public:
          ToneSource (double frequency, double sampleRate)
              : freq (frequency), rate (sampleRate) {}

          void prepareToPlay (int, double) override {}
          void releaseResources() override {}

          int64 getSamplesProduced() const { return position; }

          void getNextAudioBlock (const juce::AudioSourceChannelInfo& info) override
          {
              auto* data = info.buffer->getWritePointer (0, info.startSample);
              const auto n = info.numSamples;

              for (int i = 0; i < n; ++i)
              {
                  data[i] = (float) std::sin (2.0 * juce::MathConstants<double>::pi
                                               * freq * (double) position / rate);
                  ++position;
              }

              // Stereo: duplica o mono.
              if (info.buffer->getNumChannels() > 1)
                  info.buffer->copyFrom (1, info.startSample,
                                         info.buffer, 0, info.startSample, n);
          }

      private:
          double freq;
          double rate;
          juce::int64 position = 0;
      };

      // Contagem de passages por zero. Descarta 10% de cada borda para
      // excluir a latencia do motor (a mesma metica usada na verificacao
      // empirica da semantica do Signalsmith).
      double estimateFrequency (const juce::AudioBuffer<float>& buffer, double sampleRate)
      {
          const auto* data = buffer.getReadPointer (0);
          const auto n = buffer.getNumSamples();
          const auto skip = n / 10;
          int crossings = 0;

          for (int i = (int) skip + 1; i < (int) (n - skip); ++i)
              if ((data[i - 1] < 0.0f) != (data[i] < 0.0f))
                  ++crossings;

          return (double) crossings * sampleRate / (2.0 * (double) (n - 2 * skip));
      }
  }

  TEST_CASE ("TimeStretch 1.16x preserva o pitch e encurta a duracao em 1/1.16",
             "[TimeStretch][Quality]")
  {
      constexpr double sampleRate = 44100.0;
      constexpr double toneHz = 441.0;
      constexpr double rate = 1.16;

      ToneSource source (toneHz, sampleRate);
      TimeStretchAudioSource stretch (source);
      stretch.prepareToPlay (1024, sampleRate);
      stretch.setPlaybackRate (rate);

      juce::AudioBuffer<float> output (2, 1024);
      juce::AudioSourceChannelInfo info (&output, 0, 1024);

      const int blocks = 100;
      juce::AudioBuffer<float> collected (2, 1024 * blocks);

      for (int b = 0; b < blocks; ++b)
      {
          output.clear();
          stretch.getNextAudioBlock (info);
          collected.copyFrom (0, b * 1024, output, 0, 0, 1024);
      }

      // O pitch deve continuar em 441 Hz (nao 511 Hz, que seria o caso se o
      // motor estivesse fazendo resampling em vez de time-stretch).
      const auto measured = estimateFrequency (collected, sampleRate);
      REQUIRE (measured == Approx (toneHz).epsilon (0.03));

      // A duracao deve ter encurtado na razao 1/1.16: a fonte entregou
      // (1024*blocks)*1.16 samples de entrada para produzir 1024*blocks
      // samples de saida.
      const auto consumed = source.getSamplesProduced();
      const auto produced = (double) (1024 * blocks);

      REQUIRE (consumed == Approx (produced * rate).epsilon (0.02));
  }
  ```

  Nota: `ToneSource` precisa expor `getSamplesProduced()` (um contador
  incremented a cada sample gerado) para essa verificacao. Elle tambem
  precisa continuar gerando tom ** alem do pedido** — a fonte e
  infinita por construcao, e o que consome do lado do transporte e o wrapper,
  nao a fonte.

- [ ] **Step 2: Rodar e confirmar que o teste mede algo real**

  Run:
  ```bash
  cmake --build Builds --config Debug --target djdeck_tests
  Builds/djdeck_artefacts/Debug/djdeck_tests.exe "[TimeStretch][Quality]"
  ```
  Expected: **PASS**. Se falhar com pitch medido ~511 Hz, o ratio esta
  invertido — corrija `inputSamples`/`outputSamples` no wrapper (o Signalsmith
  espera `playbackRate = saida/entrada`).

- [ ] **Step 3: Teste complementar do ratio 0.5x**

  Mesma estrutura com `rate = 0.5`: pitch continua 441 Hz e a duracao
  **dobra** (o motor consome 100 samples de entrada para produzir 200 de
  saida).

- [ ] **Step 4: Rodar a suite completa e commit**

  ```bash
  cmake --build Builds --config Debug --target djdeck_tests
  Builds/djdeck_artefacts/Debug/djdeck_tests.exe
  git add tests/test_time_stretch.cpp
  git commit -m "test(audio): prove pitch preservation and duration ratio"
  ```

- [ ] **Step 4: Medir a latencia do motor com um impulso**

  A latencia do Key Lock **nao pode ser assumida** — ela e o termo que
  desfasa o Beat Sync (Etapa 6). Medir em vez de deduzir:

  ```cpp
  O teste mede a latencia em **varias taxas**, porque ela **depende da taxa**
  (ver a tabela de medicao na secao de semantica). A medicao e feita com um
  unico impulso sobre uma portadora continua — a portadora e essencial para
  nao entrar no "silence mode" do Signalsmith (que repetiria a entrada e
  corromperia a medicao).

  ```cpp
  namespace
  {
      // Impulso unico (amplitude 1.0) sobre uma portadora continua de 440 Hz
      // em posicao fixa. A portadora mantem a energia acima do noiseFloor
      // (1e-15), evitando o "silence mode".
      class ImpulseOnCarrierSource : public juce::AudioSource
      {
      public:
          ImpulseOnCarrierSource (int64 impulseAt, double sampleRate)
              : impulsePosition (impulseAt), rate (sampleRate) {}

          void prepareToPlay (int, double) override {}
          void releaseResources() override {}

          void getNextAudioBlock (const juce::AudioSourceChannelInfo& info) override
          {
              auto* data = info.buffer->getWritePointer (0, info.startSample);

              for (int i = 0; i < info.numSamples; ++i)
              {
                  const auto idx = position + i;
                  auto v = 0.30f * (float) std::sin (2.0 * juce::MathConstants<double>::pi
                                                      * 440.0 * (double) idx / rate);
                  if (idx == impulsePosition)
                      v += 1.0f;

                  data[i] = v;
              }

              position += info.numSamples;

              if (info.buffer->getNumChannels() > 1)
                  info.buffer->copyFrom (1, info.startSample, info.buffer, 0,
                                         info.startSample, info.numSamples);
          }

      private:
          int64 impulsePosition;
          double rate;
          int64 position = 0;
      };

      // Mede o atraso no dominio do arquivo: L = posEntrada - posSaida * taxa.
      double measureLatencyInFileSamples (double playbackRate)
      {
          constexpr double sampleRate = 44100.0;
          constexpr int64 impulseAt = 40000;

          ImpulseOnCarrierSource source (impulseAt, sampleRate);
          TimeStretchAudioSource stretch (source);
          stretch.prepareToPlay (512, sampleRate);
          stretch.setPlaybackRate (playbackRate);

          juce::AudioBuffer<float> output (2, 512);
          juce::AudioSourceChannelInfo info (&output, 0, 512);

          // Acumula a saida ate encontrar o impulso (limiar acima da portadora).
          double energySum = 0.0, weightedIndex = 0.0;
          int64 outputIndex = 0;
          bool found = false;

          for (int block = 0; block < 400 && ! found; ++block)
          {
              output.clear();
              stretch.getNextAudioBlock (info);

              for (int i = 0; i < 512; ++i)
              {
                  const auto a = std::abs (output.getSample (0, i));

                  if (a > 0.70f)
                  {
                      // centroide de energia do impulso
                      energySum += a;
                      weightedIndex += a * (double) (outputIndex + i);
                  }
              }

              if (energySum > 0.0)
              {
                  // so conclui quando o impulso saiu inteiro do buffer
                  const auto centroid = weightedIndex / energySum;
                  found = (centroid > outputIndex + 256);
              }

              outputIndex += 512;
          }

          REQUIRE (found);

          const auto centroid = weightedIndex / energySum;
          return (double) impulseAt - centroid * playbackRate;
      }
  }

  TEST_CASE ("Latencia do time-stretch depende da taxa e segue a formula medida",
             "[TimeStretch][Latency]")
  {
      // Valores MEDIDOS em 2026-11-21 (44100 Hz, splitComputation=true):
      //   R=1.00 -> 6615 | R=1.16 -> 7250 | R=0.86 -> 6059
      // A formula e: latencia = inputLatency + R * outputLatency
      // Tolerancia de 64 samples: o ponto exato depende de onde o pre-roll
      // comeca; o que importa e a ESTABILIDADE entre execucoes.
      REQUIRE (measureLatencyInFileSamples (1.00) == Approx (6615.0).margin (64.0));
      REQUIRE (measureLatencyInFileSamples (1.16) == Approx (7250.0).margin (64.0));
      REQUIRE (measureLatencyInFileSamples (0.86) == Approx (6059.0).margin (64.0));
  }

  TEST_CASE ("A latencia medida bate com inputLatency + R * outputLatency",
             "[TimeStretch][Latency]")
  {
      ConstantSource source;
      TimeStretchAudioSource stretch (source);
      stretch.prepareToPlay (512, 44100.0);

      const auto inLat = stretch.getInputLatencySamples();
      const auto outLat = stretch.getOutputLatencySamples();

      for (double r : { 0.86, 1.0, 1.16, 1.5 })
      {
          const auto expected = inLat + std::lround (r * outLat);
          REQUIRE (stretch.getLatencyInFileSamples (r) == expected);
      }
  }
  ```

  **Por que a tolerancia e 64 samples:** o ponto exato depende de onde o
  pre-roll comeca a ser emitido; o que importa e que o valor seja **estavel**
  entre execucoes. Se a medicao vary, ha um bug de accumulates no wrapper.

  **Por que o impulso e unico e sobre portadora:** um trem de impulsos conta
  por ordem e erra quando o pre-roll engole o primeiro impulso; e um sinal
  puramente digitalmente silencioso dispara o "silence mode" do Signalsmith
  (`signalsmith-stretch.h:240-271`), que repete a entrada e corrompe a
  medicao. Uma portadora continua de 0.30 resolve os dois problemas.

**Criterio de aceite da Etapa 2:** o teste de 441 Hz passa com epsilon 3% em
1.16x e em 0.5x; a latencia do motor esta medida e confere com
`inputLatency + outputLatency`; a suite completa continua verde.

---

# Etapa 3 — Integrar o Key Lock no DeckPlayer

**Objetivo:** o deck passa a ter dois modos de velocidade — **vinyl**
(resampling, pitch varia, como hoje) e **Key Lock** (time-stretch, pitch
preservado) — selecionaveis por API, sem alterar o comportamento padrao.

**Files:**
- Modify: `Source/DeckPlayer.h`, `Source/DeckPlayer.cpp`,
  `tests/test_deckplayer.cpp`

**Interfaces:**
- Consumes: `TimeStretchAudioSource` (Etapa 1) e a **latencia medida** na
  Etapa 2 (o `getEngineLatencySeconds()` abaixo so faz sentido com o valor
  medido, nao deduzido).
- Produces:
  ```cpp
  enum class SpeedMode { vinyl, keyLock };
  void setSpeedMode (SpeedMode mode);
  SpeedMode getSpeedMode() const { return speedMode.load(); }
  bool isKeyLockEnabled() const { return speedMode.load() == SpeedMode::keyLock; }

  // Posicao do audio AUDIVEL (o que se ouve AGORA), em segundos de arquivo.
  // getPositionInSeconds() devolve a posicao do TRANSPORTE (read head), que
  // fica adiantada em relacao ao que sai da caixa. Ver Etapa 6.
  double getAudiblePositionInSeconds() const;

  // Atraso TOTAL entre a posicao do transporte (read head) e a posicao do
  // audio AUDIVEL, em SEGUNDOS DE ARQUIVO — a mesma unidade de
  // getPositionInSeconds() e da grade de beats. Trabalhar em segundos evita
  // misturar samples de arquivo com samples de dispositivo.
  //
  // Tem DUAS parcelas, e as duas dependem da taxa:
  //
  //  (a) o lead do proprio transporte (read-ahead + look-ahead do
  //      AudioTransportSource). MEDIDO: 11.18 ms a 1.00x e 13.03 ms a 1.16x
  //      (device 44100 Hz). Cresce com a velocidade.
  //  (b) a latencia do motor de tempo (0 no modo vinyl; no Key Lock e a
  //      latencia do time-stretch convertida para segundos de arquivo).
  //
  // A parcela (a) NAO se cancela na diferenca master-escravo, porque o
  // master e o escravo correm em velocidades diferentes depois do BPM Match.
  // Por isso a correcao e por deck e por taxa corrente.
  double getEngineLatencySeconds() const;
  ```
  `setSpeed(ratio)` passa a escrever no motor **ativo**:
  - `vinyl`: `resampleSource.setResamplingRatio (ratio)` (comportamento atual);
  - `keyLock`: `timeStretchSource.setPlaybackRate (ratio)`.

- [ ] **Step 1: Escrever o teste RED do modo**

  Em `tests/test_deckplayer.cpp`:

  ```cpp
  TEST_CASE ("DeckPlayer alterna entre modo vinyl e Key Lock", "[DeckPlayer][KeyLock]")
  {
      DeckPlayer player (formatManager());

      REQUIRE (player.getSpeedMode() == DeckPlayer::SpeedMode::vinyl);
      REQUIRE_FALSE (player.isKeyLockEnabled());

      player.setSpeedMode (DeckPlayer::SpeedMode::keyLock);
      REQUIRE (player.isKeyLockEnabled());
      REQUIRE (player.getSpeedMode() == DeckPlayer::SpeedMode::keyLock);

      player.setSpeedMode (DeckPlayer::SpeedMode::vinyl);
      REQUIRE_FALSE (player.isKeyLockEnabled());
  }

  TEST_CASE ("DeckPlayer preserva o ratio pedido ao trocar de modo", "[DeckPlayer][KeyLock]")
  {
      DeckPlayer player (formatManager());

      player.setSpeed (1.16);
      player.setSpeedMode (DeckPlayer::SpeedMode::keyLock);
      REQUIRE (player.getSpeed() == Approx (1.16));

      player.setSpeedMode (DeckPlayer::SpeedMode::vinyl);
      REQUIRE (player.getSpeed() == Approx (1.16));
  }
  ```

- [ ] **Step 2: Rodar e confirmar RED**

  Run:
  ```bash
  cmake --build Builds --config Debug --target djdeck_tests
  Builds/djdeck_artefacts/Debug/djdeck_tests.exe "[KeyLock]"
  ```
  Expected: falha de compilacao — `SpeedMode` inexistente.

- [ ] **Step 3: Implementar no DeckPlayer**

  Em `Source/DeckPlayer.h`:

  - incluir `"TimeStretchAudioSource.h"`;
  - adicionar o enum `SpeedMode` e os metodos publicos acima;
  - adicionar members:
    ```cpp
    std::unique_ptr<TimeStretchAudioSource> timeStretchSource;
    std::atomic<SpeedMode> speedMode { SpeedMode::vinyl };
    double currentSpeed = 1.0;   // ratio pedido pela GUI (mesmo para os dois modos)
    ```

  Em `Source/DeckPlayer.cpp`:

  - construtor: `timeStretchSource = std::make_unique<TimeStretchAudioSource>(transportSource);`
    — o `TimeStretchAudioSource` **envolve** o `transportSource`, e nao o
    `resampleSource`, para que o sinal nunca passe por dois estagios de
    velocidade. Os dois ficam como fontes paralelas do mesmo transporte, e
    **apenas uma** e chamada por bloco.
  - `prepareToPlay()`: preparar as duas fontes
    (`transportSource`, `resampleSource` e `timeStretchSource`).
  - `getNextAudioBlock()`:
    ```cpp
    if (speedMode.load() == SpeedMode::keyLock)
        timeStretchSource->getNextAudioBlock (bufferToFill);
    else
        resampleSource.getNextAudioBlock (bufferToFill);
    ```
    e `timeStretchSource->setPlaybackRate (currentSpeed)` quando o modo e
    Key Lock (o ratio e lido do `currentSpeed` ja suavizado).
  - `setSpeed(double ratio)`:
    ```cpp
    currentSpeed = juce::jlimit (0.01, 2.0, ratio);
    if (speedMode.load() == SpeedMode::keyLock)
        timeStretchSource->setPlaybackRate (currentSpeed);
    else
        resampleSource.setResamplingRatio (currentSpeed);
    ```
  - `getSpeed()` devolve `currentSpeed` (valor logico), nao o ratio interno do
    motor.
  - `getEngineLatencySeconds()`:
    ```cpp
    double DeckPlayer::getEngineLatencySeconds() const
    {
        // (a) lead do transporte, em SEGUNDOS DE ARQUIVO.
        //     MEDIDO na cadeia real do djdeck (device 44100 Hz):
        //       1.00x -> 11.178 ms   1.16x -> 13.032 ms
        //     (identico em arquivos de 44.1 kHz e 48 kHz, em segundos)
        const auto transportLead = getTransportLeadSeconds();

        // (b) latencia do motor de tempo, em segundos de ARQUIVO.
        //     No Key Lock: o motor consome `taxa` samples de entrada por
        //     sample de saida, entao L samples de entrada (a taxa do
        //     dispositivo) correspondem a L/taxa samples de saida, que sao
        //     L/taxa/taxaFileRate segundos de arquivo.
        double engineLatency = 0.0;

        if (speedMode.load() == SpeedMode::keyLock && timeStretchSource != nullptr)
        {
            const auto latencySamples = timeStretchSource->getLatencyInFileSamples (currentSpeed);
            const auto fileRate = getSourceSampleRate();   // ver nota abaixo

            if (fileRate > 0.0)
                engineLatency = (double) latencySamples / currentSpeed / fileRate;
        }

        return transportLead + engineLatency;
    }

    // Lead do transporte em SEGUNDOS DE ARQUIVO.
    // MEDIDO em 2026-11-21: 11.178 ms a 1.00x, 13.032 ms a 1.16x.
    // Interpolacao linear entre os dois pontos medidos.
    double DeckPlayer::getTransportLeadSeconds() const
    {
        const auto r = currentSpeed;
        return 0.011178 + (r - 1.0) * 0.020609;   // ajuste linear medido
    }
    ```
    **Usa a taxa corrente**, nao uma constante: tanto o lead do transporte
    quanto a latencia do motor mudam com a velocidade. Compensar com valores
    fixos erraria em ate 14 ms no dominio do arquivo — o suficiente para as
    batidas soarem "de lado".

    **Nota sobre `getSourceSampleRate()`:** o `DeckPlayer` hoje nao expoe a
    taxa de amostragem do ARQUIVO (ele so conhece a taxa do dispositivo, em
    `currentSampleRate`). Como a posicao do deck e medida em segundos de
    arquivo, a conversao da latencia do motor precisa da taxa do arquivo.
    Adicionar em `Source/DeckPlayer.h`:
    ```cpp
    double getSourceSampleRate() const { return sourceSampleRate; }
    ```
    e em `loadURL()`, gravar `sourceSampleRate = newSource->sampleRate;`.
    Sem isso, a conversao usaria a taxa do dispositivo e erraria em ~6.7%
    quando o arquivo for de 48 kHz e o dispositivo de 44.1 kHz.
  - `getAudiblePositionInSeconds()`:
    ```cpp
    double DeckPlayer::getAudiblePositionInSeconds() const
    {
        const auto transportPos = transportSource.getCurrentPosition();
        const auto latency = getEngineLatencySeconds();   // em segundos de arquivo

        return transportPos - latency;
    }
    ```
    Tudo em **segundos de arquivo** — a mesma unidade de
    `getPositionInSeconds()` e da grade de beats. Nao misturar samples de
    arquivo com samples de dispositivo: e a origem classica de offset de fase
    de alguns milissegundos.
    O `transportSource.getCurrentPosition()` e o *read head* do transporte
    (`juce_AudioTransportSource.cpp:153-159` -> `getNextReadPosition()`), que
    adianta em relacao ao audio audivel. **Esse lead foi MEDIDO na cadeia
    real do djdeck** (reader -> AudioTransportSource -> ResamplingAudioSource,
    device 44100 Hz, impulso unico no arquivo): **11.18 ms a 1.00x** e
    **13.03 ms a 1.16x**.

    **Correcao a uma premissa anterior deste plano:** o lead NAO e igual entre
    os decks. Ele cresce com a velocidade, e depois do BPM Match o master e o
    escravo correm em velocidades diferentes — logo o lead **nao se cancela**
    na diferenca master-escravo. E o que torna a compensacao por deck (e nao
    so a latencia do Key Lock) obrigatoria.
  - `setSpeedMode()`: ao trocar, **reiniciar** o motor que esta entrando
    (`timeStretchSource->resetForSeek()` ou `resampleSource.flushBuffers()`),
    senao o estado antigo do STFT produz um estalo.
  - `loadURL()`: apos trocar a fonte do transporte, chamar
    `timeStretchSource->resetForSeek()` e `resampleSource.flushBuffers()`.
  - `setPosition()`: o motor de Key Lock precisa realinhar apos um seek —
    chamar `timeStretchSource->resetForSeek()` dentro de `setPosition()`.

- [ ] **Step 4: Rodar os testes e confirmar GREEN**

  Run:
  ```bash
  cmake --build Builds --config Debug --target djdeck_tests
  Builds/djdeck_artefacts/Debug/djdeck_tests.exe "[KeyLock]"
  Builds/djdeck_artefacts/Debug/djdeck_tests.exe
  ```
  Expected: novos testes verdes e suite completa verde (o total de casos
  reportado deve aumentar em 2).

- [ ] **Step 5: Gate negativo**

  Alterar `REQUIRE (player.getSpeed() == Approx (1.16));` para `Approx (1.17)`,
  rodar, confirmar exit != 0, restaurar.

- [ ] **Step 6: Build Release e commit**

  ```bash
  cmake --build Builds --config Release --target djdeck
  git add Source/DeckPlayer.h Source/DeckPlayer.cpp tests/test_deckplayer.cpp
  git commit -m "feat(deck): add Key Lock speed mode backed by time-stretching"
  ```

**Criterio de aceite da Etapa 3:** `[KeyLock]` verde, suite completa verde,
modo padrao continua `vinyl` (comportamento do app **inalterado**), build
Release ok.

---

# Etapa 4 — Matematica de BPM Match e Beat Sync

**Objetivo:** criar a matematica de sincronizacao como codigo puro e testavel,
sem tocar ainda em nenhum botao da UI.

**Files:**
- Create: `Source/DeckSyncController.h`, `Source/DeckSyncController.cpp`,
  `tests/test_deck_sync.cpp`
- Modify: `CMakeLists.txt` (registrar `tests/test_deck_sync.cpp` e
  `Source/DeckSyncController.cpp` no target `djdeck_tests`)

**Interfaces:**
- Produces:
  ```cpp
  class DeckSyncController
  {
  public:
      // ATENCAO: esta struct e uma VISTA transitoria de trabalho, criada pelo
      // chamador a partir do modelo canonico `BeatGrid` (plano offline, Task 2).
      // NAO e um segundo modelo de grade e NAO e persistida: o `BeatGrid` (em
      // ms) e a unica fonte da verdade. A conversao ms -> s acontece na
      // fronteira, uma unica vez.
      struct Grid
      {
          double bpm = 0.0;
          juce::Array<double> beatTimesSeconds;  // vazio = grade linear pelo BPM
          bool isValid() const noexcept;
          bool isDynamic() const noexcept;
      };

      // ratio de playback que o escravo deve usar para casar com o master.
      static double calculateBpmMatchRatio (double masterBpm, double slaveOriginalBpm);

      // deslocamento (em segundos) a aplicar no escravo para alinhar a fase.
      static double calculatePhaseOffsetSeconds (const Grid& masterGrid,
                                                 double masterPositionSeconds,
                                                 const Grid& slaveGrid,
                                                 double slavePositionSeconds);

      static double calculatePhaseInBeats (const Grid& grid, double positionSeconds);
      static double secondsToNextBeat (const Grid& grid, double positionSeconds);
  };
  ```

- [ ] **Step 1: Escrever o teste RED de BPM Match**

  `tests/test_deck_sync.cpp`:

  ```cpp
  #include <catch2/catch_test_macros.hpp>
  #include <catch2/catch_approx.hpp>

  #include "DeckSyncController.h"

  using Catch::Approx;

  TEST_CASE ("BPM Match calcula master / escravo", "[DeckSync]")
  {
      REQUIRE (DeckSyncController::calculateBpmMatchRatio (120.0, 130.0)
               == Approx (120.0 / 130.0));
      REQUIRE (DeckSyncController::calculateBpmMatchRatio (130.0, 120.0)
               == Approx (130.0 / 120.0));
  }

  TEST_CASE ("BPM Match e no-op com BPM invalido ou ratio fora da faixa", "[DeckSync]")
  {
      REQUIRE (DeckSyncController::calculateBpmMatchRatio (0.0, 130.0) == Approx (1.0));
      REQUIRE (DeckSyncController::calculateBpmMatchRatio (120.0, 0.0) == Approx (1.0));
      REQUIRE (DeckSyncController::calculateBpmMatchRatio (400.0, 100.0) == Approx (1.0));
      REQUIRE (DeckSyncController::calculateBpmMatchRatio (10.0, 100.0) == Approx (1.0));
  }

  TEST_CASE ("Fase linear cresce 1 batida por 60/bpm segundos", "[DeckSync]")
  {
      DeckSyncController::Grid grid;
      grid.bpm = 120.0;

      REQUIRE (DeckSyncController::calculatePhaseInBeats (grid, 0.0) == Approx (0.0));
      REQUIRE (DeckSyncController::calculatePhaseInBeats (grid, 0.25) == Approx (0.5));
      REQUIRE (DeckSyncController::calculatePhaseInBeats (grid, 0.5) == Approx (1.0));
  }

  TEST_CASE ("Fase dinamica interpola entre timestamps", "[DeckSync]")
  {
      DeckSyncController::Grid grid;
      grid.bpm = 120.0;
      grid.beatTimesSeconds = { 0.0, 0.5, 1.0 };

      REQUIRE (DeckSyncController::calculatePhaseInBeats (grid, 0.0) == Approx (0.0));
      REQUIRE (DeckSyncController::calculatePhaseInBeats (grid, 0.25) == Approx (0.5));
      REQUIRE (DeckSyncController::calculatePhaseInBeats (grid, 0.75) == Approx (1.5));
  }

  TEST_CASE ("Ajuste de fase fica dentro de meio beat", "[DeckSync]")
  {
      DeckSyncController::Grid master, slave;
      master.bpm = 120.0;
      slave.bpm = 120.0;

      // Master em 0.25 s (metade de um beat), escravo em 0.0 s.
      const auto offset = DeckSyncController::calculatePhaseOffsetSeconds (
          master, 0.25, slave, 0.0);

      REQUIRE (std::abs (offset) <= 0.25 + 1e-9);
      REQUIRE (offset != Approx (0.0));
  }
  ```

- [ ] **Step 2: Rodar e confirmar RED**

  Run:
  ```bash
  cmake --build Builds --config Debug --target djdeck_tests
  Builds/djdeck_artefacts/Debug/djdeck_tests.exe "[DeckSync]"
  ```
  Expected: falha de compilacao — `DeckSyncController.h` inexistente.

- [ ] **Step 3: Implementar a matematica**

  `Source/DeckSyncController.cpp`, com estas regras:

  - `calculateBpmMatchRatio`: `masterBpm / slaveOriginalBpm`; se qualquer BPM
    for `<= 0`, ou se o ratio ficar fora de `[0.5, 2.0]`, retorna `1.0`
    (sem alteracao de velocidade) — forcar um ratio absurdo estraga o audio.
  - `calculatePhaseInBeats`:
    - grade dinamica (`beatTimesSeconds.size() >= 2`): encontra o ultimo beat
      `<= posicao` e interpola linearmente entre ele e o seguinte;
    - grade linear: `posicao / (60 / bpm)`.
  - `calculatePhaseOffsetSeconds`: calcula
    `phaseDelta = masterPhase - slavePhase`, reduz ao intervalo
    `[-0.5, +0.5)` (subtraindo `round(phaseDelta)`) para escolher o ajuste
    **menor**, e converte de volta para segundos usando a duracao de beat do
    **escravo** (que e o deck que se move):
    `offset = phaseDelta * (60 / slaveBpm)`.
    Grade sem BPM valido -> retorna `0.0`.
  - `secondsToNextBeat`: para grade dinamica, primeiro timestamp maior que a
    posicao; para grade linear, `beatDuration - fmod(posicao, beatDuration)`.

- [ ] **Step 4: Rodar e confirmar GREEN**

  Run:
  ```bash
  cmake --build Builds --config Debug --target djdeck_tests
  Builds/djdeck_artefacts/Debug/djdeck_tests.exe "[DeckSync]"
  ```
  Expected: 5 test cases, 0 failures.

- [ ] **Step 5: Gate negativo + suite completa + commit**

  ```bash
  Builds/djdeck_artefacts/Debug/djdeck_tests.exe
  git add Source/DeckSyncController.h Source/DeckSyncController.cpp \
          tests/test_deck_sync.cpp CMakeLists.txt
  git commit -m "feat(sync): add pure BPM match and phase alignment math"
  ```

**Criterio de aceite da Etapa 4:** `[DeckSync]` verde, suite completa verde,
nenhuma mudanca de comportamento no app.

---

# Etapa 5 — Botões SYNC e MASTER funcionais

**Objetivo:** o usuario aperta SYNC no deck 2 e o deck 2 casa o BPM com o
deck 1; MASTER define quem e o master. Ainda **sem** ajuste fino de fase
(essa e a Etapa 6).

**Files:**
- Modify: `Source/DeckHeaderComponent.h`, `Source/DeckHeaderComponent.cpp`,
  `Source/DeckComponent.h`, `Source/DeckComponent.cpp`,
  `Source/MainComponent.h`, `Source/MainComponent.cpp`,
  `tests/test_deckheader.cpp`

**Interfaces:**
- Consumes: `DeckSyncController::calculateBpmMatchRatio` (Etapa 4).
- Produces:
  - `DeckHeaderComponent`: `void setSyncActive (bool);`,
    `void setMasterActive (bool);` — refletem o estado real no botao sem
    disparar o callback (usar `setToggleState (state, juce::dontSendNotification)`).
  - `DeckComponent`: `std::function<void (int deckId, bool enabled)> onSyncToggled;`
    e `std::function<void (int deckId, bool enabled)> onMasterToggled;`
    (espelham os callbacks do header para fora).
  - `DeckPlayer`: `double getEffectiveBpm() const` — BPM efetivo ja com o
    ratio de velocidade aplicado (`bpm * currentSpeed`), que e o valor que o
    master "transmite" ao escravo. (O `JogWheelComponent` ja tem um
    `getEffectiveBpm()` equivalente, mas baseado em `pitchPercent`, que hoje
    nunca e atualizado — ver a Etapa 5, que tambem liga o slider ao disco.)
  - `MainComponent`: mantem `int masterDeckId = 1;` e um handler
    `handleSyncToggled(int deckId, bool enabled)`.

- [ ] **Step 1: Escrever o teste RED dos setters do header**

  Em `tests/test_deckheader.cpp`:

  ```cpp
  TEST_CASE ("Deck header reflete estado de SYNC e MASTER sem emitir callback",
             "[DeckHeader]")
  {
      DeckHeaderComponent header (1, false);
      int syncCallbacks = 0;
      int masterCallbacks = 0;

      header.onSyncToggled = [&] (bool) { ++syncCallbacks; };
      header.onMasterToggled = [&] (bool) { ++masterCallbacks; };

      header.setSyncActive (true);
      REQUIRE (header.isSyncActive());
      REQUIRE (syncCallbacks == 0);

      header.setMasterActive (true);
      REQUIRE (header.isMasterActive());
      REQUIRE (masterCallbacks == 0);
  }
  ```

- [ ] **Step 2: Rodar e confirmar RED**

  Run:
  ```bash
  cmake --build Builds --config Debug --target djdeck_tests
  Builds/djdeck_artefacts/Debug/djdeck_tests.exe "[DeckHeader]"
  ```
  Expected: falha de compilacao — `setSyncActive` inexistente.

- [ ] **Step 3: Implementar os setters no header**

  Em `Source/DeckHeaderComponent.h`, adicionar:
  ```cpp
  void setSyncActive (bool active);
  void setMasterActive (bool active);
  ```
  Em `Source/DeckHeaderComponent.cpp`:
  ```cpp
  void DeckHeaderComponent::setSyncActive (bool active)
  {
      syncButton.setToggleState (active, juce::dontSendNotification);
  }

  void DeckHeaderComponent::setMasterActive (bool active)
  {
      masterButton.setToggleState (active, juce::dontSendNotification);
  }
  ```

- [ ] **Step 4: Espelhar os callbacks no DeckComponent**

  Em `Source/DeckComponent.h`, adicionar:
  ```cpp
  std::function<void (int deckId, bool enabled)> onSyncToggled;
  std::function<void (int deckId, bool enabled)> onMasterToggled;
  ```
  Em `Source/DeckComponent.cpp`, no construtor:
  ```cpp
  header.onSyncToggled = [this] (bool enabled)
  {
      if (onSyncToggled != nullptr)
          onSyncToggled (id, enabled);
  };

  header.onMasterToggled = [this] (bool enabled)
  {
      if (onMasterToggled != nullptr)
          onMasterToggled (id, enabled);
  };
  ```

- [ ] **Step 5: Implementar `getEffectiveBpm()` no DeckPlayer**

  Em `Source/DeckPlayer.h`:
  ```cpp
  double getEffectiveBpm() const { return bpm * currentSpeed; }
  ```
  `currentSpeed` e o ratio logico pedido (ja existe a partir da Etapa 3).

- [ ] **Step 6: Orquestrar no MainComponent**

  Em `Source/MainComponent.h`, adicionar:
  ```cpp
  int masterDeckId = 1;

  void handleMasterToggled (int deckId, bool enabled);
  void handleSyncToggled (int deckId, bool enabled);
  DeckPlayer* getDeckPlayer (int deckId) const;
  ```
  Em `Source/MainComponent.cpp`, no construtor, depois de criar os decks:
  ```cpp
  auto wireDeck = [this] (DeckComponent& deck)
  {
      deck.onMasterToggled = [this] (int deckId, bool enabled)
      {
          handleMasterToggled (deckId, enabled);
      };

      deck.onSyncToggled = [this] (int deckId, bool enabled)
      {
          handleSyncToggled (deckId, enabled);
      };
  };

  wireDeck (*deck1);
  wireDeck (*deck2);
  ```
  E as implementacoes:
  ```cpp
  DeckPlayer* MainComponent::getDeckPlayer (int deckId) const
  {
      return deckId == 1 ? deckPlayer1.get() : deckPlayer2.get();
  }

  void MainComponent::handleMasterToggled (int deckId, bool enabled)
  {
      if (! enabled)
          return;

      masterDeckId = deckId;

      // Exatamente um deck e master: desliga o MASTER do outro.
      if (DeckComponent* other = deckId == 1 ? deck2.get() : deck1.get())
          other->setMasterActive (false);
  }

  void MainComponent::handleSyncToggled (int deckId, bool enabled)
  {
      if (! enabled)
          return;

      auto* master = getDeckPlayer (masterDeckId);
      auto* slave  = getDeckPlayer (deckId);

      if (master == nullptr || slave == nullptr || master == slave)
          return;

      const auto masterBpm = master->getEffectiveBpm();
      const auto slaveBpm  = slave->getBpm();

      if (masterBpm <= 0.0 || slaveBpm <= 0.0)
          return;

      const auto ratio = DeckSyncController::calculateBpmMatchRatio (masterBpm, slaveBpm);

      if (ratio == 1.0)
          return;

      // O escravo segue o master. O Key Lock e ligado no escravo para que a
      // velocidade mude sem mexer no tom.
      slave->setSpeedMode (DeckPlayer::SpeedMode::keyLock);
      slave->setSpeed (ratio);

      // O slider de pitch do escravo passa a refletir o novo ratio.
      if (DeckComponent* slaveUi = deckId == 1 ? deck1.get() : deck2.get())
          slaveUi->setPitchPercent ((ratio - 1.0) * 100.0);
  }
  ```
  Para isso, `DeckComponent` precisa de `void setPitchPercent (double percent);`
  que atualize o `pitchSlider` **sem** disparar `sliderValueChanged`
  (`pitchSlider.setValue (percent, juce::dontSendNotification)`), evitando
  reentrada que sobrescreveria o ratio recem-aplicado. O mesmo metodo tambem
  deve chamar `jogWheel.setPitchPercent (percent)`, para o BPM exibido no
  centro do disco passar a refletir a velocidade real (hoje ele ignora o
  slider — ver a tabela de contexto).

  **Atencao a faixa do slider:** ele vai de -16% a +16%. Um BPM Match pode
  exigir um ratio fora dessa faixa (ex.: master 128 BPM, escravo 100 BPM ->
  ratio 1.28 = +28%). Decisao explicita da Etapa 5: **o slider nao limita o
  sync**. `setSpeed()` aceita ate 2.0x; o `pitchSlider` so e atualizado
  visualmente quando o valor cabe em -16%..+16%, e caso contrario o
  `setPitchPercent` deixa o slider no limite e registra um aviso no log.
  (Ampliar a faixa do slider para +50% e uma mudanca de UI/UX separada — ver
  "Riscos e limites conhecidos".)

- [ ] **Step 7: Rodar os testes e confirmar GREEN**

  ```bash
  cmake --build Builds --config Debug --target djdeck_tests
  Builds/djdeck_artefacts/Debug/djdeck_tests.exe "[DeckHeader]"
  Builds/djdeck_artefacts/Debug/djdeck_tests.exe
  ```
  Expected: tudo verde; nenhum caso novo deve aparecer sem `[DeckHeader]`.

- [ ] **Step 8: Build Release e commit**

  ```bash
  cmake --build Builds --config Release --target djdeck
  git add Source/DeckHeaderComponent.h Source/DeckHeaderComponent.cpp \
          Source/DeckComponent.h Source/DeckComponent.cpp \
          Source/DeckPlayer.h Source/DeckPlayer.cpp \
          Source/MainComponent.h Source/MainComponent.cpp \
          tests/test_deckheader.cpp
  git commit -m "feat(sync): wire SYNC and MASTER buttons to BPM matching"
  ```

**Criterio de aceite da Etapa 5:** `[DeckHeader]` verde; suite verde; no app,
apertar MASTER no deck 2 move o estado exclusive do master e apertar SYNC no
deck 1 ajusta a velocidade do deck 1 para o BPM efetivo do deck 2.

---

# Etapa 6 — Beat Sync (alinhamento de fase)

**Objetivo:** alem de casar o BPM, alinhar a **fase** dos beats, para os decks
tocarem "juntos" e nao so na mesma velocidade.

**Dependencia:** esta etapa usa a grade de beats. Enquanto o pipeline offline
(Beat This! + SQLite) nao existir, use a **grade linear** derivada do BPM
(`Grid` com `bpm` e `beatTimesSeconds` vazio) — o que alinha a fase contra uma
grade ideal de BPM constante. A grade dinamica real entra quando o plano
`.hermes/plans/2026-11-21_143343-offline-ml-beat-grid-sqlite.md` for
executado; a API ja foi desenhada para aceitar os dois casos.

**Unidade canonica — regra obrigatoria:** o modelo canonico `BeatGrid`
(offline, Task 2) persiste os tempos em **milissegundos** (`int64
beatTimesMs`), enquanto a posicao do deck e lida em **segundos**
(`transportSource.getCurrentPosition()`). A conversao acontece **na fronteira**,
em um unico ponto: `DeckPlayer` guarda o `BeatGrid` canonico e expoe uma
vista em segundos que o `DeckSyncController` consome. Nunca persistir nem
propagar milissegundos e segundos na mesma variavel — e a causa classica de
offset de fase de alguns milissegundos, que o usuario ouve como "flanger".

**Segunda fonte de erro de fase: a posicao AUDIVEL x a posicao do TRANSPORTE.**
`transportSource.getCurrentPosition()` devolve o *read head* do transporte
(`juce_AudioTransportSource.cpp:153-159`), adiantado em relacao ao audio que
sai da caixa. Esse lead e estrutural e igual nos dois decks, entao se cancela
na diferenca master-escravo. **O que nao se cancela e a latencia do motor de
Key Lock**, porque na Etapa 5 **so o escravo** entra em Key Lock (~150 ms).
Por isso esta etapa usa `getAudiblePositionInSeconds()` /
`getEngineLatencySeconds()` (Etapa 3) em vez das posicoes cruas do
transporte, e compensa o alvo do `setPosition()` pela latencia do escravo.
Sem essa compensacao, o aligning fica sistematicamente errado em ~150 ms —
exatamente o "flanger" que o Beat Sync existe para eliminar.

**Files:**
- Modify: `Source/DeckPlayer.h`, `Source/DeckPlayer.cpp`,
  `Source/MainComponent.h`, `Source/MainComponent.cpp`,
  `tests/test_deck_sync.cpp`

**Interfaces:**
- Consumes: `DeckSyncController::calculatePhaseOffsetSeconds` (Etapa 4).
- Produces:
  - `DeckPlayer::setBeatGrid (const BeatGrid&)` e
    `DeckPlayer::getBeatGrid() const` — guarda o modelo **canonico** da grade
    (o mesmo `BeatGrid` do plano offline, em ms). Enquanto o pipeline offline
    nao existir, um `BeatGrid` vazio (`mode = linear`, `bpm` do detector,
    `beatTimesMs` vazio) significa "grade linear pelo BPM".
    A vista em segundos usada pelo `DeckSyncController` e derivada do
    `BeatGrid` no ponto de uso — nao e armazenada em paralelo.
  - `MainComponent::applyPhaseAlignment(int slaveDeckId)` — chamado apos o
    BPM Match.

- [ ] **Step 1: Escrever o teste RED da grade no deck**

  Em `tests/test_deck_sync.cpp`:
  ```cpp
  TEST_CASE ("Grid linear e usada quando nao ha timestamps", "[DeckSync]")
  {
      DeckSyncController::Grid grid;
      grid.bpm = 128.0;

      REQUIRE_FALSE (grid.isDynamic());
      REQUIRE (grid.isValid());
      REQUIRE (DeckSyncController::secondsToNextBeat (grid, 0.0) == Approx (60.0 / 128.0));
  }

  TEST_CASE ("Grid dinamica e detectada por timestamps", "[DeckSync]")
  {
      DeckSyncController::Grid grid;
      grid.bpm = 128.0;
      grid.beatTimesSeconds = { 0.0, 0.46875, 0.9375 };

      REQUIRE (grid.isDynamic());
      REQUIRE (grid.isValid());
  }
  ```

- [ ] **Step 2: Rodar e confirmar GREEN** (a API ja existe desde a Etapa 4)

  ```bash
  cmake --build Builds --config Debug --target djdeck_tests
  Builds/djdeck_artefacts/Debug/djdeck_tests.exe "[DeckSync]"
  ```

- [ ] **Step 3: Guardar a grade no DeckPlayer**

  Em `Source/DeckPlayer.h`:
  ```cpp
  #include "BeatGrid.h"

  void setBeatGrid (const BeatGrid& grid) { beatGrid = grid; }
  const BeatGrid& getBeatGrid() const { return beatGrid; }
  double getBpm() const { return bpm; }
  ```
  Em `Source/DeckPlayer.cpp`:
  ```cpp
  void DeckPlayer::setBeatGrid (const BeatGrid& grid)
  {
      beatGrid = grid;
  }
  ```
  Nota: se o plano offline ainda nao tiver sido executado (o `Source/BeatGrid.h`
  nao existe), a Etapa 6 fica **bloqueada** — e o certo. Nao criar um segundo
  tipo de grade so para destravar: seria exatamente o tipo de duplicacao que
  o plano offline existe para evitar.

- [ ] **Step 4: Implementar o alinhamento de fase no MainComponent**

  Em `Source/MainComponent.h`:
  ```cpp
  void applyPhaseAlignment (int slaveDeckId);
  ```
  Em `Source/MainComponent.cpp`:
  ```cpp
  void MainComponent::applyPhaseAlignment (int slaveDeckId)
  {
      auto* master = getDeckPlayer (masterDeckId);
      auto* slave  = getDeckPlayer (slaveDeckId);

      if (master == nullptr || slave == nullptr || master == slave)
          return;

      // Converte o modelo canonico (ms) para a vista transitoria (s) uma unica
      // vez, na fronteira.
      const auto toView = [] (const DeckPlayer* deck)
      {
          DeckSyncController::Grid view;
          view.bpm = deck->getBpm();

          const auto& canonical = deck->getBeatGrid();

          if (canonical.mode == BeatGridMode::dynamic)
          {
              view.beatTimesSeconds.ensureStorageAllocated (canonical.beatTimesMs.size());

              for (auto ms : canonical.beatTimesMs)
                  view.beatTimesSeconds.add ((double) ms / 1000.0);
          }

          return view;
      };

      const auto masterGrid = toView (master);
      const auto slaveGrid  = toView (slave);

      // USA A POSICAO AUDIVEL, nao a do transporte. Sem isso o aligning fica
      // sistematicamente errado: o `getCurrentPosition()` e o read head do
      // transporte (adiantado), e o escravo tem uma latencia de motor
      // (~150 ms) que o master nao tem — so o escravo entra em Key Lock.
      // O erro apareceria como "flanger", que e exatamente o defeito que o
      // Beat Sync existe para eliminar.
      const auto masterAudible = master->getAudiblePositionInSeconds();
      const auto slaveAudible  = slave->getAudiblePositionInSeconds();

      const auto offset = DeckSyncController::calculatePhaseOffsetSeconds (
          masterGrid, masterAudible,
          slaveGrid,  slaveAudible);

      if (offset == 0.0)
          return;

      // `setPosition()` define a posicao do TRANSPORTE (read head), nao do
      // audio audivel. Para que o audio audivel do escravo fique no alvo, o
      // alvo do transporte precisa ser o alvo audivel SOMADO a latencia do
      // motor do escravo — que ja e a latencia **da taxa corrente** do
      // escravo (medida, ver Etapa 2).
      const auto targetAudible = slaveAudible + offset;
      const auto targetTransport = targetAudible + slave->getEngineLatencySeconds();

      slave->setPosition (juce::jmax (0.0, targetTransport));
  }
  ```
  Chamar `applyPhaseAlignment (deckId)` no fim de `handleSyncToggled`, depois
  do BPM Match.

  **O alvo e recalculado do zero a cada aperto — nao e um delta acumulado.**
  `offset` vem da diferenca de fase entre as **duas** grades, e `targetAudible`
  e derivado da posicao audivel **atual** do escravo mais esse offset. Como
  as duas posicoes sao lidas de novo a cada aperto, o resultado e um alvo
  absoluto coerente com o grid: apertar SYNC duas vezes nao acumula desvio
  (ele re-converge para o mesmo ponto do grid). Se fosse somado a um offset
  guardado em membro, cada aperto acumularia erro — que e o defeito classico
  de um "sync" que sai de ponto apos varias repeticoes.

  **Nota honesta de qualidade:** `setPosition()` durante a reproducao produz um
  salto audivel. Por isso o ajuste e limitado a **meio beat** (garantia da
  Etapa 4) e so acontece quando o usuario aperta SYNC — nunca de forma
  continua. Um "sync lock" com correcao continua de deriva fica para uma
  etapa futura, junto com o pitch-nudge suave.

- [ ] **Step 5: Rodar a suite e confirmar GREEN**

  ```bash
  cmake --build Builds --config Debug --target djdeck_tests
  Builds/djdeck_artefacts/Debug/djdeck_tests.exe
  ```

- [ ] **Step 6: Build Release e commit**

  ```bash
  cmake --build Builds --config Release --target djdeck
  git add Source/DeckPlayer.h Source/DeckPlayer.cpp \
          Source/MainComponent.h Source/MainComponent.cpp tests/test_deck_sync.cpp
  git commit -m "feat(sync): align beat phase after BPM match"
  ```

**Criterio de aceite da Etapa 6:** suite verde; ao apertar SYNC, os dois decks
passam a andar com o mesmo BPM e a fase dentro de meio beat. **A verificacao
manual da Etapa 7 (beats coincidindo, sem flanger, e estavel em tres
apertos) e o criterio que realmente fecha esta etapa** — a suite so prova a
aritmetica, nao o resultado audivel.

---

# Etapa 7 — Documentacao e release

**Files:**
- Modify: `docs/ROADMAP.md`, `docs/DOCUMENTACAO_LAYOUT_UI.md`, `README.md`,
  `CHANGELOG.md`

- [ ] **Step 1: Atualizar o ROADMAP**

  - Marcar "logica de interpolacao (pitch e afinacao)" como concluida, com a
    nota: "Key Lock via Signalsmith Stretch (MIT), time-stretching em tempo
    real com pitch preservado".
  - Registrar a hierarquia de sync: MASTER -> SYNC -> BPM Match -> Beat Sync,
    e que o ajuste de fase e limitado a meio beat e ocorre sob comando.

- [ ] **Step 2: Atualizar a documentacao de layout**

  Em `docs/DOCUMENTACAO_LAYOUT_UI.md`, na secao do cabecalho do deck (7.1),
  documentar que SYNC e MASTER agora sao funcionais e descrevem o
  comportamento observavel (SYNC casa o BPM e alinha a fase; MASTER define o
  deck de referencia).

- [ ] **Step 3: Atualizar README e CHANGELOG**

  Registrar: motor de Key Lock, suporte a sync entre decks, e a dependencia
  MIT do Signalsmith.

- [ ] **Step 4: Verificacao final**

  ```bash
  cmake --build Builds --config Debug --target djdeck_tests djdeck
  Builds/djdeck_artefacts/Debug/djdeck_tests.exe
  cmake --build Builds --config Release --target djdeck
  ```
  Executar o Release, carregar duas faixas com BPMs diferentes, apertar
  MASTER no deck 2 e SYNC no deck 1, e confirmar que o BPM exibido do deck 1
  passa a acompanhar o do deck 2 e que o audio nao estala.

  **Verificacao do alinhamento de fase (a mais importante desta etapa):**
  com as duas faixas em fase (apos o SYNC), o "batida" dos dois decks tem de
  soar junto. Como ver:
  1. Use duas faixas com BPM **igual** (ex.: 120 e 120) e um kick bem marcado.
     Aperte SYNC e **nao** ajuste o pitch manualmente.
  2. Ouve os dois decks juntos: os kicks precisam coincidir, sem
     "batida batendo de lado" (flanger).
  3. Repita com o master e o escravo em sample rates de arquivo diferentes
     (44.1 kHz e 48 kHz). **Medido:** o lead do transporte e o mesmo em
     iguais (11.18 ms) para 44.1 kHz e 48 kHz a 1.00x, mas cresce com a
     velocidade (13.03 ms a 1.16x). Se os kicks destoarem aqui mas
     coincidirem no caso 1, o problema e o lead em SEGUNDOS (que deve ser
     igual) multiplicado pelo fator de velocidade — e a correcao por taxa
     precisa entrar antes de considerar a etapa concluida.
  4. Aperte SYNC **tres vezes** seguidas: o resultado deve ser o mesmo
     (o alvo e recalculado do zero, sem acumular desvio).
  5. **Verificar o silencio com Key Lock ligado:** carregue uma faixa com
     intro ou gap em silencio digital e confirme que nao ha clique, corte
     nem repeticao de audio quando o som volta. O Signalsmith tem um
     "silence mode" (`signalsmith-stretch.h:240-271`) que se repete ao
     detectar energia abaixo de `noiseFloor = 1e-15`; o efeito no app
     **nao foi medido** e precisa ser observado aqui antes de dar a
     funcionalidade por concluida.

- [ ] **Step 5: Commit e tag**

  ```bash
  git add docs/ROADMAP.md docs/DOCUMENTACAO_LAYOUT_UI.md README.md CHANGELOG.md
  git commit -m "docs: describe Key Lock and deck synchronization"
  git tag -a v0.6.0 -m "Key Lock (Signalsmith Stretch) e sync entre decks"
  ```

---

## Sequencia e reversibilidade

| Etapa | Entrega | Depende de | Reversivel isoladamente |
|---|---|---|---|
| 1 | Dependencia + motor de time-stretch testado | — | sim (remove os arquivos e o bloco CMake) |
| 2 | Prova de qualidade do motor **+ medicao da latencia** | 1 | sim (so testes) |
| 3 | Key Lock no `DeckPlayer` (com posicao audivel e latencia expostas) | 1, 2 | sim (reverte para resampling) |
| 4 | Matematica de BPM Match / Beat Sync | — | sim (so arquivos novos) |
| 5 | Botoes SYNC / MASTER funcionais | 3, 4 | sim |
| 6 | Alinhamento de fase | 4, 5 | sim |
| 7 | Documentacao + release | 1-6 | — |

**Cada etapa e um commit isolado.** Se uma etapa der problema, da um `git
revert <commit>` e o app volta exatamente ao estado anterior — nenhuma etapa
depende de estado parcial da anterior.

---

## Riscos e limites conhecidos

- **Latencia do motor de Key Lock — e ela DEPENDE da taxa.** Medido em
  44100 Hz com `splitComputation=true`: `inputLatency = 2646` (60 ms) e
  `outputLatency = 3969` (90 ms; +1 intervalo por causa do
  `splitComputation`). O atraso total **no dominio do arquivo** e
  `inputLatency + taxa * outputLatency`:

  | taxa | 1.00 | 1.16 | 0.86 | 1.50 | 0.50 |
  |---|---|---|---|---|---|
  | latencia (samples) | 6615 | 7250 | 6059 | 8600 | 4630 |
  | em ms | 150 | 164 | 137 | 195 | 105 |

  A formula casou com a medicao em 8 configuracoes (erro <= 2 samples). O
  `DeckPlayer::getPositionInSeconds()` reflecte o **transporte** (read head),
  nao o que se ouve.
  - **Para o Beat Sync (Etapa 6) isso e tratado:** o alinhamento usa
    `getAudiblePositionInSeconds()` e `getEngineLatencySeconds()`, e o alvo
    do `setPosition()` e compensado pela latencia **da taxa corrente** do
    escravo. Sem essa correcao o aligning ficaria sistematicamente errado
    em ~150 ms — audivel como "flanger".
  - **O erro de usar latencia fixa:** `inputLatency + outputLatency` (6615)
    so vale a taxa 1.0. Compensar com esse valor fixo erraria em ate
    14 ms no dominio do arquivo a 1.16x — suficiente para as batidas
    soarem "de lado".
- **Silence mode do Signalsmith.** O header (`signalsmith-stretch.h:240-271`)
  detecta energia abaixo de `noiseFloor = 1e-15` e, apos 2 blocos de
  silencio, entra em um modo especial que **repete a entrada** (copia com
  wrap) em vez de processar. Isso foi observado empiricamente: uma medicao
  com trem de impulsos (silencio entre eles) produziu leituras absurdas,
  porque o motor repetia os blocos silenciosos.
  - **Consequencia para o app:** uma faixa com silencio digital entre
    pulsos (intro silenciosa, gap) pode fazer o motor sair do modo normal.
    O efeito real (clique? corte?) **nao foi medido** e precisa de teste
    especifico antes de qualquer mudanca. Registrar na Etapa 7 como
    observacao a verificar.
  - **Consequencia para os testes:** todo teste de audio do motor precisa
    de uma portadora continua (energia sempre acima do `noiseFloor`), senao
    a medicao e corrompida. Ja e o caso do teste de impulso da Etapa 2.
  - **Para a UI (waveform, grade, cursor) nao e tratada:** a Etapa 3 entrega
    o motor **sem** compensar a latencia no desenho. Deslocar a leitura da
    waveform e do grid pela latencia e trabalho separado, a ser planejado
    depois de medir o valor real no app.
  - **O lead de read-ahead do transporte** (`getCurrentPosition()` vs. o que
    sai da caixa) e estrutural e igual nos dois decks, entao se cancela na
    diferenca master-escravo. E o que o lead for desigual (ex.: decks em
    sample rates diferentes), o aligning precisa de uma compensacao
    adicional — a verificar em teste manual (Etapa 7).
- **Transicao vinyl -> Key Lock em pleno uso.** Trocar de modo durante a
  reproducao pode estalar, porque o estado do STFT e do resampler nao coincide.
  A mitigacao da Etapa 3 e resetar o motor que entra; um crossfade de ~10 ms
  entre os dois caminhos seria mais polido (etapa futura).
- **BPM Match com grade linear.** Sem os timestamps do Beat This!, o
  alinhamento de fase usa uma grade ideal de BPM constante. Se a faixa real
  tem variacao de andamento, o ajuste fica imperfeito ate o pipeline offline
  existir.
- **Sincronizacao continua (sync lock).** Nao ha correcao automatica de
  deriva ao longo da faixa; o alinhamento acontece sob comando. O
  "pitch-nudge" suave (como no Rekordbox) e etapa futura.
- **Orcamento de CPU.** Duas decks com Key Lock ligado dobram o custo do
  STFT. `splitComputation=true` evita picos, mas a medicao real de CPU em
  Release ainda nao foi feita. Medir antes de decidir o preset definitivo
  (`presetDefault` vs `presetCheaper`).
- **Licenca.** MIT exige que o aviso de copyright acompanhe as copias do
  codigo; o arquivo `third_party/signalsmith/LICENSE.txt` cobre isso. A
  dependencia do `Signalsmith Linear` (0.6.4) tambem e MIT e vem via
  `FetchContent`.

---

## Fontes

- Signalsmith Stretch 1.4.0: https://github.com/Signalsmith-Audio/signalsmith-stretch
  (tag `1.4.0`, commit `a670068d9aeb64913331d5cc29337b19a457a7df`) — header
  `signalsmith-stretch.h`, `README.md`, `LICENSE.txt`, `CMakeLists.txt`.
  **Como verificar a tag:** `git ls-remote --tags
  https://github.com/Signalsmith-Audio/signalsmith-stretch.git` lista `1.0.0`
  a `1.4.0` (confirmado em 2026-11-21). Um clone com `--depth 1` **nao traz
  as tags** e pode dar a impressao de que elas nao existem — use
  `git ls-remote` (ou um `git fetch` explicito da tag), nao a ausencia de
  tags no clone local.
- Signalsmith Linear 0.6.4: https://github.com/Signalsmith-Audio/linear
- JUCE 9.0.5 (fontes locais em `Builds/_deps/juce-src`):
  `juce_ResamplingAudioSource.h/.cpp`, `juce_AudioTransportSource.h/.cpp`,
  `juce_SmoothedValue.h`, `juce_Atomic.h`, `juce_Button.h`.
- Codigo do projeto: `Source/DeckPlayer.h/.cpp`, `Source/DeckComponent.h/.cpp`,
  `Source/DeckHeaderComponent.h/.cpp`, `Source/MainComponent.h/.cpp`,
  `CMakeLists.txt`.

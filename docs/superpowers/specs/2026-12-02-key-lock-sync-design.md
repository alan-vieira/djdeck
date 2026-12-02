# Key Lock (motor de tempo) + SYNC/MASTER verdadeiro — Design

> **Data:** 2026-12-02
> **Estado:** aprovado pelo utilizador (2026-12-02) — âmbito: **API-only**, sem botão novo
> **Plano de implementação:** `.hermes/plans/2026-12-02_112950-key-lock-sync.md`
> **Plano de origem (envelhecido):** `.hermes/plans/2026-11-21_201500-key-lock-and-deck-sync.md` — re-escopado abaixo

---

## 1. Objectivo

Entregar o **motor de Key Lock** (tempo muda, pitch intacto) e fazer o **SYNC/MASTER
funcionar de verdade**: o deck escravo passa a seguir o mestre com uma razão que pode
exceder os ±16% que hoje truncam o comando.

Dois itens do ROADMAP fecham com esta entrega: *Key Lock / Master Tempo* e *interpolação
com duração constante* (hoje o pitch é alterado por resampling simples, que desloca a
duração).

## 2. Âmbito

**Dentro:** motor de time-stretch, modo Key Lock no `DeckPlayer`, matemática de sync,
SYNC/MASTER funcionais.

**Fora (decidido):**

- **Botão KEY no cabeçalho** — não existe nó no Figma e a regra do projecto é não inventar
  geometria fora do Figma. O modo fica activável por API; o botão entra num ciclo
  posterior, com o nó.
- **Alinhamento contínuo de fase** — a matemática entra testada; o acompanhamento
  automático fica para o ciclo B (v0.7.9).
- Hot cue persistente, colunas BPM/Tom, segunda saída, fonte customizada, espectro — ciclo C.

## 3. Delta face ao plano de 2026-11-21

O plano original foi escrito sobre `main @ 9e5fed6`. Hoje há sete releases por cima.

| Premissa do plano | Estado hoje | Delta |
|---|---|---|
| "SYNC/MASTER existem mas **ninguém** os conecta" | Ambos ligados na v0.7.3 (`MainComponent.cpp:190,222`) | **obsoleto** |
| "O caminho **activo** é `DeckPlayer::detectBpm`" | Removido na v0.7.7 (D5) | **obsoleto** |
| "a grade de beats é só `BeatMarker`; o `BeatGrid` canónico está *especificado*" | `BeatGrid` existe (`beatTimesMs`, `firstDownbeatMs`) | **entregue** — desbloqueia a fase |
| "o `CMakeLists` lista ficheiros à mão no `djdeck_tests`" | Todos os 41 `.cpp` do produto já entram | **entregue** |
| `DeckPlayer` com resampling; `setSpeed` limitado a 0,01–2,0× | Confirmado (`DeckPlayer.cpp:48,319`) | **mantém** |
| Sem `juce::PhaseVocoder`; `juce::Atomic<double>` não garantido | Confirmado | **mantém** |
| Sem dependência `signalsmith`; sem nó no Figma para KEY | Confirmado | **mantém** |

**Consequências:** a Etapa 5 do plano original está meio feita (o MASTER já decide quem é o
mestre; o SYNC já faz um *match* one-shot truncado a ±16%); a Etapa 6 ganhou o
pré-requisito. O plano é re-escopado, não reimplementado.

## 4. Arquitectura

Três peças, cada uma testável isoladamente.

### 4.1 `TimeStretchAudioSource` (novo) — `Source/TimeStretchAudioSource.{h,cpp}`

Wrapper JUCE do **Signalsmith Stretch 1.4.0** (MIT, header-only; entra por
`FetchContent`). Envolve uma `juce::AudioSource&` e devolve o mesmo número de samples que
pede.

Contrato do Signalsmith (verificado empiricamente em 2026-11-21 e confirmado no header
oficial):

- `playbackRate = inputSamples / outputSamples` — para 1,16× consomem-se 116 samples de
  entrada para produzir 100 de saída;
- o pitch **não** se move com a velocidade (440 Hz dentro, 440 Hz fora a 1,16×);
- o resto fraccionário do arredondamento **tem de ser acumulado** entre blocos, senão a
  taxa média deriva;
- a latência **depende da taxa**: `latencia_no_dominio_do_ficheiro = inputLatency + taxa ×
  outputLatency` (medido a 44100 Hz, `splitComputation=true`: `inputLatency = 2646`,
  `outputLatency = 3969`).

Interface pública:

```cpp
class TimeStretchAudioSource : public juce::AudioSource
{
public:
    explicit TimeStretchAudioSource (juce::AudioSource& inputToUse);
    void prepareToPlay (int samplesPerBlockExpected, double sampleRate) override;
    void releaseResources() override;
    void getNextAudioBlock (const juce::AudioSourceChannelInfo&) override;

    void setPlaybackRate (double rate);
    double getPlaybackRate() const noexcept;
    void resetForSeek();

    int getInputLatencySamples() const;
    int getOutputLatencySamples() const;
    int getLatencyInFileSamples (double rate) const;   // inputLatency + taxa × outputLatency
};
```

Regras de implementação (do plano original, confirmadas):

- **sem alocação no callback** — buffers pré-alocados em `prepareToPlay()`;
- entrada e saída **não podem ser o mesmo ponteiro**;
- puxar a entrada em **chunks fixos** (FIFO interno), nunca "o dobro do pedido": pedir ao
  transporte um bloco variável obriga o `ResamplingAudioSource` interno do
  `AudioTransportSource` a reallocar dentro do callback de áudio (clique);
- preparar o transporte **depois** do `resampleSource.prepareToPlay()`, para o bloco
  preparado não voltar ao tamanho nominal.

### 4.2 `DeckPlayer` — modo de velocidade — `Source/DeckPlayer.{h,cpp}`

```cpp
enum class SpeedMode { vinyl, keyLock };
```

Duas fontes **paralelas** do mesmo `transportSource`:

- `resampleSource` — modo vinyl: o pitch sobe com a velocidade (comportamento actual);
- `timeStretchSource` — modo key lock: o pitch fica intacto.

**Só uma é chamada por bloco.** Nunca os dois: o sinal passaria por dois estágios de
velocidade.

Superfície pública nova:

```cpp
void setSpeedMode (SpeedMode mode);
SpeedMode getSpeedMode() const noexcept;
double getSpeed() const;              // razão lógica (fonte de verdade)
double getEffectiveBpm() const;       // bpm × getSpeed()
void setSpeedTrim (double percent);   // trim do slider, relativo à base
double getEngineLatencySeconds() const;
```

**Dois nomes novos no limite GUI/produto** (introduzidos pela Etapa A5 do plano):

- `DeckComponent::applySpeedRatio (double ratio, bool keyLock)` — o caminho de comando
  externo (o sync). **Não** mexe no slider: o slider é o trim manual.
- `JogWheelComponent::setEffectiveBpm (double)` — o jog passa a receber o BPM efectivo do
  player em vez de o calcular a partir do valor do slider.

### 4.3 `DeckSyncController` (novo) — matemática pura — `Source/DeckSyncController.{h,cpp}`

Sem áudio, sem GUI, sem JUCE (só `double`). Testável sem ecrã.

```cpp
struct SyncRatio
{
    double ratio = 1.0;      // clamp a [0.01, 2.0]
    bool   clamped = false;  // a razão pedida estava fora dos limites
};

class DeckSyncController
{
public:
    static SyncRatio matchBpm (double slaveBpm, double masterBpm);
    static double   alignPhaseSeconds (double slaveBpm, double masterBpm,
                                       double slavePositionSeconds,
                                       double masterPositionSeconds);
};
```

## 5. Decisões ASSINALADAS (onde havia alternativa)

### 5.1 O slider de pitch passa a ser um **trim relativo** à base

**Alternativa descartada:** slider absoluto — o comando externo comanda a razão real e o
slider trunca em silêncio a ±16%, deixando de mostrar o valor real.

Com trim relativo, a base é 1,0 normally e a razão do sync quando sincronizado; o slider
(±16%) é um ajuste fino por cima. Um toque no slider deixa de cancelar o sync sem querer,
e o slider deixa de mentir quando o sync comanda fora da sua faixa.

### 5.2 Velocidade e BPM efectivo vivem no **player**, nunca no slider

`DeckPlayer::getSpeed()` e `DeckPlayer::getEffectiveBpm()` são a fonte de verdade. O jog
lê o valor do player; o slider é um *input*. (Hoje o BPM efectivo é calculado pelo jog a
partir do valor do slider — o que mente quando o comando vem de fora.)

### 5.3 O SYNC comanda o escravo em **key lock**

Sem isto, o SYNC volta a ser o *one-shot* de ±16% que é hoje: o pitch sobe e a faixa fica
inalinhada. O modo fica activável por API (âmbito API-only).

## 6. Fluxo de dados

```
MASTER (botão já existe) → DeckMasterState (já existe) → applyMasterState()
                                                             │
SYNC (botão já existe) ─────────────────────────────────────┤
                                                             ▼
                            DeckSyncController::matchBpm (escravo, mestre)
                                                             │
                                                             ▼
                         escravo->setSpeedMode (keyLock) + setSpeed (ratio)
                                                             │
                                                             ▼
                              DeckPlayer: base × trim → currentSpeed
                                                             │
                   ┌─────────────────────────┴─────────────────────────┐
                   ▼                                                   ▼
        resampleSource (vinyl)                          timeStretchSource (key lock)
                   └─────────────────────────┬─────────────────────────┘
                                             ▼
                                   getEffectiveBpm() → jog
```

## 7. Erros e limites

| Situação | Comportamento |
|---|---|
| Mestre sem BPM (`<= 0`) | o sync não faz nada (como hoje) |
| Escravo sem BPM (`<= 0`) | o sync não faz nada |
| Razão fora de 0,01–2,0× | trunca e marca `clamped = true`; registo no log |
| Motor que não inicializa | queda para o modo vinyl + registo — nunca rebenta |
| MASTER no mesmo deck que o escravo | no-op |
| Sem mestre definido | nenhum deck segue o outro (já implementado) |

## 8. Testes

| Ficheiro | Cobre |
|---|---|
| `tests/test_time_stretch.cpp` (novo) | contrato de samples; precisão da taxa com resto acumulado; **pitch intacto** (440 Hz dentro → 440 Hz fora a 1,16×); latência por impulso |
| `tests/test_deck_sync_controller.cpp` (novo) | `matchBpm` (razão, clamps, casos-limite); `alignPhaseSeconds` |
| `tests/test_deckplayer_keylock.cpp` (novo) | modo key lock no deck; `getEffectiveBpm()`; latência do motor compensada na posição audível; trim relativo |
| `tests/test_deck_sync.cpp` (existe) | **não mexer** — é a latência do transporte, outro assunto |

**TDD em todas as etapas**: teste RED primeiro, visto a falhar pelo motivo certo, depois
implementação mínima. Para as etapas de DSP, a prova é **por áudio** (impulso/probe), nunca
por leitura de código.

## 9. Gates (por etapa, antes de qualquer commit)

1. `cmake --build Builds --config Debug --target djdeck djdeck_tests` + suite completa verde
2. `cmake --build Builds --config Release --target djdeck djdeck_tests` + suite completa verde
3. suite com `DJDECK_TEST_FORCE_SYNTHETIC=1`
4. configure com `-DDJDECK_ENABLE_TESTS=OFF` → exit 0
5. `git diff --check` limpo
6. **zero warnings** em Debug e Release

## 10. Execução e release

Sete etapas, cada uma um commit, **reversíveis isoladamente** (`git revert`):
A0 docs → A1 dependência+motor → A2 prova de qualidade → A3 Key Lock no player →
A4 matemática → A5 SYNC/MASTER → A6 docs+release **v0.7.8**.

Versão em `CMakeLists.txt` **e** `Source/Main.cpp`, juntas. Tag, GitHub Release, e
**leitura do estado remoto de volta** antes de dizer que está publicado.

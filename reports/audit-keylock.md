# Auditoria de Key Lock — djdeck vs rekordbox 6.6.8

Árvore: `D:\Documentos\MAIN\05_WORK\Projetos\Dev\djdeck`
HEAD: `517e78f` (docs) · correccão sob auditação: `51d3187` "fix: mexer no pitch nao desloca a fase dentro da grade"
Data da auditoria: 2026-12-08
Método: leitura do código da árvore actual + execução dos testes já compilados. Não foi compilado nem editado nada em `Source/` nem em `tests/`.
Especificação: `reports/rekordbox-mecanismos-internos-668.md`, §6 (l.300-322), §13.4 (l.768-784), §12.6 (l.694-702), §10 (l.1050-1058).
Ordem de evidência usada: código > testes > ROADMAP/CHANGELOG.

> **Aviso de evidência (importante):** o binário apontado no task, `Builds/Debug/djdeck_tests.exe`, tem timestamp `2026-12-07 19:54` e é ANTIGO face a `Source/DeckPlayer.cpp` (12-08 14:06) e `tests/test_deckplayer_pitch_grid.cpp` (12-08 13:01). Correr `Debug` dá 324 casos / 131 587 asserções e **não contém** os testes de pitch na grade (0 resultados para "pitch nao desloca"). O binário actual é `Builds/Release/djdeck_tests.exe` (12-08 14:10): 327 casos / 131 597 asserções, exit 0. Todos os números de sucessos abaixo são do Release.

---

## 1. Estado actual

O djdeck tem um Key Lock real e não é um falso: `DeckPlayer::SpeedMode::keyLock` (`Source/DeckPlayer.h:98`) escolhe em `getNextAudioBlock` (`Source/DeckPlayer.cpp:62-70`) o `TimeStretchAudioSource`, um wrapper do Signalsmith Stretch 1.4.0 (`Source/TimeStretchAudioSource.cpp:28,42`) que envolve o mesmo `AudioTransportSource` e nunca o `resampleSource` de pitch, de modo que o sinal nunca passa por dois estágios de velocidade. A latência do motor é medida e depende da taxa (`Source/DeckPlayer.cpp:580-602`, fórmula `latência(R) = inputLatency + R × outputLatency`), e a posição audível desconta a latência da taxa **actual** (`Source/DeckPlayer.cpp:610-638`), com o pré-roll pendente tratado à parte (`:653-670`). A correção `51d3187` está **completa nesse caminho** e é coberta por `tests/test_deckplayer_pitch_grid.cpp`; os resíduos são de cobertura e de precisão, não de lógica principal: a troca de motor continua a usar a taxa alvo para o lado "de antes" (`:410-411`), a rampa é um passo por bloco e não 20 ms (`Source/TimeStretchAudioSource.cpp:195-204`), e não existe teste de seek nem de pitch ponta a ponta com o key lock ativo.

Resumo do que está certo, em números medidos a 44,1 kHz (`split=true`, `inputLatency=2646`, `outputLatency=3969`): R=1,00 → 6615 amostras = 150,0 ms; R=1,16 → 7250 = 164,4 ms; R=0,86 → 6059 = 137,4 ms; R=1,50 → 8600 = 195,0 ms. A diferença 1,00→1,16 é 635 amostras = **14,4 ms** de ficheiro, que a 120 BPM são 2,9% de uma batida de 500 ms.

---

## 2. Mecanismo do rekordbox aplicável, com os números

### 2.1 Dois mecanismos, não um (§6, l.300-322)

| Nome | Símbolos no rekordbox | O que faz |
|---|---|---|
| **Key Lock** (verdadeiro) | `isProcessingSimpleKeyLock`, `isExhaustedKeyLockBuffer` em `StretchablePlayerState`, `StretchableAudioSource`, `DjPlayerUnitState`, `f2dsp::TimeStretchManager`, `editfrw::EditPlayerUnit` | **time-stretch** para preservar o tom quando a velocidade muda — DSP FGPR (§5) |
| **Semitone / KeyShift** | `execShiftPlayKeySemitone`, `shiftPlayKeySemitone`, `StretchablePlayerCore::execSetMasterTempo` | **pitch shift** — muda o tom, não o tempo |

Cadeias separadas:

```
Key Lock:  StretchBehavior::updateTimeStretchMode → doSetStretchMode → TimeStretchManager
SEMITONE:  StretchablePlayerCore::execShiftPlayKeySemitone → StretchableAudioSource::shiftPlayKeySemitone
           (dsp::PitchSimpleCrossFade::prepareSimpleToSimple / writeCrossFadeData e
            dsp::PitchTimeStretchFGPR quando há alteração de tempo simultânea)
```

Ponte entre os dois (é assim que sync e key lock partilham o motor): `StretchBehavior::convertSemitoneDiff` e `DjPlayerUnitState::getDiffSemitoneOnTempoRatio`, que convertem diferença de semitons em ratio de tempo. Re-acerto de tom no playback: `StretchablePlayerCore::execSetMasterTempoType` + `doSetMasterTempoTypeTask`, evento `onDiffSemitoneOnTempoRatioChangedTask`.

**Mapeamento para o djdeck:** o `KeyLockButton` (`Source/KeyLockButton.cpp:19-38`, tooltip em `:15`) mapeia para o Key Lock verdadeiro (time-stretch), não para semitons — a distinção do §6 está respeitada. O djdeck não tem caminho de semitons; ver lacuna L5.

### 2.2 Constantes do time-stretch (§13.4, l.768-784)

```
dVar29 = ABS(diff) + *(double *)(param_1 + 0x28);        // acumulador fraccionário
if (dVar29 <= 1.0001) { *(double *)(param_1 + 0x28) = snap; dVar29 = 1.0; }
else { dVar29 = dVar29 - (dVar29 - 1.0) * 0.0625; }       // relaxa 1/16 para 1.0
if (1.0 <= dVar29) { do { dVar29 = dVar29 - 1.0; ... } }  // consome unidades inteiras
```

| Constante | Valor | Papel no rekordbox |
|---|---|---|
| `1.0001` | tolerância de snap | se a posição está a 0,01% de um inteiro, **encaixa** |
| `0.0625` | 1/16 | factor de relaxamento do excesso |
| `0.001953125` | 2^-9 = 1/512 | passo relacionado com o buffer de 512 |
| `0.004999999888241291` | 0,005 (float32) | tolerância de 0,5% |
| `0.01`, `0.05` | limiares | decisão |
| **±8** | `TimeStretchFGPR` | **clamp de semitons** |

Além disso, §13.4 fixa BPM mínimo aceite = **40,0** (`BPMManager::0x1712a70`: `*pdVar2 <= 40.0 && *pdVar2 != 40.0`), e `0.001953125`/1/512 é o passo do buffer de 512 amostras.

**O que é portável e o que não é:** o algoritmo de base (STFT com `FftBuffer` + `HanningWindow` + phase vocoder, `TimeStretchFGPR::operate`) é a mesma classe de coisa que o Signalsmith Stretch faz; não se "porta" o FGPR, portam-se os **controladores** em volta dele: relaxamento/snap da taxa (1/16 + 1.0001), e o clamp de ±8 semitons para o caso de pitch+tempo juntos (`PitchTimeStretchFGPR`). O clamp de ±8 **não se aplica** ao key lock puro (não há shift de pitch), e o djdeck não tem esse caso.

### 2.3 O que o rekordbox faz que o djdeck não tem (leitura estrita do §6/§13.4)

1. **Controlador de taxa com snap e relaxamento 1/16.** O rekordbox não aplica o ratio de uma vez: acumula o excesso fraccionário, relaxa 1/16 para 1.0 e encaixa a 1.0001. O djdeck rampa linearmente em blocos (`TimeStretchAudioSource.cpp:195-204`), sem snap e sem relaxamento assimétrico.
2. **Buffer de key lock com estado próprio** (`isExhaustedKeyLockBuffer`, `TimeStretchManager`). O djdeck tem um FIFO linear + pré-roll (`TimeStretchAudioSource.cpp:59-65, 94-102, 148-186, 246-270`) que cumpre a função funcional, mas não expõe esse estado nem tem um controlador de "diferença acumulada entre ratio pedido e ratio corrente" — o seu estado é o do motor.
3. **Caminho de semitons** (`execShiftPlayKeySemitone`, `PitchTimeShiftFGPR`, ±8). O djdeck não tem: cobre 2 das 3 combinações (pitch segue o tempo = vinyl; pitch fixo = key lock); falta "pitch muda, tempo fixo".
4. **Conversão semitons↔ratio** (`convertSemitoneDiff`, `getDiffSemitoneOnTempoRatio`). O djdeck trabalha sempre em ratio/BPM (`DeckPlayer::getEffectiveBpm`, `Source/DeckPlayer.cpp:393`), o que é suficiente para sync e key lock, mas não expõe a segunda metade da ponte.

---

## 3. Lacunas

### L1 — Sem teste de seek com key lock ativo (caminho que o sync usa para alinhar fase)
- **Descrição:** `setAudiblePosition()` posiciona o read head em `alvo + getTargetEngineLatencySeconds()` (lead do transporte + latência do motor na taxa alvo) e depois pede `resetForSeek()` (`Source/DeckPlayer.cpp:679-695`). O reset, no próximo bloco, consome da fonte o pré-roll `outputSeekLength(rate)` (`Source/TimeStretchAudioSource.cpp:246-270, 355-358`) — ou seja, o transporte anda L antes de o motor alinhar-se. A sequência é aritmeticamente coerente **se** o `outputSeek` alinhar a saída ao início do som; é exatamente esse ponto que nenhum teste verifica com o motor ativo. O único teste de seek (`tests/test_deck_sync.cpp:726-750`) corre em vinyl, onde a latência do motor é zero, por isso não pode detectar um erro de L. Isto é o caminho que o SYNC usa para alinhar fase (CHANGELOG 0.7.12), logo é o risco mais alto em falta de prova.
- **Evidência:** `Source/DeckPlayer.cpp:679-695`; `Source/TimeStretchAudioSource.cpp:246-270, 355-358`; `tests/test_deck_sync.cpp:717-750` (vinyl); ausência de qualquer teste `setAudiblePosition` sob `SpeedMode::keyLock` (grep em `tests/`: só esse caso + `DeckComponent.cpp:495`, `MainComponent.cpp:546`).
- **Severidade:** média (não afirmo defeito; afirmo ausência de prova num caminho crítico e não testado).
- **Correção proposta:** teste de impulso — key lock ativo, motor aquecido a 1,16x, `setAudiblePosition(x)`, puxar até o impulso sair, asserir posição do impulso = x ±2 ms; repetir com o motor a aquecer e com o trim em rampa. MEDIR primeiro; só depois corrigir.

### L2 — `setSpeedMode` usa a taxa alvo para a latência "de antes" ao sair do key lock
- **Descrição:** `setSpeedMode` calcula `latencyBefore` e `latencyAfter` com `engineLatencySecondsForMode`, que é a taxa **alvo** (`Source/DeckPlayer.cpp:410-411` chamando `:604-608`). Como a função sai cedo quando o modo não muda, `latencyBefore` só é não-zero ao **sair** do key lock — e aí usa a taxa alvo mesmo que o motor esteja a meio da rampa do pitch. O erro máximo é a diferença de latência entre a taxa actual e a alvo (até 14,4 ms num movimento de ±16%), aplicada como rebobinado/adelantado do transporte: uma troca de motor feita imediatamente após mexer no pitch desloca o conteúdo nessa quantidade. É a única aplicação residual de taxa-alvo no caminho de tempo/audível.
- **Evidência:** `Source/DeckPlayer.cpp:410-411` + `:604-608` (alvo) vs `:610-638` (actual, corrigido); `tests/test_deckplayer_mode_switch.cpp:443-513` só com `setSpeed(1.0)` (sem rampa ativa).
- **Severidade:** baixa (janela de ~12-23 ms após uma mudança de pitch; não afeta o estado estacionário).
- **Correção proposta:** calcular `latencyBefore` com a taxa publicada pelo motor (`timeStretchSource->getCurrentRate()`) quando o modo actual é keyLock e não há pré-roll pendente; manter a taxa alvo só no branch de pré-roll (onde é o correto, porque é a taxa para a que o motor se reseta).

### L3 — A "rampa de 20 ms" é um passo por bloco, não um glide de 20 ms
- **Descrição:** `process()` define `rampSamples = sampleRate * 0.02` (882 a 44,1 kHz) mas aplica o passo por bloco: `maxStep = blockSize / rampSamples` = 512/882 = **0,5805 por bloco** (`Source/TimeStretchAudioSource.cpp:195-204`). Qualquer mudança de taxa abaixo de 0,58 acontece em **1 bloco** (11,6 ms), não em 20 ms; só mudanças grandes chegam aos ~23 ms. Consequência prática: a latência muda em degraus de até 635 amostras (14,4 ms) num único bloco, e `publishedCurrentRate` só actualiza no fim do bloco (`:333-338`). O comentário diz "20 ms" e os testes tratam 20 ms como o modelo, mas a realimentação é quantizada a blocos. Não é defeito de áudio (a taxa muda, o sinal não salta), impede garantir continuidade *dentro* do bloco e deixa a compensação a saltar 14,4 ms no instante em que a taxa actual é publicada.
- **Evidência:** `Source/TimeStretchAudioSource.cpp:195-204, 333-338`; `Source/DeckPlayer.h:194-199` (fórmula); `tests/test_deckplayer_pitch_grid.cpp:129-165` (mede antes/depois sem bombear bloco).
- **Severidade:** baixa.
- **Correção proposta:** publicar a taxa no início do bloco (com a taxa que o bloco está a produzir) em vez do fim, e corrigir a documentação para "rampa com passo máximo por bloco, 1 bloco de mínimo"; se se quiser 20 ms reais, passar a rampa por amostras de saída com step = Δ × blockSize/rampSamples sem arredondar para o bloco inteiro — mas isso é melhoria de precisão, não correção.

### L4 — Sem teste de ponta a ponta de pitch através do `DeckPlayer`
- **Descrição:** a prova de pitch vive no wrapper puro (`tests/test_time_stretch_quality.cpp:151-176`, 440 Hz → 440 Hz a 1,16x) e no teste de posição/fase (`tests/test_deckplayer_pitch_grid.cpp:129-207`). Nenhum teste passa um sinal pelo `DeckPlayer` em key lock e mede o pitch na saída. A cadeia (`DeckPlayer.cpp:62-70` escolhe o motor; depois EQ, filtro, ganho) é exatamente o que poderia quebrar sem que o motor esteja errado — e é o cenário que o utilizador descreve como "não está a funcionar".
- **Evidência:** `tests/test_time_stretch_quality.cpp:151-176` (wrapper); `tests/test_deckplayer_pitch_grid.cpp:129-207` (posição/fase, não pitch); `Source/DeckPlayer.cpp:62-70`.
- **Severidade:** média.
- **Correção proposta:** senoide 440 Hz → `DeckPlayer` em key lock a 1,16x → medir 440 ±5 Hz na saída do `DeckPlayer` (não do wrapper), com o motor aquecido; e repetir a 0,86x. Se falhar, o problema está na montagem, não no Signalsmith.

### L5 — Falta o terceiro quadrante: pitch muda com tempo fixo (semitons)
- **Descrição:** o rekordbox tem `execShiftPlayKeySemitone` / `PitchTimeStretchFGPR` e clamp de ±8 semitons (§6, §13.4). O djdeck só tem `SpeedMode { vinyl, keyLock }` (`Source/DeckPlayer.h:98`) e trim de ±16% (`Source/DeckPlayer.cpp:385-391`), que em key lock mexe no **tempo**, não no tom. Isto não é defeito de key lock — é uma funcionalidade distinta (a "third quadrant" do grid 2×2). Se o escopo do utilizador incluir key shift, falta; se não, é documentação.
- **Evidência:** `reports/…-668.md:304-319`; `Source/DeckPlayer.h:98`; `Source/DeckPlayer.cpp:385-391`.
- **Severidade:** baixa (fora do escopo de key lock, mas é a lacuna mais óbvia face ao rekordbox).
- **Correção proposta:** se no escopo, motor de pitch-shift independente + clamp de ±8 semitons como no `TimeStretchFGPR`; se fora de escopo, registar no ROADMAP que o djdeck cobre 2 de 3 combinações e não confundir o botão de key lock com key shift (o risco é o utilizador clicar no cadeado esperando pitch).

### L6 — `KeyLockButton::isEnabled()` esconde `juce::Button::isEnabled()`
- **Descrição:** o botão redefine `isEnabled()` para devolver o estado do key lock (`Source/KeyLockButton.h:32-33`), a esconder o `isEnabled()` do `juce::Button` (estado interactivo). Funciona hoje porque `DeckComponent::isKeyLockEnabled()` (`Source/DeckComponent.h:221`) chama-a no tipo concreto; mas qualquer código que tenha o botão como `juce::Component*`/`juce::Button*` lê o estado interactivo e não o de key lock. Armadilha de API, não defeito observável.
- **Evidência:** `Source/KeyLockButton.h:32-33`; `Source/DeckComponent.h:221`; `tests/test_deck_key_lock_button.cpp:60-76` (passa, porque usa o tipo concreto).
- **Severidade:** baixa.
- **Correção proposta:** renomear para `isKeyLockOn()` e manter o `isEnabled()` do JUCE para o estado interactivo; atualizar `DeckComponent::isKeyLockEnabled()`.

### L7 — A fórmula de latência está presa a `split=true` e 2 canais
- **Descrição:** `getLatencyInFileSamples()` (`Source/TimeStretchAudioSource.cpp:378-386`) assume que `inputLatency`/`outputLatency` correspondem ao motor configurado com `splitComputation=true` e 2 canais (`:89` hardcodado). Se alguém mudar `presetDefault` (split, canais), o accessor continua a devolver a fórmula e a compensação deixa de ser a real sem qualquer aviso — o mesmo tipo de falha silenciosa que a 0.7.9 corrigiu na conversão de taxa.
- **Evidência:** `Source/TimeStretchAudioSource.cpp:86-89, 378-386`; `Source/DeckPlayer.cpp:580-602`; teste de reconciliação existe só para a config actual (`tests/test_time_stretch_quality.cpp:323-324`).
- **Severidade:** baixa.
- **Correção proposta:** asserção em `prepare()` que expõe `split/canais` e um teste que reconcilie accessor vs impulso sempre que a config mude; ou marcar a fórmula como inválida fora dessa config.

---

## 4. Testes existentes (com o que fixam)

Execução actual (`Builds/Release/djdeck_tests.exe`, 12-08 14:10, pós-`51d3187`): **327 casos / 131 597 asserções, todas pass, exit 0**.

| Ficheiro | Casos | O que fixa |
|---|---|---|
| `tests/test_deckplayer_keylock.cpp` | 10 | modo por omissão vinyl; troca de modo sem áudio; razão lógica igual nos dois modos; BPM efetivo vem do player; trim relativo à base; trim sem comando externo; trim limitado a ±16%; latência do motor zero em vinyl; latência do motor depende da taxa e converge para a alvo após a rampa; desligar o sync congela o tempo audível |
| `tests/test_deck_key_lock_button.cpp` | 5 | botão liga/desliga o modo; o botão reflete o modo (não o contrário); mudar de modo não destrói a razão; geometria junto ao slider de pitch; clique alterna |
| `tests/test_deckplayer_pitch_grid.cpp` | 3 | posição audível não salta ao mexer no pitch; fase dentro da grade não salta (14,4 ms / 2,9% de batida); controlo negativo (sem pitch, a posição não se mexe) |
| `tests/test_deckplayer_mode_switch.cpp` | 5 | diagnóstico de nível por bloco na comutação; impulso: o motor não desloca o conteúdo ao arrancar (quente vs frio < 20 ms); latência medida com taxas diferentes (44,1/48 kHz); latência declarada = medida (48k/1,16 e 44,1k/1,0); comutar key lock → vinyl não dá tranco (salto entre samples e posição audível) |
| `tests/test_time_stretch.cpp` | 4 | contrato do wrapper (nº de samples, raia, latência dependente da taxa, reset para seek) |
| `tests/test_time_stretch_quality.cpp` | 4 | pitch intacto a 1,16x e a 0,86x; taxa média correta com resto fraccionário; latência medida por impulso bate com a fórmula e depende da taxa |
| `tests/test_deck_sync.cpp` (1 caso directo) | 1 | `setAudiblePosition` compensa a latência do seek (em **vinyl**) |

Total directo: 31 casos nos 6 ficheiros de key lock + 1 de seek = 32 casos. Suíte global: 327.

**Nota sobre o binário:** `Builds/Debug/djdeck_tests.exe` é anterior à árvore (12-07 19:54) e não contém `test_deckplayer_pitch_grid.cpp`; correr `Debug` subestima a cobertura (324 casos). Usar `Builds/Release/djdeck_tests.exe` (12-08 14:10).

---

## 5. Testes ausentes

1. **Seek com key lock ativo** (`setAudiblePosition` com motor ligado, motor aquecido e a 1,16x, impulso medido no transport) — L1. O único teste de seek é vinyl.
2. **Ponta a ponta de pitch pelo `DeckPlayer`** (senoide 440 Hz no player, key lock 1,16x e 0,86x, medir a saída) — L4.
3. **Troca de motor durante uma rampa de pitch** (sair/entrar no key lock a ≤1 bloco de uma mudança de trim) — L2.
4. **Continuidade da posição audível dentro do bloco**, com o bloco bombeado entre a mudança de trim e a leitura (o teste actual lê antes de o motor publicar a taxa nova, por isso mede o *latch* e não o degrau) — L3.
5. **Key lock com taxa de ficheiro ≠ taxa de dispositivo no pitch** (a latência tem teste 48k/44,1k, mas não o pitch) — fecho do quadro.
6. **Reconciliação accessor vs impulso sob mudança de `split`/canais** — L7.
7. **Estado do key lock via comando externo e persistência** (o botão reflete o modo; já testado; falta o caso "modo mudado por fora sem passar pelo botão" num teste de integração, não por causa do `isEnabled` mas porque o botão é a única UI).

---

## 6. Recomendação de próximo incremento (uma)

**Adicionar um teste de fuga ponta a ponta de key lock no `DeckPlayer`**: senoide 440 Hz, `SpeedMode::keyLock`, 1,16x, motor aquecido, medir o pitch na saída do player (440 ±5 Hz) e a posição audível antes/depois de `setSpeedTrim(16)` com um bloco bombeado entre as duas leituras. Um ficheiro, um `TEST_CASE`, três asserções; provar o RED antes de dar por resolvido (reverter a seleção do motor ou a taxa actual e ver o teste falhar). É o incremento que valida a cadeia montada — o que o utilizador ouve — e não o motor isolado, e fecha a lacuna que nenhum teste atual cobre.

---

## Annexo A — Sítios onde a taxa alvo é usada (verificação de `51d3187`)

| Sítio | Linha | Taxa usada | Correto? |
|---|---|---|---|
| `DeckPlayer::getEngineLatencySeconds` | `DeckPlayer.cpp:610-638` | `timeStretchSource->getCurrentRate()` (publicada pela thread de áudio) | Sim — é o fix de `51d3187` |
| `DeckPlayer::getTargetEngineLatencySeconds` | `DeckPlayer.cpp:640-646` | taxa alvo (`engineLatencySecondsForMode`) | Sim — é para o estado pós-seek, onde o motor fica na taxa alvo (`:180-186`) |
| `DeckPlayer::engineLatencySecondsForMode` | `DeckPlayer.cpp:604-608` | taxa alvo | Sim, por definição; é o "alvo" usado nos dois sítios acima |
| `DeckPlayer::getEngineLatencySeconds`, branch de pré-roll pendente | `DeckPlayer.cpp:623-625` | taxa alvo | Sim — é a taxa para a que o motor se reseta, que é a que cancela o pré-roll |
| `DeckPlayer::setSpeedMode` (antes/depois) | `DeckPlayer.cpp:410-411` | taxa alvo nos dois | **Parcial** — o "antes" deveria ser a taxa actual ao sair do key lock (L2) |
| `DeckPlayer::getNextAudioBlock` | `DeckPlayer.cpp:64` | `currentSpeed` (alvo) | Sim — é o comando ao motor, não a latência |
| `TimeStretchAudioSource::getPlaybackRate` | `TimeStretchAudioSource.h:50` | taxa alvo | Só em testes; nenhum call site de produção a usa para latência |

`currentSpeed` é a razão alvo e `publishedCurrentRate` é a taxa actual; os dois são distintos em propósito e o código os separa. Não encontrei outro sítio de produção onde a taxa alvo substitua a actual no cálculo de latência ou de posição.

## Annexo B — Execução

```
Builds/Release/djdeck_tests.exe                 → 131597 asserções / 327 casos, exit 0
  *[KeyLock]*           → 89 / 18
  *[KeyLockButton]*     → 22 / 5
  *[TimeStretch]*       → 25 / 8
  *[ModeSwitch]*        → 43 / 3
  *[Latencia]*          → 11 / 2
Builds/Debug/djdeck_tests.exe (ANTIGO)          → 131587 / 324, sem "pitch nao desloca"
```

Nenhuma alteração em `Source/` ou `tests/`. Nada foi compilado.
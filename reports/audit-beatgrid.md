# Auditoria do subsistema Beat Grid — djdeck vs rekordbox 6.6.8

Data: 2026-12-08
Alcance: leitura de `Source/BeatGrid.{h,cpp}`, `Source/BeatGridEditor.{h,cpp}`, `DeckComponent`, `DeckPlayer`, `MainComponent`, `LibraryDatabase`, `TrackAnalysisPipeline`, `BeatThisDetector/FeatureExtractor`, `TempoEstimator`, `WaveformEnvelope` e `HotCuePadsComponent`; execução dos testes já compilados. **Nada em `Source/` ou `tests/` foi modificado.** Não houve compilação. O lado rekordbox é a especificação fornecida (texto decompilado de 6.6.8), não uma sessão em frente ao rekordbox.

Método/evidência: código > testes > ROADMAP/CHANGELOG. O binário `Builds/Debug/djdeck_tests.exe` tem mtime 2026-12-07 19:54; `Source/DeckPlayer.cpp` tem 2026-12-08 14:06 e `tests/test_deckplayer_pitch_grid.cpp` 13:01. Portanto o binário é **anterior ao fix 51d3187** e não contém os novos testes (confirmado por `--list-tests`: não há nenhum caso com "Pitch"; os casos com "Grid" são os de BeatGrid). Os subconjuntos `[BeatGrid]`, `[Phase]`, `[Snap]` e `[Database][BeatGridPersistence]` foram executados nesse binário e passam; essas fontes têm mtime anterior ao binário. Não reconstruí (fora do escopo), pelo que a correção de 14,4 ms não foi independentemente executada por mim; o commit relata 131.597 asserções / 327 casos.

---

## 1. ESTADO ACTUAL

O djdeck tem um modelo canónico de grade em `Source/BeatGrid.h/.cpp`: marcadores reais em ms (`beatTimesMs`), flags de downbeat, codec DJBG v1 (`BeatGrid.cpp:157-277`), operações `makeLinearGrid`/`makeDynamicGrid`/`nudgeGrid`/`shiftDownbeat`/`setDownbeat`/`doubleBpm`/`halfBpm` (`BeatGrid.cpp:485-714`) e `beatPhaseAt`, que mede o período local entre os marcadores que envolvem a posição (`BeatGrid.cpp:373-427`).

A análise gera uma grade "dynamic" a partir do Beat This (marcadores reais, não um modelo linear) em `TrackAnalysisPipeline.cpp:53-90`, persiste `detected_grid`/`active_grid` em SQLite (`LibraryDatabase.cpp:334-339`) e a aplica ao deck (`DeckComponent.cpp:874-896`); a edição do utilizador fica em `userEdited` e é preservada na reanálise (`LibraryDatabase.cpp:1344-1354`), e o pitch de 14,4 ms foi corrigido em `DeckPlayer.cpp:610-645` (usa `getCurrentRate()`), com teste novo em `tests/test_deckplayer_pitch_grid.cpp`.

O caminho de fase/sync é o mais sólido: `MainComponent::alignPhaseWithMaster` mede a fase de cada deck na sua própria grade e busca por meia batida (`MainComponent.cpp:498-552`), e `DeckSyncController::alignPhaseByBeatFraction` reduz a meia batida (`DeckSyncController.cpp:51-68`).

O que não funciona/está ausente é o resto do caminho: o beat jump não usa a grade nem quantiza (`DeckComponent.cpp:101-112`) e usa `setPosition` em vez de `setAudiblePosition`, sem resetar o motor de tempo; o snap usa envelope de picos de 23,2 ms e marca `userEdited`; o editor tem cópia própria desatualizada; BPMx2/÷2 é no-op em Dynamic; a edição de BPM não atualiza o BPM efetivo da biblioteca; e não há PPQ/seções/frase nem limites de BPM/confiança.

---

## 2. MECANISMO DO REKORDBOX APLICÁVEL (COM OS NÚMEROS)

### 2.1 Modelo e conversões (spec §3, linhas 156-198)

- `BPMScore` (editfrw): BPM por secção, com insert/delete/clip por intervalo de amostras.
- `PositionScore` (editfrw): posição em PPQ por secção.
- `ScoreSet` (editfrw): agrega `scoreLength`, `scoreLengthMsec`, `scoreBPM`, `getSectionAt`.
- `ImaginarySongGrid` (editfrw): grade sintética para faixas sem análise.
- `FormattedBeatGrid` (rbxfrm): modelo em runtime, com `positionMsToPpq`, `positionPpqToSample`, `relativelyQuantizedPosMs`, `goodPlaceSample`, `getSamplePosBeyondBeats`, `getBeatLengthMs`, `getSectionBpm`, `reflectSample` e `adjustToBeContainedInLoopRange`.
- `PositionScoreHelper::songPPQToSongMsec` / `scorePPQToScoreMsec`.
- `CuePoint::isOnBeatGrid`: base do Quantize (verifica se um cue cai na grade).
- Unidade PPQ confirmada: o tokenizer usa `ppq!KN` (K pulsos, N notas) e o log emite `HotCue : ID=%3d in(PPQ)=%5.1f`; o PPQ é em **pulsos fracionários**, não em semínimas. Hot cues/loops são guardados em PPQ (`HotLoop (in,out)(PPQ)`, `MemoryCue in(PPQ)`, etc.), o que os torna independentes do BPM: trocar o BPM não move os cues. É o desenho certo e vale a pena replicar.
- Ajuste manual DJUCED observado: `MoveBeatPos`, `ExpandBeatInterval`, `DoubleBeat`, `SetFirstBeat`, `Set11Bars`, `ApplyNewBpm`. No import: `BeatGridProcessor`/`BeatGridProcessorImpl`/`BeatGridProcessInfo` (namespace `DjController`), com o texto "Automatically fix misalignment of BeatGrid and/or CUE points for mp3 files which have been imported before version 1.5.4".

### 2.2 Alinhamento da grade ao ajustar o pitch (spec §12.2, linhas 564-599)

O código decompilado é, em cinco passos:

1. `dVar5 = param_7 * param_3 * 1.6666666666666667e-05` — posição-alvo em ms × BPM / 60000 = **batidas**.
2. Arredonda para a **batida mais próxima** (não para a anterior), com janela de meia batida (`param_6 * 0.5`); se o deslocamento passar de meia batida, **dá a volta** em vez de avançar.
3. Converte o deslocamento para amostras a 44,1 kHz: `(60000/BPM) * deslocamento_em_batidas * amostras_por_ms`.
4. Faz **um único `seek`** com tempo de fade.
5. Se o salto for maior que `param_5` (salto máximo), a função devolve 0 e **não salta** — isto impede que um toque no pitch a meio da faixa telemóve o deck uma música inteira.

Leitura de port: o djdeck adotou a política oposta e correta para o pitch — mexer no pitch não deve mover o conteúdo (fix 51d3187). Portar o `seek` incondicional reintroduziria o salto que acaba de ser corrigido. O que se pode portar é a aritmética (arredondar à batida mais próxima, wrap a meia batida) e o guarda de salto máximo para seeks automáticos, não o seek do pitch.

### 2.3 Detector (spec §11A.8, linhas 944-990)

- TensorFlow, modelo `vd_param.pb`, carregado por `0x144cf70`; opera `InputBatch`, `LengthBatch` e `Softmax`.
- Passo temporal de **180 frames/s**; janela de entrada de **360 frames**; composição de cada frame de 360 a partir de **4 frames consecutivos**; acumulação de **180 frames (1 s)** por passo.
- Saídas: `fill_in`, `fill_in_pos_start`, `moriage`, `moriage_pos_judge`, `moriage_pos_{4,8,16}_pos_start`, `aori`, `beat_4`, `structure_name`. Os `pos_start` são posições em **PPQ a 4, 8 e 16 batidas** (1, 2 e 4 compassos); `beat_4` é a batida de 4/4; `structure_name` identifica a estrutura (intro/verso/refrão).
- Isto confirma, por uma via independente, que o rekordbox marca frases a 1/2/4 compassos.
- O djdeck usa **Beat This ONNX** (`BeatThisDetector.h:22-36`), a **50 fps** (20 ms/frame), com logits de beat/downbeat e pós-processamento de pico local ±3, logit > 0, deduplicação width 1 e downbeat movido ao beat mais próximo (`BeatThisDetector.cpp:346-453`). Não há saída de frase/compasso; os downbeats vêm do modelo. O detector não é portável como está; o que se porta é o contrato de grade (marcadores + downbeat + frases), não a rede.

### 2.4 Qualidade e análise (spec §13.5, §13.7, §13.8)

- BPM mínimo aceite: **40,0** (`BPMManager`).
- Razão de análise válida: **0.4179591836734694 < razão < 7200.0**. O limite inferior é um literal sem identidade matemática óbvia; 7200 corresponde a 2 h. O significado do denominador do ratio exigiria o contexto do chamador, que não foi lido; o limite inferior de BPM é o número acionável.
- 44.100 Hz e 48.000 Hz passam diretos; múltiplo de 8000 (8000, 16000, 32000, 96000) → **48.000 Hz**; qualquer outra taxa → **44.100 Hz**. Bloco de análise de **12.000 amostras** (≈272 ms a 44,1 kHz; 250 ms a 48 kHz).
- Quatro fases A/B/C/D; três tipos de análise (parâmetro 1..3); duração mínima **400** (`param_5 >= 400`); progresso notificado a **100%** ou a cada **20 s**; saída `.EXT`; formatos aceites `aif;aiff;wav;flac;fla`.
- O djdeck **não** tem este motor: `TrackAnalysisPipeline.cpp:185-250` lê blocos de **8.192 amostras** em streaming; `BeatThisFeatureExtractor.h:39` resampa para **22.050 Hz**; `BeatThisDetector` trabalha a **50 fps**. Os números 13.7/13.8 são específicos do motor rekordbox e não são alvo de port. O que se porta é o contrato da grade; o analisador 4 fases é um projeto separado.

### 2.5 O que o djdeck já faz bem contra §12.6

- Medir o desvio em **batidas**, não em segundos: `beatPhaseAt` (`BeatGrid.cpp:373-427`) e `alignPhaseByBeatFraction` (`DeckSyncController.cpp:51-68`).
- Arredondar à batida mais próxima com wrap a meia batida: o sync usa a diferença de frações reduzida a 0,5 (`DeckSyncController.cpp:58-67`). O beat jump **não** faz isso (gap L1).
- Limite de salto máximo: não existe no beat jump; existe apenas a banda morta de 10 ms no sync (`DeckSyncController.h:41`).
- `ms × 44.1 = amostras`: o djdeck trabalha em segundos de ficheiro e latência medida, não em ms×44,1; a conversão está em `DeckPlayer` (latência em samples/segundos). Isso é correto para o motor, mas não há um helper de "ms→amostras" portátil.

---

## 3. LACUNAS

### L1. Beat jump não consulta a grade nem quantiza

- **Descrição:** o beat jump calcula `posição_atual + fração × 60/BPM` e chama `setPosition`. Não usa `beatTimesMs`, não arredonda para a batida mais próxima, não faz wrap de meia batida, não usa o período local de uma grade dinâmica e não tem guarda de salto máximo. Um toque em "1" a meio de uma batida aterra meio batida depois da batida seguinte; numa grade com variação de BPM usa o BPM médio.
- **Evidência:** `Source/DeckComponent.cpp:100-112` (`player->setPosition(player->getPositionInSeconds() + fraction * 60.0 / bpm)`); `Source/DeckPlayer.cpp:470-473` (`setPosition` apenas move o read head); `Source/BeatGrid.cpp:373-427` (`beatPhaseAt` existe e é a ferramenta certa, mas não é usada aqui). O spec §12.2/§12.6 pede arredondar à batida mais próxima, wrap a meia batida e salto máximo.
- **Severidade:** alta.
- **Correção proposta:** adicionar uma função pura `BeatGrid::jumpTarget(grid, audibleSeconds, beatFraction, trackLength)` que localiza o beat que contém a posição (ou o mais próximo), soma a fração em batidas, aplica o wrap de meia batida e devolve o timestamp do beat de destino; para grades dinâmicas usar o intervalo local entre marcadores, não `grid.bpm`. Em `DeckComponent`, chamar `player->setAudiblePosition(destino)` (que compensa a latência e reseta o motor — L2). Manter o fallback BPM nominal só quando não houver grade utilizável. Testes com grade dinâmica 460/520 ms e WAV de impulso.

### L2. Beat jump/jog usam o read head e não resetam o motor de tempo

- **Descrição:** beat jump e jog wheel escrevem com `setPosition` (read head), não com `setAudiblePosition`. Em key lock, o `TimeStretchAudioSource` tem FIFO/pre-roll; um `setPosition` limpa o read head mas **não** limpa esse estado (`resetForSeek` só é chamado em `DeckPlayer::setAudiblePosition` e em `setSpeedMode`). Resultado: o playhead reporta o destino, mas o áudio que sai pode continuar com o conteúdo antigo até o FIFO esvaziar (~150 ms), ou seja, a mesma classe de erro "posição reportada ≠ áudio audível" que o pitch corrigiu. Em vinyl o efeito é pequeno (~0,136 ms de lead), mas em key lock é audível.
- **Evidência:** `Source/DeckComponent.cpp:90-91` (jog) e `:101-112` (beat jump) usam `setPosition`; `Source/DeckPlayer.cpp:679-695` (`setAudiblePosition` chama `timeStretchSource->resetForSeek()`); `Source/DeckPlayer.cpp:395-463` (só `setSpeedMode` também reseta, linha 452); `Source/TimeStretchAudioSource.cpp:308-323` (o reset limpa o FIFO e faz `performOutputSeek`) e `:355-358` (`resetForSeek` só seta a flag).
- **Severidade:** alta.
- **Correção proposta:** canalizar todos os seeks de grid (beat jump, hot cue, posição do slider — os últimos já usam `setAudiblePosition`) por uma única função `DeckPlayer::seekAudible(seconds)` que posicione o read head em `seconds + latência de taxa-alvo` e chame `resetForSeek()`. Corrigir o jog se o scratch deve ser sample-accurate. Teste com WAV de impulso em key lock: após o beat jump, o primeiro bloco de saída deve conter o impulso no destino, não o conteúdo antigo.

### L3. BPMx2/÷2 é no-op em Dynamic

- **Descrição:** `doubleBpm`/`halfBpm` retornam sem mexer se o modo não for linear. Como a grade analisada pelo Beat This é sempre `dynamic` (`TrackAnalysisPipeline.cpp:59-60`), os botões BPMx2/÷2 do editor **não fazem nada** na faixa recém-analisada. O utilizador só pode editar BPM depois de converter para Linear — e essa conversão colapsa a grade real (L7).
- **Evidência:** `Source/BeatGrid.cpp:688-714` (early returns em `grid.mode != linear`); `Source/TrackAnalysisPipeline.cpp:53-60` (`grid.mode = BeatGridMode::dynamic`); `Source/BeatGridEditor.cpp:133-165` (chama as funções e notifica apenas se o BPM mudou); `tests/test_beat_grid.cpp:679-700` ("doubleBpm e halfBpm em Dynamic sao no-op"). O design próprio (`docs/superpowers/specs/2026-12-05-track-editor-beatsync-design.md:191-193`) diz que, sem regiões, ×2/÷2 deveria ser lido como ×2/÷2 do BPM global da grade ativa — a implementação vai mais longe e é no-op.
- **Severidade:** média.
- **Correção proposta:** implementar `scaleGridBpm(grid, factor)` que escala todos os intervalos em torno da ancora, preserva a fase do downbeat e funciona em Dynamic (mantém a forma da variação de tempo); ou, no mínimo, desativar os botões com tooltip explicando que só existem em Linear. Teste: grade 460/520 ms ×2 → intervalos 230/260 ms, primeira batida e downbeat inalterados.

### L4. Edição de BPM no editor não atualiza o BPM efetivo da biblioteca

- **Descrição:** o editor atualiza `grid.bpm` e notifica o deck, mas `MainComponent` persiste apenas o grid (`saveActiveBeatGrid`). O BPM efetivo da biblioteca continua a ser o de `analysis_results` (análise), não o BPM editado. Resultado: depois de BPMx2/÷2 (numa grade Linear), o deck mostra o novo BPM, mas a playlist/biblioteca mostra o antigo; no restart, o deck carrega o grid com o BPM novo e a biblioteca o antigo. Se uma grade manual for preservada numa reanálise, o problema é ainda mais evidente: a reanálise grava o BPM novo em `analysis_results`, mas o deck aplica o BPM da grade manual.
- **Evidência:** `Source/BeatGridEditor.cpp:133-165` (`onBpmChanged`); `Source/MainComponent.cpp:95-108` (`persistAndPublishGrid` só chama `saveActiveBeatGrid`); `Source/LibraryDatabase.cpp:1266-1305` (`analysis_results.bpm` vem do resultado da análise); `Source/LibraryDatabase.cpp:1423-1439` (`tracks.tagged_bpm` recebe o BPM efetivo da análise); `Source/LibraryDatabase.cpp:481-483` (`loadTracks` prefere `analysis_results.bpm`); `Source/DeckComponent.cpp:878-889` (`applyBeatGrid` sobrepõe o BPM do player pelo `grid.bpm`).
- **Severidade:** média.
- **Correção proposta:** quando o grid ativo é `userEdited` e o seu `bpm` difere do BPM detectado, gravar o BPM do grid como BPM efetivo (numa coluna `grid_bpm` ou atualizando `analysis_results.bpm` com provenance) e fazer `loadTracks`/a playlist usar esse valor; ou manter dois campos (`detected_bpm`, `grid_bpm`) e apresentar o do grid quando a grade é manual. Teste: editar BPM → reiniciar → playlist e deck mostram o mesmo valor.

### L5. Snap usa envelope de picos de 23,2 ms e marca `userEdited`

- **Descrição:** o snap é alimentado com os picos persistidos (min/max por 1.024 amostras = 23,2 ms a 44,1 kHz), não com um envelope de ataque. A opção "Ataque" procura a maior subida entre pontos de pico, o que não resolve a subida real dentro do bloco; a precisão é quantizada a 23,2 ms. Além disso, `snapGridToEnvelope` marca a grade como `userEdited`, o que a torna imune à atualização automática na próxima reanálise — confundir um DSP com edição manual. O teste usa um envelope sintético com degrau, que é mais fácil do que um envelope de picos real.
- **Evidência:** `Source/MainComponent.cpp:249-279` (constrói o envelope a partir dos picos e chama `snapActiveGridToEnvelope` com `!alignToAttack`); `Source/WaveformEnvelope.cpp:66-80` (magnitude = max(|min|,|max|) por ponto); `Source/BeatGrid.cpp:296-370` (mediana, `searchWindowMs=60`, `grid.source = userEdited` na linha 369); `Source/DeckComponent.cpp:920-943`.
- **Severidade:** média.
- **Correção proposta:** persistir um envelope de onset mais fino (ex.: 128/256 amostras de força de onset) ou calcular o snap durante a análise a partir do áudio decodificado; se o snap for considerado edição do utilizador, documentar isso e não tratá-lo como DSP reanalisável; caso contrário, introduzir um estado `snapDsp` (ou um flag `autoSnap`) que não seja preservado como `userEdited`. Teste numa faixa real: medir o resíduo e o erro do tempo de ataque; garantir que o "Ataque" escolhe o onset, não o pico do bloco anterior.

### L6. O editor tem cópia própria da grade e não a sincroniza com o deck

- **Descrição:** o `BeatGridEditor` guarda `activeGrid` por valor. O deck publica alterações do editor para si (`publishGrid` → `activeGrid = grid; applyBeatGrid`), mas não devolve a grade ao editor. Se o utilizador abre o GRID, clica em "Ataque"/"Pico" (o snap atualiza o `activeGrid` do deck) e depois faz um nudge, o nudge opera sobre a cópia antiga e publica essa grade, **apagando o snap**. O mesmo acontece com uma análise tardia (`applyLateGrid`) enquanto o editor está aberto.
- **Evidência:** `Source/BeatGridEditor.h:68` (`BeatGrid activeGrid`); `Source/DeckComponent.cpp:179-190` (`publishGrid` atualiza o `activeGrid` do deck e aplica, mas não o editor); `Source/DeckComponent.cpp:459-460` (`gridEditor->setGrid(activeGrid)` só ao abrir); `Source/DeckComponent.cpp:920-943` (`snapActiveGridToEnvelope` atualiza `activeGrid` e chama `applyBeatGrid`, não o editor).
- **Severidade:** média.
- **Correção proposta:** em `applyBeatGrid`, se o editor estiver visível, chamar `gridEditor->setGrid(activeGrid)` (ou adicionar um callback `onGridApplied` e deixar o editor atualizar-se). Alternativamente, o editor deveria ler a grid do deck em cada ação. Teste: abrir editor, snap, nudge → a grid publicada deve ser snap+nudge, não original+nudge.

### L7. Converter Dynamic→Linear colapsa a grade real sem aviso

- **Descrição:** `makeLinearGrid` regenera uma grade de BPM constante a partir de uma ancora, trunca o intervalo a `[primeiro, último]` dos marcadores detectados e fixa downbeats a cada 4 batidas (`positiveModulo(k,4)==0`). O editor permite alternar para Linear em qualquer grade, incluindo a ML dinâmica. Num tema com variação de tempo, os marcadores reais são substituídos por um modelo constante e a grade é marcada `userEdited`, sem confirmação. O design próprio admite que as regiões não existem e que as operações são globais, mas a UI não avisa nem oferece restaurar.
- **Evidência:** `Source/BeatGrid.cpp:485-562` (sobretudo 521-546: período constante `60000/bpm`, cobertura truncada, `positiveModulo(k,4)==0`); `Source/BeatGridEditor.cpp:167-194` (`toggleMode` chama `makeLinearGrid` em qualquer grade); `docs/superpowers/specs/2026-12-05-track-editor-beatsync-design.md:174-193` (admite o modelo global e a ausência de regiões).
- **Severidade:** média.
- **Correção proposta:** detetar variação de tempo (coeficiente de variação dos intervalos acima de um limiar) e desativar/confirmar a conversão para Linear; se for permitida, guardar a grade dinâmica original como "detected" e oferecer restaurar. A médio prazo, implementar edição por região com BPM por secção (o que o rekordbox tem em `BPMScore`). Teste: grade 460/520 ms → Linear não deve perder silenciosamente os marcadores; ou deve recusar com explicação.

### L8. Modelo sem PPQ/seções/frase/métrica, com campos mortos

- **Descrição:** a grade é um escalar `bpm` + array de ms + flags de downbeat. Não há PPQ, não há secções/BPM por região, não há números de compasso/frase (apenas flags de downbeat a cada 4), e o 4/4 está hardcoded. Além disso, `gridOffsetMs` e `downbeatShiftBeats` são escritos/ler no codec mas não têm leitores em produção; `makeLinearGrid` copia `downbeatShiftBeats` mas ignora-o ao regenerar flags, e `setDownbeat`/`shiftDownbeat` não o atualizam. O codec preserva estados inconsistentes (o teste de referência tem `downbeatShiftBeats=2` com `flags[0]=true` e passa no round-trip).
- **Evidência:** `Source/BeatGrid.h:16-34` (só tempo/flag/bpm); `Source/BeatGrid.cpp:169-176` (escrita), `:228-234` (leitura), `:485-562` e `:551-560` (cópia; `downbeatShiftBeats` em 558), `:606-685` (operações de downbeat), `:544`, `:621-626`, `:662` (4/4 hardcoded); `Source/HotCuePadsComponent.h:38-52` (cues em segundos, não PPQ). O spec §3/§11A.8 descreve PPQ e frases a 4/8/16 batidas; não há `ppq` em código (`grep -ri ppq Source tests` sem resultados).
- **Severidade:** média (fidelidade do modelo); os campos mortos são baixos.
- **Correção proposta:** manter `beatTimesMs` como fonte canónica e adicionar uma vista derivada de PPQ/compasso/frase (`beatIndex`, `barIndex`, `phraseIndex`) em vez de substituir; se for preciso edição em PPQ, adicionar conversões `ms↔PPQ` com BPM por secção. Fazer `gridOffsetMs`/`downbeatShiftBeats` derivados ou removê-los; validar `firstDownbeatMs` é um beat flagado e que o shift corresponde às flags. Se a biblioteca tiver 3/4, acrescentar `beatsPerBar` (o spec do rekordbox é 4/4, `beat_4`, por isso este ponto é opcional para o port). Testes: 3/4 (se aplicável), grid com shift inconsistente, e que `isValid` rejeite o inconsistente ou que as operações o reconciliem.

### L9. Sem limites de BPM/confiança no detector

- **Descrição:** `TempoEstimator` aceita qualquer período positivo (sem min/max) e a pipeline aceita `detection.valid && beatTimes.size() >= 2 && bpm > 0`. Não há gate de confiança nem de ambiguidade oculta (a `TempoEstimate` tem `alternatives` e `octaveAmbiguity`, mas não são usados para rejeitar). Um deteção de 30 BPM, 300 BPM ou uma oitava errada torna-se a grade ativa. O rekordbox tem BPM mínimo 40 e uma janela de razão válida.
- **Evidência:** `Source/TempoEstimator.cpp:29-112` (só `bpm > 0`); `Source/TrackAnalysisPipeline.cpp:273-296` (aceita `bpm > 0` e >= 2 batidas); `Source/BeatGrid.cpp:429-457` (`isValid` só exige `bpm > 0`, confiança em [0,1]); spec §13.5 (mínimo 40, razão 0.4179591836734694 < r < 7200).
- **Severidade:** baixa.
- **Correção proposta:** aplicar uma janela de plausibilidade de BPM (por exemplo 40-250, coerente com o mínimo do rekordbox e com o uso real) e um limiar de confiança/ambiguidade; usar `TempoEstimate::alternatives`/`octaveAmbiguity` para rejeitar ou marcar "ambiguo". Testes: 30/300 BPM e confiança baixa devem ser rejeitados ou não gravados como grade ativa.

### L10. `fallbackDsp` está morto e `beat_grids` não tem fingerprint de conteúdo

- **Descrição:** o enum tem `fallbackDsp`, mas nenhum código o produz: o fallback DSP gera `BeatGrid{}` inválida e a pipeline não escreve em `beat_grids` quando não há grade (preserva a linha antiga). O estado de três fontes (`detected`, `userEdited`, `fallbackDsp`) é, na prática, de dois. Além disso, `beat_grids` não guarda hash/fingerprint de conteúdo: se o ficheiro no mesmo `track_id` for substituído (o upsert é por path) e a nova análise não encontrar beats, a grade antiga continua a ser carregada para um áudio diferente. O teste M7 trata a preservação como correta mesmo com um hash novo, sem distinguir "mesmo ficheiro" de "ficheiro substituído".
- **Evidência:** `Source/BeatGrid.h:13` (enum); `Source/BeatGrid.cpp:153` (só `isValidSource`); `Source/TrackAnalysisPipeline.cpp:298-316` (fallback → grade inválida); `Source/LibraryDatabase.cpp:1322-1333` (não escreve `beat_grids` se o grid novo é inválido) e `:334-339` (schema sem hash); `Source/LibraryDatabase.cpp:628-657` (load por `track_id`); `Source/PlaylistComponent.cpp:646-663`; `tests/test_analysis_pipeline.cpp:252-292` (fallback: BPM, grade inválida); `tests/test_hotfix.cpp:632-665` (preserva a linha antiga com hash novo); `tests/test_library_database.cpp:1600-1682` (preserva BPM/grid antigo).
- **Severidade:** média.
- **Correção proposta:** ou implementar um `fallbackDsp` real (só se existir uma fonte de marcadores; o DSP atual não tem), ou removê-lo e documentar que uma análise sem beats nunca atualiza a grade; em qualquer caso, guardar o hash/versão do conteúdo no `beat_grids` (ou comparar com `tracks.content_hash`/a análise) e invalidar a grade ativa quando o conteúdo muda e não há beats novos. Teste: substituir o ficheiro no mesmo caminho, forçar fallback, verificar que o deck não usa a grade antiga (mostra "sem grade" ou reanalisado).

### L11. O editor é um stub: sem BPM input, nudge em batidas/compassos, restore/undo

- **Descrição:** o editor expõe apenas -10/-1/+1/+10 ms, BPM/2, BPMx2, Linear/Dynamic, Ataque/Pico e X. Não há entrada absoluta de BPM, nudge em batidas/compassos, "definir primeiro beat", "restaurar detectada" nem undo/redo. O spec lista `MoveBeatPos`, `ExpandBeatInterval`, `DoubleBeat`, `SetFirstBeat`, `Set11Bars`, `ApplyNewBpm`; o djdeck cobre uma parte pequena. É um gap de completude/UX, não de correcção aritmética.
- **Evidência:** `Source/BeatGridEditor.h:56-65` (botões); `Source/BeatGridEditor.cpp:63-91` (ligações); spec §3 linhas 189-190.
- **Severidade:** baixa.
- **Correção proposta:** manter a aritmética em `BeatGrid.cpp` e acrescentar acomas: spinbox de BPM, nudge em batidas/compassos, `setFirstBeat`, `restoreDetected` com backup, undo/redo por operação. Testes por acação, com o mesmo padrão dos testes de nudge/downbeat.

---

## 4. TESTES EXISTENTES

Executados no binário atual (`Builds/Debug/djdeck_tests.exe`, 2026-12-07 19:54), que inclui as fontes de grid/DB anteriores a essa data:

- `tests/test_beat_grid.cpp` — **47 casos / 586 asserções**, filter `[BeatGrid]`: todos passam. Inclui codec DJBG v1 (round-trip linear/dinâmica, cabeçalho little-endian, rejeição de magia/versão/truncado/comprimento inconsistente/tempos inválidos/contagem impossível/saída parcial), `isValid`/`toMarkers`, `makeLinearGrid` (âncora, primeiro beat não-downbeat, BPM inválido), `makeDynamicGrid`, `nudgeGrid` (inclusive negativo/negativo rejeitado), `shiftDownbeat` (fase, limite ±127, sem downbeat), `setDownbeat` (mais próximo, empate, sem downbeat), `doubleBpm`/`halfBpm` em Linear e no-op em Dynamic, round-trip após cada operação, wiring do editor (nudge ±1/±10, BPM, modo, downbeat, invalida, botão X), layout (não sobrepor waveforms), snap (pico, ataque, robustez a batida errada, sem envelope) e fase local (exato, meio beat, trecho 460/520, antes do primeiro beat, extrapolação).
- `tests/test_library_database.cpp` — **7 casos / 227 asserções**, filter `[Database][BeatGridPersistence]`: todos passam. Incluem `saveBeatGrids`/`loadBeatGrids` separando detected/active, `replaceDetectedBeatGrid` a preservar `userEdited` byte a byte, derivar active a partir do detected, transacionalidade (trigger aborta e não deixa saída parcial), active Dynamic vs Linear, e `persistAnalysisResult` a preservar active manual, substituir auto, e a **não** combinar BPM fallback com grade anterior (mantém o BPM/grid anteriores).

Suítes relevantes que existem no binário, mas que não executei neste lote (verificado em fonte):

- `tests/test_analysis_pipeline.cpp` — "TrackAnalysisPipeline fallback DSP: BPM sem grade inventada": confirma que o fallback gera BPM, grade inválida e waveform.
- `tests/test_hotfix.cpp` — M7: análise sem grade não cria linha indecodificável em `beat_grids`; reanálise sem grade preserva a linha existente.
- `tests/test_tempo_estimator.cpp` — 7 casos do estimador de BPM/periodo (não executados neste lote, mas presentes).
- `tests/test_deck_sync*.cpp` / `[Phase]` — `tests/test_beat_grid.cpp` tem 4 casos de fase local (21 asserções), passando; o sync em si tem a sua suíte em `test_deck_sync*`.

**Teste novo de pitch, não no binário:** `tests/test_deckplayer_pitch_grid.cpp` tem 3 casos ("o pitch nao desloca a posicao audivel", "o pitch nao desloca a fase dentro da grade", controlo "sem pitch, a posicao audivel nao se mexe"). O binário não os contém (`--list-tests` sem Pitch/Grid; mtime do binário anterior ao teste e a `DeckPlayer.cpp`). Não os executei; não reconstruí.

---

## 5. TESTES AUSENTES

- **Beat jump:** nenhum teste de que o destino é um marcador da grade (e não `posição + fração×BPM`), que use a posição audível e não o read head, ou que reset o motor de tempo em key lock. Só `tests/test_deck_transport_layout.cpp` menciona Beat Jump, e é geometria.
- **Snap em áudio real:** só envelopes sintéticos; não há teste com o envelope de picos 1024 persistido, nem medição do erro de ataque/pico, nem do efeito de marcar `userEdited` e congelar a reanálise.
- **Sincronização editor↔deck:** não há teste de snap→nudge (L6).
- **Edição de BPM:** não há teste de que BPMx2/÷2 em Linear persista o BPM efetivo na biblioteca/playlist (L4), nem de que o botão seja no-op em Dynamic com feedback (L3).
- **Dynamic→Linear:** não há teste de que uma grade com variação de tempo não seja colapsada silenciosamente, nem de restore/backup (L7); não há 3/4.
- **Proveniência/conteúdo:** não há teste de `fallbackDsp` (estado morto), de substituição de ficheiro no mesmo `track_id` com fallback, nem de invalidação da grade antiga por hash (L10).
- **Limites de BPM/confiança:** não há teste de 30/300 BPM ou confiança baixa ser rejeitado (L9).
- **PPQ/seções/frase:** não há implementação, portanto nenhum teste; se for portado, precisará de testes de conversão ms↔PPQ e de frases a 4/8/16.
- **Pitch/grid atual:** o teste novo existe em fonte, mas o binário emitido não o contém; falta um build de referência ou um CI que garanta que o binário/testes estão sincronizados antes de reportar "verde".

---

## 6. RECOMENDAÇÃO DE PRÓXIMO INCREMENTO (UMA SÓ)

**Reescrever o Beat Jump como operação de grade, não de BPM nominal — e canalizá-lo pelo mesmo caminho de seek audível que o pitch acabou de corrigir.**

Concretamente: em `DeckComponent`, substituir o handler de `beatJump` (linhas 100-112) por uma função que, dada a posição **audível** e a fração em batidas, calcule o destino a partir da grade ativa — localizar o beat que contém a posição (ou o mais próximo), somar a fração, aplicar o wrap de meia batida e devolver o timestamp do beat de destino; para grades dinâmicas usar o intervalo local entre marcadores, não `grid.bpm`; e chamar `player->setAudiblePosition(destino)`, que já usa a latência de taxa-alvo e `resetForSeek` (limpando o FIFO do `TimeStretchAudioSource`). Manter o fallback BPM nominal apenas quando não houver grade utilizável, com o mesmo `setAudiblePosition`. Para qualquer seek automático (sync/pitch), aplicar o guarda de salto máximo do spec §12.2; não portar o seek incondicional do pitch, porque reintroduziria o salto que o fix 51d3187 removeu.

Critérios de aceitação:
1. Teste puro `BeatGrid::jumpTarget` com grade dinâmica 460/520 ms: o destino é um marcador ±1 ms, e uma fração de 1 a meio de batida aterra no beat de destino (não meio beat depois).
2. Teste de integração com WAV de impulso em key lock: após o beat jump, `getAudiblePositionInSeconds()` é o destino e o primeiro bloco de saída contém o impulso no destino (FIFO limpo), não o conteúdo antigo.
3. Teste de pitch/key lock: o beat jump não depende da taxa actual (usar a posição audível corrigida) e não altera a fase fora do salto pretendido.
4. `tests/test_beat_grid.cpp` ganha os casos puros; a suíte continua verde.

Isto fecha o mecanismo rekordbox §12.2/§12.6 (arredondar à batida mais próxima, wrap a meia batida, salto máximo em seeks automáticos) e resolve o mesmo tipo de defeito de relógio/estado de motor que o pitch corrigiu — sem reintroduzir o salto no pitch.
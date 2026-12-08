# Auditoria de sync — djdeck vs. rekordbox 6.6.8

**Alvo:** `djdeck` (C++17 / JUCE 9), `D:\Documentos\MAIN\05_WORK\Projetos\Dev\djdeck`, árvore em `517e78f` (working tree limpo; só há `scratch_models/` e `scratch_review/` por acompanhar).
**Especificação:** `reports/rekordbox-mecanismos-internos-668.md` — §4, §12.2, §12.3, §12.4, §12.6, §13.3.
**Método:** leitura da árvore actual (somente leitura em `Source/` e `tests/`) + execução do binário já compilado `Builds/Debug/djdeck_tests.exe`. Não compilou nada nem editou nada.
**Evidência ordenada:** código > testes > ROADMAP/CHANGELOG.
**Verificação executada:** suíte completa → `All tests passed (131587 assertions in 324 test cases)`, exit 0. Subfiltrs: `[SyncMath]` 22 casos / 138 asserções; `[SyncWiring]` 9 / 20; `[DeckSync]` 10 / 71; `[servo]` 6 / 88 (subconjunto dos 22 de `[SyncMath]`).

---

## 1. Estado actual

O sync é um par mestre/escravo com um servo de fase por razão e um único seek de alinhamento: `applySyncToSlave` escreve a razão (`Source/MainComponent.cpp:445-478`) e `alignPhaseWithMaster` faz o seek (`:498-552`), mas este último tem **apenas dois chamadores na produção** — ligar o SYNC (`:234-235`) e tornar-se MASTER (`:300-303`). Entre esses eventos a fase só se move pelo servo (`:636-672`), que corrige por razão com passo máximo de 2% e banda morta de 1% de batida (`Source/DeckSyncController.h:55-59`, `:121-137`), e **nada re-ancora a fase** quando o pitch, a posição ou a grade mudam. O servo fecha um erro de meia batida em ~11,9 s (simulação do algoritmo real, 30 Hz, 126,4 BPM); o rekordbox resolve o mesmo caso com um único seek à batida mais próxima (§12.2). A matemática está correta e testada; o *gatilho* do seek é demasiado estreito — é essa a razão pela qual o sync funciona no clique e "deixa de funcionar" no primeiro ajuste.

---

## 2. Mecanismo do rekordbox aplicável, com os números

### 2.1 O seek de alinhamento ao ajustar o pitch — `0x184a850` (§12.2)
Em cinco passos, tal como está desmontado:

1. alvo em **ms → batidas**: `ms × BPM / 60000` (literal `1.6666666666666667e-05` = 1/60000).
2. arredonda para a **batida mais próxima** — não para a anterior (`(int)(ppq/param_6) * param_6`, e soma `param_6` se a diferença for > 0).
3. se o deslocamento passar de **meia batida** (`param_6 × 0.5`), **dá a volta**.
4. converte para **amostras a 44,1 kHz**: `(60000/BPM) × deslocamento_em_batidas × (1/44.1)`.
5. **um único `seek(fade, amostras, 0)`**, mas **só se** o salto for menor que `param_5` (`maxJump`); senão devolve 0 e **não salta**.

Isto é o que impede um toque de pitch a meio da faixa de telemóver o deck uma faixa inteira: o salto é limitado e, acima do limite, a operação falha em silêncio em vez de saltar.

### 2.2 A razão de tempo — `0x184a180` (§12.3)
`(BPM do intervalo × desvio pedido) / (BPM do mestre em ms × factor de fase)`. O escravo **mede o seu próprio BPM no intervalo de batidas que o mestre pediu** e ajusta a taxa por essa razão — não copia o BPM do mestre cegamente.

### 2.3 O critério afinar vs. saltar — `0x184a480` (§12.4)
`abs(x) > 9` → salta (`FUN_141849820`); abaixo disso → ajuste fino. **A unidade não é confirmada pela spec**: o próprio relatório escreve "provavelmente 9 batidas ou 9 amostras conforme a unidade de retorno de `FUN_141849e50`". O critério é confiável; o valor 9 só como ordem de grandeza.

### 2.4 Constantes (§13.3)
| Constante | Significado |
|---|---|
| `1.5` / `8.5` | janela de contagem de batidas (só mede BPM com contagem em (1,5, 8,5)) |
| `0.001` | tolerância de sync — **0,1 %** |
| `5.0`, `1.5` | limites de desvio (unidade não detalhada no spec) |
| `60000/BPM` | ms por batida |
| `1.6666666666666667e-05` | = 1/60000 — ms → batidas |
| `44.1` / `1/44.1` | amostras por ms (relógio a 44,1 kHz) |
| `40.0` | BPM mínimo aceite em `BPMManager::0x1712a70` |

### 2.5 Modos (§4)
**Beat Sync** (BPM + posição) vs **BPM Sync** (só BPM, sem fase); `BeatSyncPolicy` por deck, alterada a eventos (`onBeatSyncPolicyChangedTask`); `enableMultiBpmSync` para passo duplo/metade. djdeck tem um único modo (beat sync, com fallback tempo-only quando falta grade) e não tem política configurável.

---

## 3. Lacunas

### L1 — Sem re-ancoramento depois de uma descontinuidade de posição (drag do position slider)
- **Descrição:** o seek de fase só corre nos dois eventos de ligação. Se o utilizador arrastar o *position slider* do escravo com o sync ligado, o playhead salta instantaneamente para outro ponto e nada devolve a fase: fica a corrigir-se pelo servo, até ~12 s. O `positionSlider` está activo durante o sync (`setSyncEngaged` desactiva só o `pitchSlider`, `DeckComponent.h:238-244`).
- **Evidência:** call sites de `alignPhaseWithMaster` = `MainComponent.cpp:235` e `:303` (únicos); `DeckComponent.cpp:489-496` (position slider → `setAudiblePosition`, sem notificar o `MainComponent`); `DeckComponent.cpp:687-688` (o timer só suprime o slider *durante* o drag — não re-ancora depois); `DeckPlayer.cpp:679-695` (`setAudiblePosition` é o seek e não tem contraparte de re-sync).
- **Severidade:** alta.
- **Correção proposta:** tornar o seek uma operação idempotente e chamá-la ao fim do drag (`sliderDragEnded` / `positionSliderDragging == false` + posição a mudar) — ou, de forma simptomática e mais robusta, o watchdog da recomendação (§6), que resolve este caso e todos os outros sem alterar event sources.

### L2 — O servo fecha a fase por velocidade com um tecto de 2%: ~11,9 s para meia batida
- **Descrição:** entre os dois eventos de seek, a fase é corrigida apenas mudando a taxa (`phaseServoFactor`: erro em fracção de batida, ganho 0,7, passo máximo 0,02, factor 0,95–1,05). Com o tecto, a deriva máximo útil é 0,02/periodo_de_batida batidas por segundo: a 126,4 BPM (≈0,475 s/batida) isso é 0,042 batidas/s, logo meia batida leva ~11,9 s. A duração **não depende do fs do timer** (o 0,02 é uma razão, não um incremento por tick: 11,87 s a 30 Hz vs 11,88 s a 60 Hz) — é o tecto que define a lentidão, não o `startTimer(33)`.
- **Evidência:** `DeckSyncController.h:55-59` (`phaseServoGain=0.7`, `phaseServoMaxStep=0.02`, `0.95..1.05`), `:121-137`; `MainComponent.cpp:636-672` (servo só com os dois a tocar; escreve a razão quando `|factor − written| > 0.0005`). Simulação do algoritmo real a 30 Hz, 126,4 BPM: 0,50 bat → 11,87 s; 0,25 → 5,93 s; 0,10 → 2,37 s; 0,02 → 0,43 s. A 140 BPM: 10,70 s para 0,5.
- **Severidade:** média (é o mecanismo certo; o problema é que é a *única* coisa entre os eventos).
- **Correção proposta:** manter o servo (fechar a pequena deriva sem salto audível) e tratar o erro grande como caso de seek, não de velocidade — ver §6.

### L3 — Não existe critério "afinar vs. saltar" (o 9 do rekordbox)
- **Descrição:** o rekordbox decide com um limiar se ajusta por taxa ou salta para a batida. djdeck não tem limiar nenhum no caminho do seek: o único gate é a banda morta de 10 ms (`MainComponent.cpp:535-540`) e o wrap a meia batida (`DeckSyncController.cpp:60-65`). O wrap faz do seek sempre "seguro" (nunca salta mais de meia batida), mas elimina a decisão: o servo tenta fechar qualquer erro por velocidade, incluindo os que deviam ser um seek único.
- **Evidência:** `DeckSyncController.h:36-41` (`phaseDeadbandSeconds = 0.010`, em **segundos**); `DeckSyncController.cpp:51-68` (wrap, sem limiar de recusa); ausência de qualquer constante/limiar de salto em `MainComponent.cpp` e `DeckSyncController.*` (grep: só os 2 call sites e a banda morta).
- **Severidade:** média.
- **Correção proposta:** expressar o limiar em fracção de batida (não em segundos) e usar o mesmo erro que o servo já calcula: acima do limiar → `alignPhaseWithMaster`; abaixo → deixar o servo. É exatamente o "9", em unidades que djdeck consegue medir.

### L4 — A banda morta do seek é absoluta (10 ms) e não é normalizada à batida
- **Descrição:** `phaseDeadbandSeconds = 0.010` é tempo absoluto, ao contrário da banda morta do servo, que é fracção de batida. 10 ms = 2,1% de uma batida a 126,4 BPM, 3,0% a 180 BPM e 0,21% a 60 BPM — ou seja, o seek declara "alinhado" num erro 2–3× maior do que o servo considera audível nos extremos rápidos. Resultado: residual de até ~10 ms (2,1% de batida a 126) e inconsistência entre os dois mecanismos.
- **Evidência:** `DeckSyncController.h:41` (`phaseDeadbandSeconds = 0.010`, comentado como "10 ms"); `MainComponent.cpp:539` (`std::abs(offset) <= phaseDeadbandSeconds`); comparar com `DeckSyncController.h:55` (`phaseServoDeadband = 0.01`, fracção de batida).
- **Severidade:** baixa.
- **Correção proposta:** comparar a fracção de batida (ou converter os 10 ms para batidas com o período local do escravo) e usar a mesma unidade nos dois mecanismos.

### L5 — BPM e grade aplicados atrasados, com o deck a tocar, não re-ancoram a fase
- **Descrição:** se a análise termina depois da faixa estar a tocar, `MainComponent` aplica `setBpm` + `applyLateGrid` ao deck sem tocar o transporte e sem re-sync. Se a grade for reposicionada (detetada vs. activa), a fracção de batida salta em até uma batida e o servo tem de recuperá-la em ~12 s. `applyLateBpm`/`applyLateGrid` dizem-no explicitamente ("NAO toca no transporte").
- **Evidência:** `MainComponent.cpp:344-359` (`setBpm` + `applyLateBpm` + `applyLateGrid`, sem chamada de sync); `DeckComponent.cpp:902-917` (não tocam no transporte nem re-ancoram); `DeckSyncController.h:127-129` (o servo corrige, mas é lento).
- **Severidade:** média (intermitente; só com análise tardia / ficheiros não analisados).
- **Correção proposta:** no mesmo ponto de aplicação (ou no watchdog), invalidar e re-ancorar quando a grade/BPM mudarem com o deck a tocar e o sync activo.

### L6 — A razão é calculada a partir dos BPM reportados, sem medição no intervalo (§12.3 não reproduzido)
- **Descrição:** o rekordbox mede o BPM do escravo no intervalo de batidas que o mestre pediu e calcula a razão a partir dessa medição. O djdeck faz `master/slave` com os BPM reportados (`DeckPlayer::getBpm()`), sem medição nem termo de desvio. Consequência: se o BPM reportado estiver desfasado em δ, a razão base está δ errada; o servo absorve até 2% (é o seu tecto) e além disso a fase deriva monotonicamente — o sync não se recupera sozinho.
- **Evidência:** `DeckSyncController.cpp:12-48` (`matchBpm` → `masterBpm / slaveBpm`, sem medição); `MainComponent.cpp:456-471` (`slaveBpm = ownPlayer->getBpm()`, `masterBpm = masterPlayer->getEffectiveBpm()`); `DeckPlayer.cpp:393` (`getEffectiveBpm() = bpm * currentSpeed`); tecto do servo em `DeckSyncController.h:57`.
- **Severidade:** média (mascarado enquanto a deteção de BPM for precisa; o tecto de 2% é o limite de mascaramento).
- **Correção proposta:** se se quiser fechar o §12.3, medir o BPM do escravo sobre uma janela de batidas (a reutilizar a grade já existente) em vez de confiar no BPM reportado; no mínimo, sinalizar quando o servo fica satúration a 0,95/1,05 durante muito tempo, porque é isso que revela uma razão base errada.

### L7 — Só existe Beat Sync; não há modo BPM Sync nem política por deck (§4/§13.3)
- **Descrição:** o rekordbox distingue "BPM e posição sincronizados" de "só o BPM" e tem `BeatSyncPolicy` por deck, com alteração a eventos. O djdeck é sempre beat sync; quando falta grade, degrada para tempo-only (`MainComponent.cpp:550-552`), mas o utilizador não escolhe o modo.
- **Evidência:** `MainComponent.cpp:530-552` (fase aplicada quando ambos os decks têm grade válida; senão só a razão); `DeckMasterState.h:14-39` (estado sem política); ausência de enum de política no árvore.
- **Severidade:** baixa (simplificação consciente; com 2 decks o modo BPM-only raramente se quer).
- **Correção proposta:** se for portar o spec, introduzir o modo como enum por deck e aplicar a política no `applySyncToSlave`; hoje não há para onde pô-lo.

### L8 — Divergência de documentação: a spec atribui o arredondamento à batida a `DeckPlayer::seek`
- **Descrição:** `reports/rekordbox-mecanismos-internos-668.md:699` diz que o arredondamento à batida mais próxima com wrap está em `DeckPlayer::seek`. Não existe `seek` em `DeckPlayer` nem em `DeckPlayer.h` (grep: o único `seek` no árvore é o `TagLib::FileStream::seek`). O home real é `MainComponent::alignPhaseWithMaster` (arredondamento + wrap + um único `setAudiblePosition`) e `DeckPlayer::setAudiblePosition` (seek compensado de latência). Não é defeito de código — é a spec estar apontada a um nome que não existe na árvore.
- **Evidência:** `reports/...-668.md:696-702`; `grep -rn "void seek|::seek(" Source/` → apenas `TagLibFileStream.cpp:146`; `MainComponent.cpp:536-547`; `DeckPlayer.cpp:679-695`.
- **Severidade:** baixa (doc).
- **Correção proposta:** corrigir a referência da spec para `MainComponent::alignPhaseWithMaster` + `DeckPlayer::setAudiblePosition`, para a próxima auditoria não voltar a procurar um símbolo inexistente.

**Nota — o que NÃO é lacuna (verificado, não assumido):** nenhum dos símbolos do sync é código morto. `matchBpm`/`syncRatioFor` → `MainComponent.cpp:462`; `alignPhaseByBeatFraction` → `:536` e testes; `phaseServoFactor` → `:645`; `needsRatioUpdate` → `:669`; `pitchOwnedByUser` → `:699` e `:702`; `DeckMasterState::setSyncFollower` → `:210`. O commit `cc49258` já tirou os helpers sem call site — a limpeza foi feita, não a lógica.

---

## 4. Testes existentes

`tests/test_deck_sync_controller.cpp` — `[SyncMath]` (22 casos / 138 asserções), incl. 6 com `[servo]` (88 asserções no subfilter):
- a razao do escravo segue o mestre; mestres iguais não mudam nada; BPM desconhecido não produz razao;
- a razao re-deriva-se quando o tempo efectivo foge; com qualquer trim, o tempo efectivo é o do mestre;
- o pitch é do utilizador só fora do escravo; a razao é truncada aos limites do motor; dentro dos limites não há truncamento;
- o ratio do sync põe o BPM do escravo no do mestre; com trim, o BPM efectivo continua a ser o do mestre; sem BPM não há razao; o ratio é estável; o trim pode levar a base ao limite do motor;
- periodos diferentes não criam erro de fase; o offset reduz-se a meia batida; sem período local não há deslocamento;
- o servo corrige a fracção de batida; tem passo máximo e tecto; tem banda morta nos dois lados do limite; reduz o erro a meia batida antes; o factor de fase multiplica a razao;
- **o servo recupera a fase sem oscilar** (simulação 90 s a partir de 0,5 de batida).

`tests/test_deck_sync_wiring.cpp` — `[SyncWiring]` (9 casos / 20 asserções):
- `applySpeedRatio` comanda o player em key lock / em vinyl sem key lock;
- o slider não é mexido pelo comando externo; depois do comando, um toque no slider ajusta a base;
- o BPM efectivo do jog vem do player;
- o botão SYNC do cabeçalho chega ao callback, ligado e desligado;
- o pitch do jog aplica-se uma vez (não base × trim) e não destroi a razão do sync;
- com o sync ligado o pitch do escravo fica desactivado (com tooltip).

`tests/test_deck_sync.cpp` — `[DeckSync]` (10 casos / 71 asserções), substrato de posição audível/lead: posição audível = read head − latência injetada (com controlo negativo); posição relativa = segundos; as duas waveforms no mesmo instante; o VU sobe no mesmo instante em que a posição audível aponta o impulso; estabilidade a 1,16×/0,86×; tabela medida do lead (0,1361 ms = 6 amostras) e controlo negativo do modelo antigo; o lead não depende do block size; `getSourceSampleRate`; `setAudiblePosition` compensa a latência do seek.

`tests/test_deck_master_state.cpp` — `[M1]` (4 casos): no máximo um master; IDs inválidos ignorados; SYNC num deck faz o outro passar a master; SYNC com deck inválido não mexe no estado.

`tests/test_deck_bpm_policy.cpp` e `test_deckplayer_pitch_grid.cpp` também tocam bordas de BPM/pitch adjacentes ao sync (não são de sync propriamente dito).

---

## 5. Testes ausentes

1. **Nenhum teste executa `MainComponent::alignPhaseWithMaster`.** O próprio `test_deck_sync_wiring.cpp:17-19` admite que a orquestração do `MainComponent` só é verificada "pela inspeção" — e `grep alignPhase tests/` só encontra a função pura `DeckSyncController::alignPhaseByBeatFraction`. Os **dois call sites** (linhas 235 e 303) e a ordem `applyMasterState()` → `alignPhaseWithMaster()` não têm cobertura executável.
2. **Nenhum teste cobre o gatilho por pitch/posição/grade.** Falta o teste que falharia hoje: posicionar o escravo fora de fase (ou dar drag no position slider) com o sync ligado e verificar que a fase se recupera — e medir o tempo. É exatamente a lacuna L1/L2, sem teste.
3. **Nenhum teste do seek em edge cases documentados pelo próprio código:** um só dos decks a tocar (o `return` em `MainComponent.cpp:509-510` — "com o escravo parado, o SYNC acerta o tempo e a fase alinha-se na mão, como no Serato" não é testado); posição antes do primeiro beat (`beatPhaseAt` inválido → tempo-only, `:550-552`); grade ausente num dos decks.
4. **Nenhum teste do critério afinar/saltar** (L3) nem do limiar de salto — não existe constante para testar.
5. **A simulação do servo usa 60 Hz** (`tick = 1.0/60.0`, `test_deck_sync_controller.cpp:459`) enquanto o timer real é 33 ms (`startTimer(33)`, `MainComponent.cpp:398`). O resultado é o mesmo (11,87 vs 11,88 s), mas o teste não prova o regime real; e não há teste que verifique a **duração** da convergência, só que ela ocorre.
6. **Nenhum teste de duas decks reais** (dois `DeckPlayer` + `MasterState` + `applyMasterState`), que seja o único jeito de provar o encadeamento mestre→escravo→razão→fase.

---

## 6. Recomendação — um só incremento

**Adicionar um watchdog de fase no `timerCallback()`, que converta o seek em mecanismo de recuperação normal e não só em evento de ligação.**

Concretamente: o timer já calcula a fracção de batida dos dois decks para o servo (`MainComponent.cpp:639-648`). Se, além disso, `|erro| > 0.1` de batida (limiar ~2,4 s de deriva a 126,4 BPM, bem acima da banda morta de 0,01) e os dois decks estiverem a tocar, chamar `alignPhaseWithMaster(slave, master)` — que já faz o seek único à batida mais próxima, com wrap a meia batida e sem salto maior que isso (`:530-547`) — em vez de deixar o servo arrastar. O mesmo código, sem event sources novos, cobre de uma só vez o drag do position slider (L1), a deriva de qualquer causa (L2), a mudança de grade/BPM tardia (L5) e dá um sinal honesto para o critério afinar/saltar (L3): abaixo do limiar, servo; acima, seek.

Porque é este e não outro: é a intervenção de menor custo com maior alvo — reutiliza a medição já feita, a função de seek já escrita e testada, e o seu resultado é limitado por construção a meia batida. Subir o fs do timer não resolve (o tecto de 2% é uma razão, não um incremento por tick: 11,87 s a 30 Hz vs 11,88 s a 60 Hz). E é testável com o teste que falta (§5.2): injectar um erro de 0,5 de batida e verificar que o seek ocorre em ~1 frame, não em ~12 s.

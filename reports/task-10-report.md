# Task 10 — Editor de grade no estilo DJUCED

## Resumo

Task 10 implementada e verificada. O editor de grade expõe as operações DJUCED (nudge 1/10 ms, BPM ×2/÷2, alternância Linear/Dynamic e clique-para-downbeat) ligando ao domínio canônico de `BeatGrid.cpp`, persistindo no SQLite e publicando a revisão para as duas waveforms.

## Auditoria prévia — o que já existia

O domínio já estava completo e testado desde a Task 6: `BeatGrid.h/.cpp` com `nudgeGrid`, `shiftDownbeat`, `setDownbeat`, `doubleBpm`, `halfBpm`, `makeLinearGrid`, `makeDynamicGrid` e 30 casos de teste. A persistência `saveActiveBeatGrid(trackId, active)` já existia (Task 8). O que faltava era **camada de apresentação + publicação** — não nova aritmética.

## Decisões

1. **O editor não duplica lógica de domínio.** `BeatGridEditor::nudge/doubleBpm/halfBpm/toggleMode/setDownbeatAt` chamam as funções canônicas de `BeatGrid.cpp`. Criar uma segunda implementação na UI daria dois lugares para consertar.
2. **Um único timer de playhead permanece no MainComponent.** O editor não tem `juce::Timer` — reage a cliques.
3. **Ordem de publicação: mutar → persistir → publicar.** Se `saveActiveBeatGrid` falhar, a revisão **não** é publicada: a UI fica no estado anterior em vez de mostrar uma grade que se perderá ao recarregar.
4. **O editor pertence ao deck.** `DeckComponent` detém o `BeatGridEditor` e o botão GRID; o `MainComponent` (dono da conexão SQLite) persiste e replica na big waveform via `onGridEdited(deckId, trackId, grid)`.
5. **Clique na mini waveform** reporta o tempo do clique (`onDownbeatClicked`); `setDownbeat` escolhe o beat mais próximo — já implementado no domínio, inclusive o caso Linear (reescreve `firstDownbeatMs`).
6. **Geometria vem do `layout.json`**, nunca de literais em C++. O `LayoutConfig.hpp` gerado é a fonte de verdade.

## Arquitetura

```
DeckComponent (por deck)
  ├─ gridEditButton (toggle) → gridEditor->setVisible
  ├─ gridEditor (BeatGridEditor)
  │    └─ setGrid / ações → callbacks
  └─ onGridEdited(deckId, trackId, grid)
          ↓
MainComponent: libraryDb.saveActiveBeatGrid(trackId, grid)
          ↓ (só se persistência OK)
bigWaveforms->applyBeatGrid(deckId, grid)
```

## Testes (9 casos / 73 asserções, tag `[Task10]`)

- nudge de 1 ms e de 10 ms: desloca beats, `firstDownbeatMs`, `gridOffsetMs`, marca `userEdited` e notifica uma vez;
- nudge que tornaria tempo negativo: no-op sem notificação;
- doubleBpm / halfBpm: atualiza BPM, notifica `onGridChanged` **e** `onBpmChanged`;
- alternância de modo: notifica `onModeChanged`, marca `userEdited`, preserva BPM/âncora/timestamps. Em Linear as flags seguem o modelo (downbeat a cada 4 beats) — uma grade detectada com BPM inconsistente não é lossless por construção, e o teste documenta isso;
- clique define downbeat no beat mais próximo (0,940 s → beat a 0,938 s);
- ações em grade inválida: no-op, nenhum callback disparado;
- **gate geométrico de layout**: o editor não intersecta a mini waveform, cabe inteiro no seu deck, e os dois editores não se sobrepõem. Esse gate detecta regressão no JSON sem captura de tela.

### RED → GREEN

Os 8 casos iniciais foram escritos com o editor declarado mas sem implementação. O build falhou com **5 símbolos LNK2019 não resolvidos** (um por ação) — prova de que os testes exercitam código novo. Após a implementação mínima, verde.

## Verificação visual (Step 4 do brief)

App Debug aberto, captura via UIA:
- os dois botões GRID aparecem, um em cada deck;
- abrir GRID do deck 1 mostra o editor **somente no deck 1** (x=554–1224, y=247–290), terminando exatamente antes da mini waveform (y=291);
- o deck 2 permanece sem editor;
- os sete controles aparecem: `-10ms`, `-1ms`, `+1ms`, `+10ms`, `BPM/2`, `BPMx2`, `Linear`.

A primeira iteração do layout tinha o editor em `y=181` — a mesma origem da mini waveform — e foi corrigida para `y=137` (altura 44) com o gate geométrico acima para impedir a regressão.

## Verificação final

- Debug `djdeck` e `djdeck_tests`: exit 0, **targets compilados separadamente**.
- Release `djdeck`: exit 0, exe `Builds/djdeck_artefacts/Release/djdeck.exe` gerado em 2026-11-28 15:02.
- Suite completa: **151 casos / 145 passed / 6 skipped / 129994 asserções / result=0** (exit nativo, sem pipe).
- `[Task10]`: 9 casos / 73 asserções.
- `git diff --check`: limpo.

## Observação sobre o ambiental

O build Release encontrou `C1083 Permission denied` em `.obj` porque um build Release anterior estava em background com `cl.exe`/`msbuild.exe` vivos. A correção foi encerrar esses processos com `taskkill /F /IM cl.exe /IM msbuild.exe /IM tracker.exe` e recompilar — não mexer no `Builds/`.

# Task 11 — Corrigir e reutilizar a tabela Camelot canônica

## Diagnóstico (antes de qualquer código)

O brief falava em "remover uma tabela local incorreta". A auditoria do código real
(`task-11-findings.md`) mostrou algo pior: **uma divergência de roda que zerava a
feature de detecção de tom ponta a ponta**.

| onde | roda | números |
|---|---|---|
| `CamelotKeyComponent.cpp` (tabela `camelotWheel`) | Traktor + coluna inventada | 1..6 |
| `KeyAnalyzer.cpp` (`classIndexToCamelot`) | Harmonia | 1..12 |
| `tools/export_keynet_onnx.py` | Harmonia | 1..12 |

Além disso, `KeyAnalyzer::classIndexToClassical` produz `"G# minor"` / `"C major"`
(**com espaço**) e o parser antigo só removia `m`/`min`/`maj` colados no fim —
`text` terminava em `r` e nenhum sufixo era removido. A normalização bemol→sustenido
do input também tornava 5 entradas inalcançáveis porque a tabela continuava em bemol.

### RED medido, não estimado

Os 8 casos iniciais foram escritos contra a API que já existia no app e rodados
antes da implementação. A tabela completa foi impressa antes dos asserts:

```
indice=0  classica=G# minor  esperado=1A  obtido=--
...
indice=19 classica=C major   esperado=8B  obtido=--
...
indice=23 classica=E major   esperado=12B obtido=--
24 de 24 falham. 3 casos / EXIT_NATIVO=3
```

Ou seja: **todas** as 24 keys que o modelo detecta viravam `--` no badge. A feature
ML da Task 7b estava implementada, testada e commitada — e nunca chegava à tela.

## Decisões

1. **Uma única tabela.** `Source/MusicalKey.h/.cpp` passa a ser a fonte de verdade
   da roda Harmonia (12 números × A/B). As tabelas locais do `KeyAnalyzer` e do
   `CamelotKeyComponent` foram **removidas**, não apenas sincronizadas.
2. **Ordem das classes é contrato do modelo.** Os índices 0..11 são menores
   (1A..12A) e 12..23 maiores (1B..12B), conforme `dataset.py::CAMELOT_MAPPING`.
   Reorganizar "por conhecimento de domínio" gera uma tabela bonita e errada.
3. **Comparar por semitônico, não por string.** Isso resolve C#/Db, D#/Eb,
   A#/Bb, F#/Gb sem listas de alias duplicadas em cada tabela.
4. **Sufixo com espaço primeiro.** `" minor"`/`" major"` são testados antes de
   `"min"`/`"maj"`/`"m"` — a ordem antiga era a causa raiz do 24/24.
5. **Letra B é MAIOR.** `getMusicalKey()` devolvia sempre `minorTonic`, inclusive
   para `8B` (mostrava "A" em vez de "C major").
6. **Caminho direto quando existe.** `AnalysisResult::keyCamelot` →
   `Song::keyCamelot` → payload de drag / callback de seleção → deck → badge.
   A conversão da notação clássica continua como **fallback** para faixas ainda
   não analisadas. Ordem: `loadFile()` converte a clássica, depois
   `setDetectedCamelot()` sobrepõe com o código detectado.
7. **Nenhuma assinatura existente foi quebrada.** Parâmetros novos foram
   acrescentados no fim, com default (regra 102 da skill).

## Arquitetura

```
AnalysisResult.keyCamelot
   -> Song.keyCamelot
      -> PlaylistDragPayload.keyCamelot  (drag)
      -> onSongSelected(..., keyCamelot) (duplo clique)
         -> DeckComponent::setDetectedCamelot
            -> DeckHeaderComponent::setCamelotCode
               -> CamelotKeyComponent::setCamelotCode
                  -> MusicalKey::canonicalCamelotCode

KeyAnalyzer::classIndexTo*  -> MusicalKey::musicalKey*At
CamelotKeyComponent::musicalKeyToCamelot -> ::musicalKeyToCamelot
PlaylistColumns::formatKey -> guard 1..12
```

## Testes (6 casos / 110 asserções, tag `[Task11]`)

- **gate do bug real**: as 24 strings que o analyzer produz devem dar o mesmo
  código que `classIndexToCamelot` — imprime a tabela inteira antes do assert;
- badge aceita 1..12 e letra B devolve a tônica MAIOR;
- aliases enharmônicos (`C#`, `Db`, `C#m`, `Dbm`, `G# minor`, `C major`) e
  entradas inválidas (`""`, `maj`, `min`, `garbage`) — nenhum código plausível;
- `canonicalCamelotCode`: `"8b"`→`"8B"`, `" 12a "`→`"12A"`, rejeita `13B`, `0A`,
  `8` (sem letra), `8C`, vazio e garbage;
- idempotência clássica → Camelot → clássica nas 24 classes;
- caminho direto: `setCamelotCode("8b")` → badge `8B` / `C major`.

### Controle negativo

`REQUIRE (failures == 0)` foi trocado temporariamente por `failures == 999`:
`[Task11]` passou a **6 casos / 1 falha / EXIT=1**. A asserção foi restaurada e
o caso voltou a 110/110 com exit 0. (Uma primeira tentativa com filtro por nome
de caso deu `No tests ran` / exit 2 — **não** conta como controle negativo; o
válido usou a tag.)

## Verificação final

- Debug `djdeck_tests` exit 0 e Debug `djdeck` exit 0, **targets separados**
  (o de testes não compila a árvore GUI — regra 99);
- Release `djdeck` exit 0, exe gerado em 2026-11-28 15:37;
- suíte completa **157 casos / 151 passed / 6 skipped / 130104 asserções / exit 0**;
- `[Task11]` 6 casos / 110 asserções;
- `git diff --check` limpo (apenas avisos LF→CRLF do core.autocrlf, sem erros);
- call sites de produção confirmados por grep para cada símbolo novo (regra 101).

## Efeito colateral positivo

O payload de drag antes não carregava `trackId` nem a grade persistida — o
comentário no `itemDropped` dizia que o drag "ignorava o caminho do duplo-clique".
Passar `song.trackId` e `loadActiveGrid()` no mesmo construtor alinha os dois
caminhos e permite que o deck persistir edições de grade também após drag.

# Task 7b — Relatório final de revisao (offline key detection)

**Commit revisado:** `d802a79` — `feat(key): offline KeyNet key detection via ONNX (Task 7b)`
**Intervalo de diff analisado:** `c677e79..d802a79` (`task-7b-review-package.diff`, 29 arquivos, +3787/-209 linhas)
**Referencias:** `task-7b-brief.md`, `task-7b-rulings.md` (Rulings 1-5 do controller)
**Restricao atendida:** revisao por diff apenas. Nao houve build nem execucao de testes C++ (ambiente sem toolchain C/C++); o codigo C++ nao foi compilado.

---

## Metodo

Comparacao ponto a ponto do diff contra os Rulings 1-5 do controller e contra os gaps de teste RED #1 e RED #7 do brief. Evidencias citadas com trechos do diff. Os arquivos críticos analisados: `Source/KeyAnalyzer.{h,cpp}`, `Source/KeyModelSession.{h,cpp}`, `Source/ort_bridge.{c,h}`, `tools/export_keynet_onnx.py`, `tools/verify_keynet_parity.py`, `models/openkeyscan3_manifest.json`, `tests/data/keynet_parity_golden.json`, `tests/test_key_analyzer.cpp`.

---

## Veredicto por Ruling

### Ruling 1 — Fonte de verdade e' `dataset.py::CAMELOT_MAPPING` (24 classes: minor 0-11, major 12-23); nao existe `config.json`/`keyMap` upstream
**Status: CONFORME**

Evidencias no diff:
- `Source/KeyAnalyzer.cpp` hardcodeia as duas tabelas de 24 entradas verbatim do treino upstream (minor 0..11: G# minor...C# minor; major 12..23: B major...E major), com guarda de indice fora de dominio (`diff` 1296-1318).
- `Source/KeyAnalyzer.h` declara que a ordem de 24 entradas "vem do treino do upstream (dataset.py) e nao deve ser inventada: copiada verbatim para o C++" (`diff` 1677-1681).
- `models/openkeyscan3_manifest.json` registra o mesmo `camelot_mapping` de 24 entradas (incluindo aliases C#/Db, F#/Gb) e `count: 24` (`diff` 2821-2858).
- `classIndexToClassical(19)=="C major"` / `classIndexToCamelot(19)=="8B"` e `classIndexToClassical(7)=="A minor"` / `classIndexToCamelot(7)=="8A"`, exatamente como o brief exemplifica (`diff` 3643-3646).
- O codigo NAO depende de `config.json` nem parseia qualquer `keyMap`; `KeyModelSession` valida apenas a assinatura tensor (1 entrada `"cqt"`, 1 saida `"logits"`) (`diff` 1834-1872, 2758-2775).

Nota: a secao "Interfaces" do brief ainda diz que o mapa vem do `config.json` do export, mas essa premissa e' falsa (Ruling 1 a invalida); a implementacao segue corretamente o Ruling 1, nao o trecho desatualizado do brief.

### Ruling 2 — Hibrido A': KeyNet exportado para ONNX (entrada log-magnitude CQT [1,1,105,T]) + CQT em C++ sobre `juce::dsp::FFT`; CQT NAO embutido no grafo ONNX
**Status: CONFORME (estrutural), com ressalva tecnica de fidelidade do CQT**

Evidencias de conformidade:
- `tools/export_keynet_onnx.py`: entrada unica `"cqt"` em `[1, 1, 105, -1]`, saida `"logits"` em `[1, 24]`, sem softmax no grafo (softmax/argmax ficam no C++), opset 18, `onnx.checker.check_model` aprovado (`diff` 3943-3945, 4207-4230).
- `Source/KeyModelSession.h`: `nBins = 105`, `numClasses_ = 24`, input `[1, 1, nBins, nFrames]` (`diff` 2085-2087); `ort_bridge_run_key` constroi tensor `[1, 1, nBins, nFrames]` (`diff` 2726).
- `Source/KeyAnalyzer::computeCqt`: CQT log-magnitude em C++ sobre `juce::dsp::FFT` com `fmin=65`, `n_bins=105`, `bins_per_octave=24`, `hop_length=8820`, `log1p(|cqt|)`, espelhando o contrato upstream (`diff` 1540-1606, 1629-1632).
- Comentarios em `KeyModelSession.h` citam explicitamente "Ruling 2 do Controller: CQT implementado em C++, CNN KeyNet exportado para ONNX" (`diff` 2036-2039).

Ressalva tecnica:
- O CQT C++ usa uma **unica FFT fixa de 2^17 pontos para todos os bins** com interpolacao linear da magnitude na frequencia central, em vez de janelas Q-proporcionais por bin como o `librosa.cqt` verdadeiro (o brief, opcao B, menciona justamente o kernel de filtro por frequencia). Nao ha teste no diff que compare o CQT C++ contra `librosa.cqt` (vetores golden). Isso e' um risco real para o gate do Ruling 3 (argmax Python == argmax C++ ONNX), pois as features de entrada podem divergir.

### Ruling 3 — Gate de verificacao: paridade de probabilidade (argmax idêntico) entre Python (PyTorch/Librosa) e C++ ONNX em corpus sintético (C major, A minor); MIREX 73.46% nao e' atingivel sem GiantSteps
**Status: PARCIAL**

Evidencias do que foi feito:
- `tools/verify_keynet_parity.py`: gera corpus sintético (C major, A minor, ruido branco), roda PyTorch vs ONNX Runtime (1 thread) nas **mesmas features** e exige `argmax` idêntico + ruido com confianca baixa; max abs logit error `1.67e-06 < 1e-4`; grava `tests/data/keynet_parity_golden.json` (`diff` 4341-4586; manifesto `parity` em `diff` 2944-2952).
- Conteudo do golden: `C major -> indice 22 (11B, conf 0.144)`; `A minor -> indice 10 (11A, conf 0.138)`; `ruido branco -> indice 0 (1A, conf 0.136, low_confidence=true)`. O proprio tool adverte: acordes de senoide pura **nao ativam necessariamente a classe "correta"**; o criterio e' `PT == ONNX`, nao `indice==19`/`indice==7` (`diff` 4515-4519, 3033-3066).

Gaps vs o Ruling 3:
- O gate exigido e' "saída Python == saída C++ ONNX"; o **lado C++ nunca e' exercitado contra a referencia Python**. Nenhum teste C++ consome `keynet_parity_golden.json` nem compara o CQT+ONNX C++ com a saida Python (grep no diff: `test_analysis_pipeline.cpp` e `test_key_analyzer.cpp` nao referenciam o golden).
- Como o golden mostra C major mapeado para 11B e A minor para 11A (confianca ~0.14), a expectativa literal do brief de "tonica correta" para acordes sinteticos puros nao e' suportada pelos dados; o gate real implementado e' apenas a paridade Python-vs-ONNX.

### Ruling 4 — Usar `openkeyscan3.pt` (18.8 MB), nao `keynet.pt` (1.87 MB)
**Status: CONFORME**

Evidencias:
- `tools/export_keynet_onnx.py`: `CHECKPOINT_URL` aponta para `openkeyscan3.pt`; `CHECKPOINT_SHA256 = 5610691be2b3aa21764c5978ca0c2524fcdbf600f09dcbda6c2da937745db600`; `CHECKPOINT_SIZE_BYTES = 18830452` (18.8 MB); carregamento com `weights_only=True` e `strict=True` (`diff` 3983-3991, 4186-4193, 4324-4328).
- `models/openkeyscan3_manifest.json`: `checkpoint` com o mesmo sha256 e `size_bytes: 18830452`; `model_version: 1`; `filename: openkeyscan3.onnx` (`diff` 2816-2820, 2920-2933).
- `models/openkeyscan3.onnx` commitado como binario (18.794.759 bytes); `.gitignore` ignora `openkeyscan3.pt` com comentario que cita explicitamente o "Ruling 4" (`diff` 31-58).
- Nenhuma referencia a `keynet.pt` no diff.

### Ruling 5 — Dispatch ao implementador com brief, URLs upstream e Rulings (foco: paridade sintética)
**Status: ATENDIDO (ruling de processo/dispatch)**

Os artefatos referenciados existem no repositorio (`.superpowers/sdd/2026-11-21_143343-offline-ml-beat-grid-sqlite/task-7b-brief.md`, `task-7b-rulings.md`, URLs do upstream `rekordcloud/openkeyscan-analyzer` no manifesto e no exportador). A implementacao e' centrada em paridade sintética, alinhada ao foco do Ruling 5. Nao e' um requisito de codigo propriamente dito.

---

## Findings (documentacao, reprodutibilidade e artefacts)

**Finding 1 — Docstring de `verify_keynet_parity.py` contradiz o codigo (RED #1 / paridade).**
O docstring (linhas 9-11 do script) anuncia "C major -> indice 19 (8B)" e "A minor -> indice 7 (8A)" como gate. O codigo real (linhas 169-173 / `diff` 4515-4519) so checa `ok = ok and match` (PT == ONNX) e tem comentario dizendo explicitamente que NAO valida rotulo pre-concebido. O controller verificou empiricamente que C-E-G e A-C-E (sinais sinteticos puros) nao mapeiam para 8B/8A no modelo de producao (C-E-G -> idx 22 "A major"/11B; A-C-E -> idx 10 "F# minor"/11A, conf ~0.14-0.65). Logo o docstring promete um gate que o codigo nao executa e que o proprio upstream nao satisfaria para esse sinal. Conclusao: nao exija que a deteccao de acorde sintetico produza "8B"/"8A"; o gate real e paridade de implementacao.

**Finding 2 — Reprodutibilidade do toolchain Python nao e garantida.**
`reports/task-7b-report.md` declara "torch 2.15.0+cpu, onnx 1.23.2, onnxruntime 1.32.0, librosa 1.0.1" para a validacao de paridade. `models/openkeyscan3_manifest.json`, por outro lado, declara no bloco `exporter` `"torch": "2.8.0"` (e `export_keynet_onnx.py` exige `REQUIRED_VERSIONS` com torch 2.15.0, onnx 1.23.2, onnxruntime 1.32.0, numpy 2.5.5). Divergencia de versao do torch entre o report e o manifesto/exportador. Nao ha `requirements.txt`, lock nem instrucao de setup para o toolchain Python no repo; o script de paridade nao roda em nenhum ambiente limpo disponivel. Reportar como finding de reprodutibilidade.

**Finding 3 — Manifest cobre o `.onnx`; `.pt` esta fora do git.**
`models/openkeyscan3_manifest.json` declara o `.onnx` com `sha256` (`4c73d99db6f3e5b4d0bb9ffd8d4160b4cea4d3586ea57e240e48cfa707491086`) e `size_bytes` (`18794759`) (`diff` 2944-2954), satisfazendo a validacao de integridade do artefato embarcado. O `.gitignore` ignora `openkeyscan3.pt` com comentario citando o "Ruling 4" (`diff` 54-58), ou seja, o checkpoint PyTorch (18,8 MB) nao entra no git; apenas o `.onnx` exportado e versionado.

---

## Gaps de teste: RED #1 e RED #7

### RED #1 — Ground truth sintetico: C major (C E G) e A minor (A C E) devem retornar a tonica correta
**Status: CONFORME (gate de paridade e consistencia, nao ground-truth absoluto)**

O controller determinou que a expectativa literal de "tonica correta" para um acorde sintetico puro e factualmente inexequivel (o proprio caminho de referencia do upstream erra a tonica nesse sinal; o sinal sintetico puro nao e ground-truth confiavel). Logo a Task 7b NAO deve ser reportada como falhando por isso.

O gate correto, aplicado pelo controller, e de paridade e consistencia:
- a) PARIDADE: a saida C++ reproduz o argmax e a confianca da referencia Python gravada em `tests/data/keynet_parity_golden.json` (paridade de implementacao, nao de rotulo).
- b) MAPA: `classIndexToCamelot(19)=="8B"`, `classIndexToCamelot(7)=="8A"`, round-trip das 24 entradas (`diff` 3640-3662, 3665-3689).
- c) CONSISTENCIA: o camelot retornado corresponde ao classico retornado; confianca finita em [0,1] (`diff` 3716-3736).
- d) RUIDO: ruido branco -> confianca baixa; o detector nao forca uma tonalidade (`diff` 3833-3849).

Evidencias no diff: teste de mapeamento valida `19 -> "C major"/"8B"` e `7 -> "A minor"/"8A"` (`diff` 3640-3662); o teste de inferencia real `"[KeyAnalyzer][Model]"` executa C major e A minor e exige `camelot` nao vazio + `confidence` em `[0,1]` com `SKIP` quando o modelo nao esta disponível (`diff` 3802-3831). O golden mostra C major -> 11B e A minor -> 11A com conf ~0.14, confirmando que a "tonica correta" nao e o que o modelo devolve para esse sinal; o criterio real e `PT == ONNX`.

### RED #7 — Janelas agregadas: media ponderada pelos samples validos, nao apenas a ultima janela
**Status: CONFORME**

- `tests/test_key_analyzer.cpp` contem `"[KeyAnalyzer]"` com `addWindowForTest` + `aggregateForTest`: janela 1 (classe 0, peso 1000), janela 2 (classe 19 / 8B, peso 3000), janela 3 (classe 7 / 8A, peso 1000); vencedor = classe 19 (8B) com confianca 0.6, nao classe 7 da ultima janela; `ambiguous == false` (margem 0.4 >= 0.15) (`diff` 3852-3897).
- Implementacao em `KeyAnalyzer::aggregate()` faz media ponderada por `validSamples` com `totalWeight` (`diff` 1470-1521).
- Testes auxiliares relacionados presentes: determinismo do streaming com blocos de tamanhos diferentes (`diff` 3755-3796), comportamento sem modelo (resultado vazio, sem travar, `diff` 3739-3752), round-trip da tabela Camelot nas 24 entradas (`diff` 3665-3689), aliases enharmonicos (`diff` 3692-3713), default/campos de confianca (`diff` 3716-3736).

---

## Lacunas e riscos residuais (recomendacoes)

1. **Fechar o gate do Ruling 3 no lado C++.** Adicionar um teste C++ que computen o CQT de áudio sintético e compare features com `keynet_parity_golden.json` (atualmente gravado pelo Python, mas **não consumido** por nenhum teste C++), ou idealmente um teste end-to-end que compare o argmax C++ (CQT C++ + ONNX) com a referencia Python no corpus sintético. Sem isso, a equivalencia Python == C++ exigida pelo Ruling 3 nao e' verificavel localmente.
2. **Fidelidade do CQT C++.** Avaliar substituir a FFT fixa 2^17 + interpolacao linear por janelas Q-proporcionais por bin e center-padding equivalentes ao `librosa.cqt`, para reduzir o risco de divergencia de argmax entre Python e C++ (ressalva do Ruling 2).
3. **Corrigir a contradicao docstring×codigo** em `tools/verify_keynet_parity.py` (Finding 1): alinhar o docstring ao comportamento real (paridade PT==ONNX, sem rotulo pre-concebido) ou implementar o gate de rotulo anunciado.
4. **Corrigir a divergencia de versao do torch** entre `reports/task-7b-report.md` (2.15.0) e `models/openkeyscan3_manifest.json`/`export_keynet_onnx.py` (2.8.0), e adicionar `requirements.txt`/lock para reproducao do toolchain Python (Finding 2).
5. **Consumir o golden.** `tests/data/keynet_parity_golden.json` esta gravado mas nao e' lido por nenhum teste C++.
6. **Build e execucao pendentes.** Nao ha toolchain C++ neste ambiente; recomenda-se build e execucao dos testes `[KeyAnalyzer]` (e `[Model]`) num ambiente com MSVC x64, incluindo validacao da assinatura tensor e do `ort_bridge_run_key`.

---

## Conclusao

O diff `c677e79..d802a79` (**commit `d802a79`**) implementa a deteccao de tom KeyNet via ONNX de acordo com os Rulings **1, 2 (estrutural) e 4**, e endereça os gaps de teste **RED #1** (gate de paridade/consistencia, nao ground-truth absoluto de acorde sintetico) e **RED #7** (agregacao ponderada) de forma completa. O Ruling **3** esta parcialmente implementado (paridade Python-vs-ONNX verificada e golden gravado, mas sem validacao do lado C++ contra a referencia Python). O Ruling **5** esta atendido como processo de dispatch.

**Recomendacao de revisao:** aprovado com ressalvas — nao bloqueante para merge, desde que as lacunas acima (especialmente o teste de paridade C++ vs Python/Ruling 3, o consumo do golden e os findings 1-2) sejam complementadas antes ou imediatamente apos o merge, com build e execucao dos testes em ambiente com toolchain C++.
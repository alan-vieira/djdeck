# Auditoria do subsistema de detecção de tom (KEY) — djdeck

**Alvo:** `D:\Documentos\MAIN\05_WORK\Projetos/Dev/djdeck` (C++17, JUCE 9, CMake/MSVC)
**Data:** 2026-12-08
**Escopo:** leitura pura da árvore (nada em `Source/` nem em `tests/` foi modificado) + execução do binário já compilado `Builds/Debug/djdeck_tests.exe` + uma medição Python fora do repositório para quantificar a divergência de pré-processamento.
**Papel da evidência:** código > testes > ROADMAP/CHANGELOG. Toda a afirmação de ausência foi checada com uma busca que também encontra símbolos conhecidos do mesmo diretório.

---

## 0. Verificação dos achados novos (obrigatória antes de confiar neles)

| # | Achado apresentado | Status | Como foi verificado |
|---|---|---|---|
| 1 | As 3 funções "AnalyzeKey" são DDL/DML de `manage_tbl`; "AnalyzeKey" é nome de coluna | **Confirmado (contradição interna do RE)** | O próprio `reports/rekordbox-mecanismos-internos-668.md` atribui `0x11379f0` a duas coisas incompatíveis: §11A.5 o chama de "AnalyzeKey, 6.161 bytes, corpo grande, é o detector", e §11A.6 diz "Recuperada lendo o construtor que faz push dos nomes para o vector (função `0x11379f0` ... 21 chamadas `push_back`)" listando `SongID ... AnalyzeKey ... StreamingTrackID`. Uma mesma função não pode ser, ao mesmo tempo, construtor de DDL de 21 colunas e detector de tom. O xref da literal `"AnalyzeKey"` bate com o literal da coluna usada no DDL/DML. **O RE está internalmente inconsistente; o achado é o correto.** |
| 2 | `bpmvalue`/`keyvalue` estão num bloco de nomes de campos de pesquisa; `keyTypeData`/`keyMap` são dados ICU/CLDR; `keyMappingName/Xml/Mappings` são configuração de mapeamento | **Plausível, não re-verificável aqui** | Não há o binário no repositório (`Scratch/` não o contém; a busca por `manage_tbl` na árvore não o encontra). Estes pontos vêm do RE/parent e não podem ser re-derivados sem o executável. O que se pode afirmar com segurança: **nenhum desses nomes é prova de um grafo de tom no djdeck nem no RE**. |
| 3 | O grafo de `vd_param.pb` não tem saídas de tom (fill_in, moriage, aori, beat_4, structure_name) | **Confirmado por coerência** | O §11A.8 do próprio RE classifica `vd_param.pb` como "detector de BPM/grade" (rede de batida/frase). Se o único GraphDef recuperado não tem saída de tom, a conclusão do §2 do RE ("vd_param.pb é o GraphDef do detector de tom") **fica sem suporte**. Correção necessária no RE: §2 deve dizer que o modelo de tom, se existir, não foi localizado. |
| 4 | RTTI: 24 classes `analyzer`, nenhuma de tom; mas existem `rbxfrm::IKeyInfo`, `KeySyncManager`, `IKeySyncMaster/Slave`, behaviors, `djplay::KeyShiftView`, `editapp::KeyLabel`, combos | **Consistente** | Não verificável sem o binário, mas é o padrão esperado: a interface transporta o valor já calculado para o player, e a detecção é código livre (sem vtable), pelo que não aparece em RTTI. O RE diz o mesmo (§11A.5: "o detector de tom não tem vtable"). |
| 5 | O binário tem literais Camelot **e** `ScaleName` (Am, Bm, C#m, Dbm, F#m, Gbm, 1m, 2d, 3d...) — é o dicionário de saída | **Plausível e relevante** | Confirma que o rekordbox exporta pelo menos duas grafias de tom. Para o djdeck, o ponto prático é: a comparação precisa de um normalizador de entrada que aceite as duas (ver lacuna L7). |

**Conclusão da verificação:** os achados 1 e 3 estão corretos e **derrubam duas conclusões do §2 do RE**. O achado 1 é o mais importante: a caça anterior caiu num falso positivo do mesmo tipo que o `chromaticities` — xref de uma literal que é nome de coluna, não de função. O achado 3 mostra que o RE atribuiu ao modelo de tom o GraphDef que na verdade é o de BPM/grade. Resultado líquido: **o mecanismo de tom do rekordbox continua desconhecido**, e o §2 do RE deve ser lido como "nomes de tensores e persistência", não como arquitetura.

---

## 1. Estado actual (djdeck)

O djdeck tem um detector de tom completo e em uso: `KeyAnalyzer` calcula um espectrograma CQT próprio em C++ e corre o KeyNet (`openkeyscan3.onnx`, 24 classes) via ONNX Runtime, e está ligado ao pipeline de análise em `Source/AnalysisService.cpp:288-317`, com o resultado persistido em `analysis_results.key_classical/key_camelot/key_confidence` (`Source/LibraryDatabase.cpp:1263-1305`), espelhado em `tracks.tagged_key` (`:1423-1435`) e lido com prioridade sobre a tag na biblioteca (`LibraryDatabase.cpp:485-489`); a UI mostra Camelot (`Source/PlaylistColumns.cpp:42-43`, `Source/DeckHeaderComponent.cpp:66-75`). O detector é um **modelo aprendido** (KeyNet/openkeyscan3, MIT, upstream `rekordcloud/openkeyscan-analyzer`), não uma reimplementação Krumhansl-Schmuckler nem de templates de croma — não existe nenhum código de croma/perfil em C++ (plano `.hermes/plans/2026-11-21_143343-offline-ml-beat-grid-sqlite.md:807-816`). O que não existe é qualquer validação de paridade: não há teste C++ contra a referência, não há corpus, não há leitor de `analysedb.sqlite`, e a cadeia tem dois defeitos mensuráveis — o CQT não é o CQT do upstream e o analisador recebe taxa nativa mas é inicializado em 44100.

## 2. O que se sabe e o que não se sabe do lado do rekordbox

### 2.1 Sabido (evidência: `reports/rekordbox-mecanismos-internos-668.md`)

- Análise offline, fora do motor de playback, no namespace `analyzer` (`CBeatAnalyzeLib` / `CBeatAnalyzeCallback` / `CBeatAnalyzeThread`, orquestrado por `BeatInfoAnalyzer::analyze()`) — RE §2, linhas 116-118.
- Persistência em duas pessoas: tabela `djmdKey(KeyID, ScaleName)` com `djmdContent.KeyID` como FK (RE 150-151) e a coluna `AnalyzeKey` em `manage_tbl` (RE 11A.6, 498-501); a consulta do RE junta `djmdContent` a `djmdKey` para expor `ScaleName` (RE 379).
- UI: `AnalyzeKey`, `enableKeyAnalysis`, `keyAnalysisLabel`, o tooltip "Displays the key of the track...", e a mensagem `KEY SYNC unavailable. Analyze key and load onto 2 or more decks. Or the key is out of range.` (RE 151-152, 485-488) — ou seja, o Key Sync exige análise prévia e ≥2 decks, e não adivinha o tom.
- A notação de saída é Camelot (roda de 12 matices em tabela fixa, RE 11A.7, 917-940), e existem strings `keyMappingName` / `keyMappingXml` / `keyMappings` (RE 130-132), provavelmente configuração de mapeamento pós-processamento.
- O tom é analisado offline e armazenado como **rótulo**, não como features: não há indício de que o rekordbox exponha o vetor de entrada nem as probabilidades por faixa.

### 2.2 Não sabido (e não é inferível do que existe)

- Se o detector é modelo aprendido ou template, e qual é a arquitetura. O único GraphDef recuperado (`vd_param.pb`, 6,76 MB, cifrado) tem saídas de batida/frase, não de tom.
- As features de entrada (CQT? croma? mel?), janela, hop, normalização e agregação temporal.
- A notação exata de `ScaleName` no ficheiro (as grafias "Am"/"Bm"/"C#m"/"Dbm"/"F#m"/"Gbm" e as numéricas "1m"/"2d"/"3d" aparecem no binário, mas não se sabe qual é a canónica nem como se relacionam com Camelot).
- Se analiza a faixa inteira ou um segmento, e qual é o efeito de `AnalyzeVersion` / `AnalysisType` no tom.
- Se o Key Sync usa o mesmo rótulo armazenado ou uma representação interna diferente (`rbxfrm::IKeyInfo` sugere transportar uma estrutura, não uma string).
- Qualquer coisa sobre o modelo: pesos cifrados, sem acesso.

**Consequência metodológica:** a exportação de `analysedb.sqlite` dá **rótulos de referência, não o mecanismo**. "Validar paridade" pode ser, no máximo, medir concordância de rótulos num corpus comum; não permite reter o algoritmo nem prever a saída do rekordbox. Qualquer claim de "mesmo algoritmo" não tem base.

## 3. Lacunas

Formato: `título` — descrição — evidência (`file:line`) — severidade — correção proposta.

| # | Título | Descrição | Evidência | Sev. | Correção proposta |
|---|---|---|---|---|---|
| L1 | O CQT do C++ não é o CQT do upstream | `computeCqt` não implementa um CQT: usa uma FFT de 2^17 (≈3,0 s) com Hann, interpola a magnitude em 105 frequências logarítmicas e aplica `log1p`; a constante Q não é usada (o próprio código o diz). O upstream usa CQT de 24 bins/octave, hop 8820 e janelas curtas (Q≈46,7 → ≈0,7 s a 65 Hz). Medido: correlação entre os dois espectros log de 6 s = **0,457**; média abs. |`Source/KeyAnalyzer.cpp:302-367` (especialmente :305-307, :318-320, :322-325, :356-362); `tools/verify_keynet_parity.py:51-63`; plano `:920-922` (teste de paridade obrigatório na opção B) | **Alta** | Primeiro medir (gate, ver recomendação). Se o port não fechar, migrar para o CQT dentro do grafo ONNX (opção A do plano) ou para um CQT fiel com vetores golden; incrementar `currentAnalysisVersion`. |
| L2 | O teste de inferência real não verifica a tónica | O caso "C major" só exige `camelot` não vazio e confiança em [0,1]; corre com o modelo e passa a devolver **9A (E minor)**. O plano define como RED #1 que C maior/A menor devolvam a tónica correta. Nuance verificado: a referência também devolve 9A em 3 s, pelo que a asserção "deve ser C major" não é válida para sínteses de 3 s — o correto é comparar com a referência no mesmo input e usar labels humanos em faixa real. |`tests/test_key_analyzer.cpp:301-334` (asserts :321-324 e :330-333), `:337-353`; execução: `C major -> 9A (E minor)`, `All tests passed (285 assertions in 16 test cases)`; plano `:1105-1116` | **Alta** | Dividir: (a) paridade vs referência no mesmo input (aceita 9A se a referência disser 9A); (b) acerto em corpus rotulado (L6); (c) caso "sem key" com limiar de confiança. |
| L3 | Taxa de amostragem: o analisador é inicializado em 44100 mas recebe o mono nativo | O observador entrega o mono na taxa nativa (`reader->sampleRate`), mas o `KeyAnalyzer` é inicializado com `44100.0` fixo e `pushSamples` só reamostra quando a taxa declarada difere de 44100 — o que nunca acontece. Ficheiros a 48 kHz são analisados como se estivessem a 44,1 kHz: +8,84% de pitch (≈1,47 semitons) e duração comprimida. Trigger: qualquer faixa ≠ 44,1 kHz (48 kHz é o caso comum). |`Source/AnalysisService.cpp:288-300`; `Source/TrackAnalysisPipeline.cpp:165-169, 230, 247`; `Source/KeyAnalyzer.cpp:120-163, 165-186`; `Source/KeyAnalyzer.h:51-57` | **Alta** | Passar a taxa nativa ao init (ou decodificar para 44,1 kHz no pipeline) e testar um WAV 48 kHz ponta a ponta contra o mesmo sinal a 44,1 kHz. |
| L4 | `ambiguous` e `margin` não são persistidos | São calculados (`margin < 0,15` = incerto) mas nunca gravados; o DB guarda só `key_confidence`. Sem isso não se distingue "errado e confiante" de "incerto", e a UI não sinaliza. Para a comparação com o rekordbox, falta o sinal de incerteza do lado djdeck. |`Source/KeyAnalyzer.h:37`; `Source/KeyAnalyzer.cpp:269-280`; `Source/AnalysisResult.h:21-23`; `Source/LibraryDatabase.cpp:1263-1293, 1419` | Média | Colunas `key_ambiguous` (e/ou `key_margin`), preencher em `persistAnalysisResult` e expor na UI/biblioteca. |
| L5 | Não existe importador de `analysedb.sqlite`/ANLZ | O djdeck não lê bases do rekordbox (0 ocorrências de `analysedb`, `djmdContent`, `ANLZ` em `Source/` e `tests/`); o esquema é local (`tracks`, `analysis_results`, `beat_grids`, `waveform_levels`). Sem isso não há como obter os rótulos de referência nem montar a comparação. | grep (0 hits) em `Source/` e `tests/`; `Source/LibraryDatabase.cpp:294-352` (schema local); RE 379 (query `djmdContent`/`djmdKey`) | **Alta** | Harness externo (Python) que abra o `analysedb.sqlite` em read-only, extraia (path, content_hash, ScaleName/AnalyzeKey, AnalyzeVersion/AnalysisType) e escreva um manifesto. Preferir o harness externo a um importador no app. |
| L6 | Não existe corpus, ground truth nem taxonomia de erro | Sem corpus versionado (path + content_hash + label humano + key do rekordbox + versão de análise) e sem separar erros (exato, enharmonica, relativa/mode-flip, quinta, "sem key"), "paridade" não tem definição nem número. Falta também a medição contra o baseline publicado do OpenKeyScan (73,46% correct / 79,00% weighted no GiantSteps Key). |`tests/data/keynet_parity_golden.json` (só índices/confianças e `features_shape`; nenhum vetor CQT, nenhuma faixa); plano `:1062-1116` (portão: manifesto, 4 classes de erro, caso sem key, baseline) | **Alta** | Manifesto versionado com 100% de tentativa (falhas contadas, não excluídas) e relatório por classe de erro. |
| L7 | O normalizador de notação não aceita as formas do rekordbox | `musicalKeyToCamelot` aceita nomes de nota com sufixo (`Am`, `C#m`, `Dbm`) mas não as formas numéricas (`1m`, `2d`, `3d`), porque `semitoneOf` só conhece nomes de nota; também não aceita um código Camelot como entrada. Se o export usar essas grafias, a comparação falha por parsing, não por tom. |`Source/MusicalKey.cpp:40-77` (`semitoneOf`), `:95-150` (sufixos), `Source/MusicalKey.h:28-36` (contrato) | Média | Normalizador de entrada com tabelas explícitas (Camelot 1A-12B, ScaleName com/bebol, formas numéricas) e testes por forma; saída sempre na 24-classe. |
| L8 | O golden não guarda vetores e não há teste de paridade do CQT | O plano exigia vetores golden CQT na opção B; o script promete "gravar as features CQT"; o JSON tem apenas `features_shape` e índices. Não existe teste C++ que compare o CQT com `librosa.cqt`. |`tools/verify_keynet_parity.py:18-19, 224-238`; `tests/data/keynet_parity_golden.json` (`features_shape` em 3 casos); plano `:920-922, :1105-1116` | Média | Gravar os vetores (referência e C++) e um teste C++ com tolerância; ou automatizar o que este audit fez à mão (rodar o modelo C++ sobre os mesmos inputs de referência e comparar argmax/confiança). |
| L9 | O versionador de cache não cobre mudanças de CQT/modelo | `currentAnalysisVersion = 2` documenta mudanças de derivação de BPM/grade; se o CQT ou o modelo mudarem, é preciso incrementar ou a biblioteca reaproveita resultados antigos (`hasReusableAnalysis` compara `analyzer_version`, `model_id`, `model_version`, hash). Sem disciplina, "corrigi o tom" não propaga. |`Source/AnalysisVersion.h:1-10`; `Source/LibraryDatabase.cpp:1475-1487, 1263-1305` | Média | Incrementar o versionador junto com qualquer mudança de pré-processamento/modelo e registar a regra no CHANGELOG. |
| L10 | O caminho de produção (streaming) não tem teste de correção | `KeyAnalyzer::analyse` (estático) só é usado em testes; o produto usa `pushSamples`/`finish`, cujo único teste verifica determinismo (`r1 == r2`), não o resultado. |`Source/KeyAnalyzer.h:44-57`; `Source/AnalysisService.cpp:288-317`; `tests/test_key_analyzer.cpp:254-295` | Média | Teste de ponta a ponta WAV → `AnalysisService` → SQLite → leitura, comparando com o mesmo sinal via `analyse()` e com a referência (cobre também L3). |
| L11 | A UI exibe a key mesmo com confiança baixa | A coluna e o cabeçalho mostram o Camelot sempre que existe; não há "--"/"?" para "tom incerto" nem uso de `ambiguous`. |`Source/PlaylistColumns.cpp:42-43`; `Source/DeckHeaderComponent.cpp:66-75`; `Source/KeyAnalyzer.h:37` (nenhum leitor de `ambiguous`) | Baixa | Se `margin < 0,15` ou confiança abaixo do limiar, exibir "--" (ou marcador) e tratar como "sem key" na colagem/sync. |

### Notas de prova das lacunas medidas

- **L1 (medido, não estimado).** Reimplementação fiel do `computeCqt` em Python (2^17, Hann, interpolação de magnitude, hop 8820, 105 bins, fmin 65) reproduz o binário exatamente: ruído branco de 3 s deu **0,0955121** no executável e **0,0955** no probe, e o rótulo 9A em ambos os casos. Com essa implementação:
  - C major 3 s: C++ → **9A (E minor)**, conf 0,0957; referência librosa → **9A (E minor)**, conf 0,0884 (frames 1 vs 14).
  - A menor 3 s: C++ → 9A, conf 0,0957; referência → 9A, conf 0,0806.
  - C major 6 s: C++ → **9A**, conf 0,1723; referência → **11B (A major)**, conf 0,1439 (frames 16 vs 29).
  - Isolamento: manter as posições de frame da referência mas trocar só o filtro para 3 s/FFT dá **9A** (0,2498) com 29 frames — ou seja, a divergência não é contagem de frames, é o definição do filtro. Correlação entre os espectros log: **0,457**; média |A−B| = **6,62×** a média de A.
  - Leitura honesta: isto prova que o port não reproduz o pré-processamento upstream e, portanto, que o rótulo do djdeck não é o do KeyNet "upstream" para o mesmo sinal. Não prova qual dos dois está "certo" em música real — e a confiança baixa (≈0,1–0,25, contra 1/24 ≈ 0,042) mostra que estes sintéticos são degenerados para o modelo.
- **L3 (confirmado por leitura do fluxo, não executado).** `TrackAnalysisPipeline` não reamostra: o `block` sai do `AudioFormatReader` na taxa nativa e `downmixToMono` só faz média de canais (`Source/TrackAnalysisPipeline.cpp:220-231`); o observador recebe esse bloco (`:247`). O `KeyAnalyzer` só reamostra se a taxa declarada ≠ 44100 (`Source/KeyAnalyzer.cpp:125-139`), e a taxa declarada é sempre 44100 (`Source/AnalysisService.cpp:296`). Não há teste que ponta um WAV 48 kHz por este caminho (os testes de 48 kHz são do frontend Beat This e da latência do deck: `tests/test_beat_this_feature.cpp:256-280`, `tests/test_deck_sync.cpp:697-709`).

## 4. Testes existentes (nomes)

Filtro `[KeyAnalyzer]` — 16 casos, 285 asserções, **todos a passar** (`./djdeck_tests.exe "[KeyAnalyzer]"`):

1. `KeyAnalyzer: mapeamento de indice para notacao classica e Camelot`
2. `KeyAnalyzer: round-trip da tabela Camelot nas 24 entradas`
3. `KeyAnalyzer: aliases enharmonicos (C#/Db, F#/Gb) com e sem sufixo`
4. `KeyAnalysisResult: valores default e campos de confianca/margem`
5. `KeyAnalyzer: nao falha sem modelo ONNX disponivel (resultado vazio)`
6. `KeyAnalyzer: streaming pushSamples/finish nao trava e e determinista`
7. `KeyAnalyzer: inferencia real — C major e A minor (requer modelo ONNX)` **[Model]**
8. `KeyAnalyzer: inferencia real — ruido branco tem confianca baixa (requer modelo)` **[Model]**
9. `KeyAnalyzer: agregacao e media ponderada das janelas, nao so a ultima`
10. `KeyAnalyzer: agregacao respeita o peso (samples validos) de cada janela`
11. `Task 11: as 24 keys do analyzer chegam ao badge com o mesmo Camelot`
12. `Task 11: badge aceita 1..12 e letra B devolve a tonica MAIOR`
13. `KeyAnalyzer: aliases enharmonicos e entradas invalidas`
14. `Task 11: canonicalCamelotCode normaliza e rejeita codigos invalidos`
15. `Task 11: idempotencia classica -> Camelot -> classica nas 24 classes`
16. `Task 11: badge aceita o codigo Camelot detectado diretamente`

Cobertura adjacente relevante (não é teste do detector, mas toca o tom): `tests/test_analysis_service.cpp` (persistência de `keyCamelot`/`keyClassical` com resultado sintético), `tests/test_hotfix.cpp` (prioridade da análise sobre a tag; `key` não regridida em `tagged_key`), `tests/test_library_database.cpp` (schema/migração com key), e `tests/test_deck_key_lock_button.cpp` / `tests/test_deckplayer_keylock.cpp` (Key Lock = pitch/time-stretch, **não** detecção de tom).

Resultado completo da suíte, executado nesta auditoria: **`All tests passed (131587 assertions in 324 test cases)`, exit 0** (`Builds/Debug/djdeck_tests.exe`). Os dois testes `[Model]` executaram de fato (não deram SKIP) porque o CMake copia `openkeyscan3.onnx` para `Builds/Debug/`; com o modelo desativado, o caso 5 verifica o caminho vazio.

**Ponto crítico:** a suíte está verde *e* contém um teste que passa alegando um rótulo errado (ver L2). Verde não é prova de acerto aqui.

## 5. Testes ausentes

1. **Paridade do CQT C++ vs `librosa.cqt`** (vetores ou estatística por frame com tolerância) — ausente; é o gate que L1 exige e que o plano mandava.
2. **Teste de classificação com label** (não "não vazio"): corpus rotulado humano, asserção de tónica/Camelot por faixa — ausente; o atual verifica só intervalo de confiança.
3. **Caso "sem key"** com limiar de confiança/margem (não apenas `0 ≤ conf ≤ 1`): o plano pediu um teste próprio para ruído; o atual só garante que a confiança é um número em [0,1].
4. **Taxa de amostragem ponta a ponta**: o mesmo sinal a 44,1 kHz e a 48 kHz devem dar o mesmo tom (depois de reamostragem) — ausente (L3).
5. **Agregação com durações reais e fronteiras**: < 60 s, exatamente 60 s, 61 s, faixa de 2–3 s (onde o CQT produz 1 frame) e a cauda do `finish()` — há testes de injeção de janelas, mas nenhum pelo CQT real.
6. **Concorrência**: `KeyModelSession` é partilhada entre jobs e o preprocessamento não é (`Source/KeyModelSession.h:3-9`); não há teste de duas análises simultâneas.
7. **Persistência de `ambiguous`/`margin`** e leitura após reinício (o fix do M5 cobre `key_classical`, não a incerteza).
8. **Normalização de notação rekordbox** (`1m`, `2d`, `ScaleName`) — ausente (L7).
9. **Invalidação de cache** após mudança de modelo/CQT (versionador) — ausente (L9).
10. **Cabo a cabo com `analysedb.sqlite`** (importador + comparação) — não é teste unitário, mas é o harness que faltaria (L5/L6).

## 6. Recomendação de próximo incremento (uma)

**Implementar o gate de paridade ponta a ponta do detector: um harness (Python ou teste C++) que corra a análise real do djdeck sobre um corpus pequeno e versionado — incluindo ficheiros a 44,1 kHz e a 48 kHz — e compare o rótulo com a referência (PyTorch/librosa sobre o mesmo sinal, ou labels humanos), reportando taxa de acerto exato, enharmonica, relativa e "sem key".**

Motivo único: é o único passo que transforma "temos um detector" em "sabemos quantos tom acertamos e por quê", e é pré-requisito para qualquer comparação com o rekordbox. Sem ele, uma discordância com o rekordbox seria inconclusiva — não se saberia se o defeito é o CQT (L1), a taxa de amostragem (L3), a versão do modelo, ou o rekordbox usar um modelo/notação diferente. O gate também produz o número de controlo que o plano já definia (medir contra o baseline do OpenKeyScan, 73,46% correct) e pega em L2, L3 e L8 de uma vez. Só depois disso faz sentido importar `analysedb.sqlite` (L5): sem um denominador conhecido do lado djdeck, a comparação com o rekordbox não tem interpretação.

---

## Apêndice A — Medição da divergência de features (reproduzível)

Método: reimplementação literal de `KeyAnalyzer::computeCqt` (Source/KeyAnalyzer.cpp:302-367) em NumPy — FFT de 2^17, Hann periódico, `|rfft|`, interpolação linear da magnitude nas 105 frequências `65·2^(k/24)`, `log1p`, hop 8820, frames a partir de 0 enquanto houver 131072 amostras; referência `librosa.cqt(sr=44100, hop_length=8820, n_bins=105, bins_per_octave=24, fmin=65)` + `log1p` + descarte de 2 frames, como em `tools/verify_keynet_parity.py:51-63`. Modelo: `models/openkeyscan3.onnx` via onnxruntime, single-thread. Validação da reimplementação contra o binário: ruído branco 3 s → 0,0955121 (exe) vs 0,0955 (probe); rótulo 9A em ambos.

| Sinal | Frames C++ / ref | C++ (port) | Referência |
|---|---|---|---|
| C major 3 s (C4 E4 G4) | 1 / 14 | 9A (E minor), 0,0957 | 9A (E minor), 0,0884 |
| A menor 3 s (A3 C4 E4) | 1 / 14 | 9A, 0,0957 | 9A, 0,0806 |
| C major 6 s | 16 / 29 | **9A**, 0,1723 | **11B (A major)**, 0,1439 |
| Ruído branco 3 s | 1 / 14 | 9A, 0,0955 | 1A (G# minor), 0,0829 |

Isolamento (C major 6 s): usar as posições de frame da referência (29) com filtro de 3 s/FFT → 9A (0,2498); com frames exatos do C++ (16) → 9A (0,1723). Logo a diferença de resultado é o filtro, não a contagem de frames. Matrizes log-CQT alinhadas: correlação 0,457; média absoluta 6,62× a média de A.

Limites da medição: sinal sintético de senóides (o modelo está quase no acaso, confiança ≈ 0,04–0,25 contra 1/24 ≈ 0,042); não há audição nem música real. O que a medição estabelece com segurança é a divergência de **espaço de features** (que é independente da rotulagem) e que o port não é equivalente ao pré-processamento upstream. A extrapolação para "o djdeck acerta menos em música real" é hipótese a testar pelo gate, não conclusão.

## Apêndice B — O que foi executado

- `Builds/Debug/djdeck_tests.exe "[KeyAnalyzer]"` → `All tests passed (285 assertions in 16 test cases)`, com as linhas `C major -> 9A (E minor)`, `A minor -> 9A (E minor)` e `ruido branco -> 9A (E minor), conf=0.0955121`.
- `Builds/Debug/djdeck_tests.exe` (suíte completa) → `All tests passed (131587 assertions in 324 test cases)`, `EXIT=0`.
- `./djdeck_tests.exe "[KeyAnalyzer]" --list-tests` → 16 casos (lista na secção 4).
- Nenhuma compilação, nenhuma edição em `Source/` ou `tests/`. A medição do Apêndice A correu em Python fora do repositório.
# Referência: Formas modernas de detecção de tom — o que aplicar no djdeck

> **Por que este documento existe:** o djdeck tem um detector de tom aprendido
> (`openkeyscan3.onnx`, KeyNet) que funciona e foi verificado, mas **nunca foi
> medido** contra um corpus com ground truth: o repositório não contém um único
> número MIREX ou GiantSteps. Este levantamento responde à pergunta "quais são as
> formas modernas de detectar tom, e qual delas serve ao djdeck", com números
> de fontes primárias e sem confundir marketing com medição.
>
> **Lido em:** 2026-12-10.
> **Alvo:** o repositório `djdeck` (C++17, JUCE 9, CMake/MSVC, AGPL-3.0).
> **Fontes primárias:** papers arXiv, ficha de modelos, repositórios e benchmarks
> medidos. Números de marketing (Mixed In Key, OpenKeyScan) estão marcados como
> alegação do fornecedor.

---

## 0. Resumo executivo (a decisão)

**O djdeck não deve trocar de modelo agora.** Deve primeiro **medir** o que
tem. Duas razões, ambas verificadas no código:

1. **O modelo atual nunca foi avaliado.** `search_files` por `MIREX|GiantSteps|FMAK`
   em todo o repositório: **zero hits**. Não há corpus, não há script de
   avaliação, não há número. Um levantamento que compara candidatos mas não
   mede o incumbent não decide nada.
2. **O candidato mais forte medido (drone-v2) é uma reescrita de frontend, não
   um swap.** O `drone-v2` lê **mono a 22 050 Hz** com CQT de **208 bins** a
   partir de 4 semitons abaixo de C1 e hop 4096[9]; o djdeck calcula CQT a
   **44 100 Hz**, **105 bins**, fmin 65 Hz, hop 8820[3]. Trocar o modelo obriga
   a reconstruir a transformada, a taxa de amostragem e a tabela de 24 classes
   (a ordem de saida do drone-v2 é `tonic-times-two-plus-minor`, diferente da
   ordem do KeyNet). Isso é trabalho de release, não de configuração.

**A sequência recomendada:**

| Etapa | O quê | Por que | Esforço |
|---|---|---|---|
| **E1** | Corpus + harness de avaliação MIREX no repo | Sem isto, nenhuma troca é decidível por evidência | M |
| **E2** | Medir `openkeyscan3` no corpus (baseline) | Establish o número que o modelo atual vale | S (após E1) |
| **E3** | Corrigir o frontend do drone-v2 em Python contra `librosa.cqt` | Validar a transformada **antes** de portar (regra do CQT) | M |
| **E4** | Portar drone-v2 como **segunda opinião**, não como substituição | Dá o número do melhor detector aberto medido sem depor o que funciona | M |
| **E5** | (se E4 gain for real) promoting drone-v2 a motor principal | Só com o ganho medido no corpus do usuário | M |

**E1 é o bloqueio de tudo.** É também o item que fecha a lacuna L5 do RE
(importador de `analysedb.sqlite`): o corpus GiantSteps+ (rótulos de peritos,
596 faixas) é a alternativa quando o `analysedb.sqlite` não está disponível.

---

## 1. O que o djdeck tem hoje (estado real, medido no código)

### 1.1 A cadeia

```
áudio → mono (pipeline) → KeyAnalyzer (CQT próprio C++) → openkeyscan3.onnx (ONNX Runtime)
      → 24 probabilidades → agregação por janelas → argmax → classical + Camelot
      → analysis_results.key_classical / key_camelot / key_confidence
```

- O frontend é o CQT do `librosa` reimplementado em C++ (base de wavelets de
  comprimento variável, norma L1, `N = 32768`), verificado contra
  `librosa.cqt` a **0,99997** de correlação[3].
- A taxa nativa é propagada e reamostrada (o bug dos +1,47 semitons a 48 kHz
  foi corrigido na v0.8.0).
- `currentAnalysisVersion = 3` — mudar o modelo ou o frontend obriga a subir
  isto, senão o cache serve resultados obsoletos.
- A agregação é por janelas de 60 s com 50 % de sobreposição, ponderada pelo
  número de samples válidos.

### 1.2 O que já está feito e o que NÃO está

| Capacidade | Estado no djdeck | Verificado por |
|---|---|---|
| Detecção global de tom (24 classes) | ✅ entregue | `Source/KeyAnalyzer.cpp` |
| Notação Camelot canônica (roda Harmonia 12×A/B) | ✅ entregue | `Source/MusicalKey.cpp` — fonte única de verdade |
| Confiança persistida (`key_confidence REAL`) | ✅ gravada no banco | `LibraryDatabase.cpp:325` |
| `margin` (top1−top2) e flag `ambiguous` | ⚠️ **calculados mas nunca lidos** | `KeyAnalyzer.cpp:474` — zero consumidores em `Source/` |
| Confiança mostrada ao usuário | ❌ **não existe** | zero hits de `confidence` em `PlaylistComponent`/`CamelotKeyComponent`/`DeckHeaderComponent` |
| Segunda opção (runner-up) exposta | ❌ não existe | não há campo para ela no schema |
| Escrever o tom detectado na tag do arquivo | ❌ **não existe** | `TagLibReader::writeMetadata` grava `KEY`, mas **não há call site de produção** — só `tests/test_unicode_paths.cpp` |
| Correção de afinação (tuning, cents) | ❌ não existe | zero hits de `cents|tuning|detune` em `Source/` |
| Análise por seção / tom ao longo do tempo | ❌ não existe | — |
| Corpus de avaliação com ground truth | ❌ **não existe** | zero hits de `GiantSteps|MIREX|FMAK` |

**Dois achados que mudam a prioridade.** Primeiro: a `key_confidence` é
persistida e **nunca mostrada** — o dado existe, a UI não o traz ao tela. Segundo:
o `writeMetadata` sabe escrever a tag `KEY`, mas **ninguém em produção o
chama** — a capacidade de escrever o tom no arquivo está implementada e
desligada. As duas são bibliotecas já pagas.

### 1.3 O rekordbox como referência de mercado

O rekordbox é usado neste documento apenas como referência de mercado e
comparação de benchmarks; o djdeck não replica o seu mecanismo. O objetivo é
medir o detector do djdeck contra ground truth humano e escolher um eventual
modelo alternativo por evidência, não por paridade de implementação.

---

## 2. As famílias de detectores (panorama)

### 2.1 Template matching sobre croma/HPCP — o método clássico

Compara um perfil de 12 classes de altura com 24 templates (12 maiores ×
12 menores). A escolha do template é o que decide a acurácia.

**Medido, GiantSteps (604 previews), MIREX score:**

| Perfil | Exact | MIREX | Origem do perfil |
|---|---|---|---|
| Essentia `bgate` (multi-perfil, EDM) | 61,3 % | **69,5 %** | derivado de corpus EDM[7] |
| libkeyfinder 2.2.8 + tuning correction | 60,6 % | 69,4 % | KeyFinder (Shaath)[7] |
| Essentia `edma` | 57,6 % | 65,8 % | EDM (Faraldo)[7] |
| Essentia `shaath` | 55,1 % | 64,1 % | Shaath[7] |
| Essentia `krumhansl` | 49,0 % | 59,1 % | psicologia cognitiva[7] |
| stratum-dsp 1.0.0 | 30,6 % | 45,4 % | HPCP + profiles EDM[7] |

A escolha do perfil não é gosto: a documentação do Essentia lista **14 conjuntos**
de perfis (`Key` / `KeyExtractor`)[12], e o que os separa é o corpus de origem.

**Leitura:** os perfis **adaptados ao EDM** (`bgate`, `edma`) batem o
Krumhansl clássico por **10 pontos de MIREX** no mesmo corpus. Um detector
baseado em Krumhansl em música de clube é uma escolha de geração atrasada.
O `stratum-dsp` está 24 pontos abaixo — e a sua própria documentação[22]
promete 72,1 % de exact match[22], número **incompatível** com os 30,6 %
medidos pela Euphoria no mesmo corpus. É a mesma divergência que a
`grounded-citations` documenta para o `key lime`: **o número do fornecedor e o
número medido divergem; só vale o medido**.

**Custo:** `Essentia EDMM` = 48,4 MB instalados; `libKeyFinder` = 0,8 MB;
`stratum-dsp` = 1,4 MB[20]. O Essentia é AGPL-3.0[23] — compatível com o
licenciamento do djdeck, mas é uma dependência de 48 MB para um ganho de
acurácia que o detector atual já supera.

### 2.2 CNN sobre CQT/croma — o que o djdeck já usa

- **KeyNet** (Korzeniowski & Widmer, ISMIR 2018)[26] — o modelo que está no
  djdeck, via `openkeyscan3`. Medido no GiantSteps contra o mesmo corpus:
  **66,72 % exact, MIREX 73,51** — contra **Mixed In Key 8.3: 69,37 % / 75,70**
  e **RekordBox 7.12: 56,79 % / 65,53**[11]. Ou seja: o modelo do djdeck já
  está **acima do rekordbox medido** e perto do Mixed In Key.
- **InceptionKeyNet** (Baumann, ISMIR 2021) — 75,5 % em GiantSteps[14], mas
  **pesos não disponíveis publicamente**[14]: não é fornecedorizável.
- **AllConv / ConvKey** (Korzeniowski) — 67,9 % exact em GiantSteps[14].
- **KeyMyna** (2026) — state-of-the-art publicado: 72,02 % exact / 75,91
  weighted em GiantSteps[14]. Usa um foundation model pré-treinado
  (Myna-Vertical, 22 M params) + MLP. O paper diz explicitamente que escalar
  é **"impractical for CPU-based applications (e.g., DJ software)"**[14] — a
  própria fonte desqualifica o caminho.

### 2.3 Self-supervised — STONE e S-KEY

- **STONE** (Deezer, ISMIR 2024)[4][5] — estima *key signature* (12), não
  distingue maior de menor relativo. O `S-KEY` (ICASSP 2025) resolve isso: **MIREX
  72,1 %** em FMAKv2 com 60 k songs, **73,2 %** com 1 M songs, contra 73,1 %
  do SOTA supervisionado (madmom)[2]. É o melhor resultado publicado e é
  **sem anotação humana**.
- **Licença: o blocker.** O repo do `s-key` é MIT, mas **os pesos
  (`skey.pt`) estão explicitamente fora da MIT**: "You may use the model
  weights only for non-commercial research purposes"[3]. O paper também é
  CC BY-NC-SA 4.0[2]. **Não é fornecedorizável num produto AGPL de uso comercial.**
- `STONE` tem pesos sob MIT[4], mas só produz key signature — insuficiente
  para a roda Camelot (que precisa de maior vs menor).

### 2.4 O detector mais forte que é fornecedorizável: drone-v2

**drone-v2** (lvndry/drone, MIT[8]) é o melhor ponto da curva
*acurácia × tamanho × licença* para um produto desktop:

| | drone-v2 | openkeyscan3 (atual) |
|---|---|---|
| Parâmetros | 109 128 | **4 697 560** (18 initializers, medido no arquivo) |
| Pesos | 0,44 MB fp32 | 18,79 MB fp32 (18 794 759 B no disco) |
| DLL de runtime | **nenhuma** — Rust puro[30]; ou ONNX (opset 18) | `onnxruntime.dll` win-x64 = **20,60 MB** (medido em `Builds/_deps`) |
| Modelo + runtime somados | 0,44 MB | **39,4 MB** |
| GiantSteps (604, rótulos originais) | **69,9 % exact / MIREX 75,4** | — (não medido) |
| GiantSteps+ rótulos de peritos (571) | **80,7 % exact** | — |
| Rótulos de peritos, faixa de tom único (457) | **88,0 % exact** | — |
| FMAKv2 (500, gêneros variados) | 75,0 % exact | — |
| Custo | 0,31 s CPU / preview | — |

Contra os mesmos baselines no mesmo corpus[7][9]:

| Detector | GiantSteps original (604) | Expert single-key (457) |
|---|---|---|
| **drone-v2** | **69,9 %** | **88,0 %** |
| madmom KEY_CNN | 67,9 % | 83,4 % |
| drone-v1 | 68,5 % | 83,4 % |
| libkeyfinder 2.2.8 | 60,4 % | 76,2 % |

Teste de sinal pareado sobre MIREX: **p = 8,3×10⁻⁸**; ganho de exact match
entre **6,0 e 12,6 pontos** a 95 % (bootstrap, 20 000 reamostragens)[7].

**Atenção ao ruído na medição.** As rótulos do GiantSteps originais só concordam
com a re-anotação de peritos (GiantSteps+) em **82 %** das previews[6]. Ou
 seja, parte do "erro" de qualquer detector é erro de label. E **GiantSteps
não é teste cego para esta família de modelos**: foi usado no
desenvolvimento, nunca no treino[9]. E é **medido em previews de 2 min**, não em
faixas de 6-10 min[9]. Os números honestos são os das colunas
"rótulos de peritos".

**O contrato é o que torna o port trabalho** (e é spec, não detalhe):

| | drone-v2 | djdeck atual |
|---|---|---|
| Áudio | mono 22 050 Hz | mono 44 100 Hz |
| CQT | 208 bins, 24/oitava, fmin 25,96 Hz | 105 bins, 24/oitava, fmin 65 Hz |
| Hop | 4096 | 8820 |
| Entrada da rede | 192 linhas (bins 8..199) | 105 linhas |
| Ordem das classes | `tonic×2 + minor` | KeyNet: menores 0..11, maiores 12..23 |
| Medida do output | 24 logits + timeline por 7 s | 24 probabilidades agregadas |

O card publica a *recipe* de inferência em ONNX verificada contra o pacote Python
em **20 de 20** faixas de teste, e os pesos existem em três formatos
(`.pt`, `.onnx`, `.safetensors`)[9]. O `drone-v2.json` declara os contratos
(features, rótulos, layout). Para o djdeck, o caminho mais curto é o `.onnx`
(reaproveita o `ort_bridge` já existente) ou o `.safetensors` com inferência
própria (como a Euphoria fez em Rust[30]).

O CQT do djdeck é **parametricamente reutilizável** (`CqtParams` já tem
`sampleRate`, `nBins`, `binsPerOctave`, `fmin`, `hopLength`, `filterScale`) — a
base de wavelets reparametriza. Verificado por aritmética: com os parâmetros
do drone-v2, `N = 32768` **igual** ao atual e o maior wavelet sobe de 23 498
para 29 421 amostras — cabe. Mas o `hop` muda de 8820 para 4096 (≈1,08× mais
quadros) e a taxa cai a 22 050 Hz, o que muda o custo do CQT.

### 2.5 O "key lime" — reranker com transformer, 115 KB

O paper de 2026-11 (Pardis Noorzad, trail mix, Apache-2.0[20][21]) é o
abordagem mais recente e mais elegante: um transformer de **21 528 params**
que **reranqueia** os 24 scores de um pontuador DSP de templates, consumindo a
sequência de croma frame-a-frame.

| Sistema | Modelo | Deps | Total | MIREX (FMAKv2, 1000 faixas seladas) | Exact |
|---|---|---|---|---|---|
| KL-DSP (somente DSP) | 0 | 2,0 MB | 2,0 MB | 61,08 | 52,30 |
| **KL-FMAK (key lime)** | **0,115 MB** | 76,58 MB | 76,7 MB | **73,55 ± 0,46** | **67,07 ± 0,65** |
| madmom KeyCNN (local) | 2,5 MB | 171 MB | 174 MB | 74,16 | 66,70 |
| S-KEY | 0,75 MB | 435 MB | 436 MB | 73,20 (publicado) | — |
| stratum-dsp | 0 | 1,4 MB | 1,4 MB | 55,09 | — |
| Essentia EDMM | 0 | 48,4 MB | 48,4 MB | 48,92 | — |
| libKeyFinder | 0 | 0,8 MB | 0,8 MB | 67,46 | — |

A **ablação é o que torna o paper convincente**: com a sequência de quadros
cortada, o modelo cai para 60,25 — abaixo do DSP. O ganho vem do contexto
temporal, não de um lookup sobre os scores. E o paper reporta o **delta
emparelhado** com bootstrap e McNemar, não só a média.

**Contra-indicação para o djdeck:** o `key lime` **não é um detector
autônomo** — reranqueia um pontuador DSP que o host tem de implementar
(exatamente o contrato do `KL-DSP`: Goertzel + CQT, templates
Krumhansl-Kessler/Temperley/Faraldo, correlação de Pearson). E o artefacto
(ONNX + pesos) está num **tag de release** de um repositório, não num ficha de modelo
com card de licença. É um candidato para a **fase 2**, depois do drone-v2.

### 2.6 O topo comercial (e por que não é copiável)

- **Mixed In Key** — a versão atual é a **12 Pro** (49 $ o upgrade, ou 129 $
  na DJ Collection)[35][36]; a **análise passou a exigir internet**: "You need
  an internet connection to analyze tracks, export cue points, or edit
  tags"[35]. Ou seja, **o Mixed In Key também classifica na cloud** — como o
  rekordbox (§1.3). É o mesmo padrão nos dois comerciais: o algoritmo que
  decide o tom não está no executável que o usuário instala.
  - *Accuracy (alegação do fornecedor):* "at least 10 % more accurate than any
    software that has ever existed"[1] — sem corpus nem método publicados.
  - *Medição independente (200 faixas de ouvido):* **MIK 11 = 178/200 (89 %)**,
    KeyFinder 152/200 (76 %), Rekordbox 7 138/200 (69 %),
    Beatport 121/200 (60 %)[28].
  - *Medição independente (Bas Curtiz, 2 700+ faixas, relativos contados como
    corretos):* **MIK 85,2 %** — teste feito com a **11.1**, não com a 12[27].
    **Não há número público para o algoritmo da 12.**
- **OpenKeyScan** — o site afirma acurácia "very high / top-tier"[17] e que
  bateu os analisadores embutidos do Rekordbox e do Serato no teste de 2025,
  ficando atrás apenas do Mixed In Key[31]. **A afirmação está sustentada por
  medição publicada**: no chart do Bas Curtiz (2 700+ faixas aferidas de
  ouvido), a segunda posição é **MusicalKeyCNN com 79,4 %** — atrás só do
  Mixed In Key (85,2 %) e à frente do Traktor Pro (75,4 %), do rekordbox
  (72,2 %) e do Serato (64,2 %)[34]. Duas ressalvas honestas: a entrada do
  chart chama-se *MusicalKeyCNN* (agosto de 2025, antes de o produto
  OpenKeyScan existir), e o chart conta a relativa maior/menor como acerto e
  exclui clássica e faixas não identificadas[34].

**Nota de proveniência que importa:** o `rekordcloud/openkeyscan-analyzer`[10]
(e seu autor, `rekordcloud`[15]) (MIT, "Copyright (c) 2025 Alexander Sommer")
e o `a1ex90/MusicalKeyCNN` (MIT, mesmo copyright) são do **mesmo autor**
(Alex Sommer, RheinMain University) — e a **Rekordcloud é a empresa por trás do
Lexicon DJ**[40]. O `openkeyscan.com` é o produto comercial desse autor,
integrado no Lexicon desde a versão 1.10 (março de 2026)[42]. Ou seja: **o
modelo atual do djdeck, o "open source" que o Lexicon DJ integra e o produto
comercial OpenKeyScan são o mesmo trabalho**, feito por uma empresa de uma
pessoa só[40]. A página de benchmarks do
site[17] continua a não publicar número próprio — remete para o teste da
comunidade —, mas a explicação pública do pipeline CNN[18] descreve um
contrato que bate, ponto por ponto, com o que o djdeck implementa (ver §2.7).

### 2.7 O djdeck já corre o motor do OpenKeyScan

A página "How it works" do produto descreve o pipeline de quatro passos[33]:

| Passo | O que o produto afirma | O que o djdeck tem |
|---|---|---|
| Decode | "misturado para mono a 44,1 kHz"[33] | mono reamostrado para 44,1 kHz (`KeyAnalyzer::sampleRate = 44100`) |
| Espectrograma | "105 linhas de frequência, duas por semitom, a partir de C2, quatro oitavas; cada coluna cobre 0,2 s"[33] | **exatamente**: `nBins = 105`, `binsPerOctave = 24`, `fmin = 65` (C2), `hopLength = 8820` = 0,2 s a 44,1 kHz |
| Rede | "uma rede baseada em Korzeniowski & Widmer (ISMIR 2018)"[33] | KeyNet (ISMIR 2018), exportado para ONNX |
| Saída | "o tom é escrito na tag do arquivo, em Camelot, Open Key ou notação musical"[33] | Camelot/notação clássica calculadas em C++ e persistidas — **a tag do arquivo não é escrita** (§4.2) |

**Consequência para a decisão:** o djdeck não precisa de "adotar" o
OpenKeyScan — já corre o mesmo motor, com os mesmos pesos e o mesmo contrato
de frontend, verificado contra a documentação do próprio produto[33]. O
levantamento deixa de ser "que detector usar" e passa a ser:

1. **medir** o que este motor dá no corpus do usuário (E1/E2) — é o único
   número que falta; e
2. decidir se vale a pena um **segundo** motor (drone-v2) ao lado deste.

### 2.8 Atenção: os 79,4 % são do modelo **base**, e o djdeck corre a versão melhorada

O blog do próprio autor é explícito: *"OpenKeyScan is build with MusicalKeyCNN
and improved beyond that"*[42]. Ou seja, no chart do Bas Curtiz a entrada
**MusicalKeyCNN (79,4 %)** é o **modelo base**, e o `openkeyscan3.pt` — que é o
que o djdeck embute e o que o app distribui[10] — é a versão **melhorada**,
cuja accuracy **ninguém mediu**.

Isto importa porque a página do Lexicon afirma que "OpenKeyScan delivers 79,4 %
accuracy in independent tests"[41]: está a atribuir ao produto o número do
modelo base. A leitura honesta é:

| | Modelo | Accuracy medida |
|---|---|---|
| MusicalKeyCNN / `keynet.pt` (base) | o que foi testado no chart | **79,4 %** (2 700+ faixas, relativos contados como acerto)[34] |
| `openkeyscan3.pt` (melhorado) | **o que o djdeck embute** | **desconhecida** — nenhuma medição pública |

Ou seja: **o número que o mercado conhece não é o número do motor do djdeck**, e
o gap entre os dois pode ser para cima ou para baixo. É exactamente isto que
E1/E2 têm de fechar, e é o argumento mais forte a favor de medir antes de
qualquer troca: trocar de modelo sem saber este número é trocar às cegas.

Duas leituras honestas à margem. O chart também tem uma entrada **"Lexicon"
a 59,9 %**[34] — essa é a do **motor próprio do Lexicon** em agosto de 2025,
**antes** da integração (que veio no Lexicon 1.10, em março de 2026)[42], e
**não** é a pontuação do OpenKeyScan. E o ganho de velocidade anunciado
(414 faixas/min contra 98 do Mixed In Key, 4,2×)[41] é do app comercial, não
do motor isolado.

Uma segunda consequência prática: o app OpenKeyScan usa o **mesmo**
`openkeyscan3.pt`. Uma comparação opcional com o app, se a sua API local
continuar disponível e licencialmente permitida, pode isolar bugs do frontend
C++ do djdeck. Isso não mede acurácia — os pesos são os mesmos — e não
substitui o corpus com ground truth; o `tools/verify_keynet_parity.py` continua
a ser o gate sintético do frontend.

---

## 3. Tabela de decisão

| Opção | O que entra | Accuracy (número, corpus) | Esforço | Licença | Veredicto |
|---|---|---|---|---|---|
| **Manter `openkeyscan3`** | nada | 66,7 % exact / MIREX 73,5 (GiantSteps, família KeyNet)[11]; **nunca medido no djdeck** | 0 | MIT | **Manter até haver medição** |
| **Essentia `KeyExtractor`** (bgate) | lib inteira | 61,3 % / 69,5 (GiantSteps)[7] | M (48 MB, AGPL) | AGPL-3.0 | **Regressão** vs KeyNet; serve só como 2ª opinião |
| **libkeyfinder** | 1 lib C++ | 60,6 % / 69,4 (GiantSteps)[7] | S | GPL-3.0[24] | **Regressão**; útil como 2ª opinião barata |
| **stratum-dsp** | crate Rust | 30,6 % / 45,4 (GiantSteps)[7] | M (FFI) | MIT/Apache-2.0 | **Regressão**; docs prometeram 72,1 % — não é verdade |
| **drone-v2** | pesos + port C++ | **69,9 % / 75,4** (GiantSteps orig.)[7]; **88,0 %** (expert single-key)[9] | **M** (frontend + port) | **MIT, código e pesos**[8][9] | **Candidato nº 1** |
| **S-KEY** | pesos + port | 73,2 MIREX (FMAKv2)[2] | M | MIT código, **pesos non-commercial**[3] | **Descartado por licença** |
| **STONE** | pesos + port | key signature só | M | MIT[4] | Insuficiente (não distingue maior/menor) |
| **KeyMyna** | ViT 22 M + MLP | 72,0 % exact (GiantSteps)[14] | L | repo **sem arquivo de licença**[25] | Descartado (licença + CPU) |
| **key lime (KL-FMAK)** | pontuador DSP + reranker | 73,55 MIREX / 67,1 % exact (FMAKv2 selado)[20] | **L** | Apache-2.0 (repo)[21] | Fase 2; não é autônomo |
| **Mixed In Key 12** | comercial, **análise na cloud** | 89 % (200 faixas, MIK 11)[28]; 85,2 % (2 700+ faixas, MIK 11.1)[27]; **sem número para a 12** | — | proprietário | Referência de mercado |
| **Rekordbox 7** | proprietário | 56,8 % / 65,5 (GiantSteps)[11]; 69 % (200 faixas)[28] | — | proprietário | Referência de mercado; não é um mecanismo a replicar |
| **OpenKeyScan (app)** | app pronta | 79,4 % no teste da comunidade (MusicalKeyCNN)[34]; motor = o que o djdeck já tem | 0 | MIT no motor; app gratuita | Referência de produto; comparação de frontend opcional |

---

## 4. O que muda de prioridade por causa da medição

### 4.1 A confiança já está calculada e não é mostrada

O `KeyAnalyzer` calcula `margin = top1 − top2` e `ambiguous = margin < 0,15`,
persiste `key_confidence`, e **nada disto chega ao tela**. A medição diz que
esta é a alavanca mais barata do projeto:

- **drone-v2**: confiança alta → 87,2 % exact; média → 67,5 %; baixa →
  **34,3 %**[7]. Nos 182 previews errados, **a segunda opção (runner-up) é a key anotada em
  66** (36 % dos erros)[7].
- **Cratefox** (mesma lógica, noutro detector): as faixas onde o Essentia
  estava confiante (strength ≥ 0,70; 82,2 % de cobertura) acertam **78,4 %**;
  o resto acerta **28,3 %**[13].

Isto é exactamente o que o `key lime` faz com a *margem*: o seu objetivo é
usar o contexto de quadros para corrigir a decisão onde o DSP tem pouca
margem.

**Ação de baixo custo:** mostrar a confiança, e oferecer a segunda opção (runner-up) como
"segunda opção clicável". O dado já está no banco.

### 4.2 Escrever o tom na tag do arquivo: capacidade pronta, desligada

O guia do OpenKeyScan afirma um ponto que é um problema de interoperabilidade
real: o rekordbox guarda a key **na biblioteca, não no arquivo**, e
**sobrescreve** uma key importada durante a análise[16]. O djdeck lê
`INITIALKEY`/`KEY` (`TagLibReader.cpp:23,100-103`) e sabe escrever `KEY`
(`:193`), mas **não há call site de produção**.

A skill `djdeck-feature-development` é explícita: *"Um CSV, um tela ou uma
exportação de outra ferramenta e um ALVO de medição"* — escrever a key
detectada no arquivo torna o djdeck mais uma ferramenta que **sobrescreve
metadados do usuário**, e o `M5` já corrigiu um bug onde a analysis
results escrebia por cima da `tagged_key`. A política tem de ser explícita
(«só escreve se não houver tag» / «nunca sobrescreve»), não implícita.

### 4.3 Afinação: o detector que não corrige afinação perde um terço das keys

O drone-v2 mede a afinação e analisa a faixa **como se estivesse afinada a
440 Hz**[9]. Em progressões sintetizadas, sem correção, **perde um terço das
keys a 40 cents sharp**[9]. O `libkeyfinder` com tuning correction altera 4
de 5 previews detuned — improvement que é "dentro do que o acaso dá"
(p = 0,125), ou seja **não medido**[7].

Para o djdeck: a correção de afinação não é um extra, é **condição para o
modelo funcionar em vinis e faixas antigas**. O djdeck hoje não tem
`cents`/`tuning` nenhum em `Source/`.

### 4.4 Análise por seção: medida, e o valor é menor do que parece

O `drone-v2` tem timeline (scores de janelas de 7 s)[7]. Medido: previews
com mais de uma key na timeline — **drone-v2 0,7 % vs libkeyfinder 1,7 %**;
dos 13 previews anotados com mudança de key, a timeline mostra **1** dos
dois. A divergência real existe mas é **rara** (≈2 %) e o detector não a
apanha bem.

Conclusão honesta: **"tom por seção" é uma feature com valor de vitrine,
não com valor de acurácia.** Se for feita, é por causa da *experiência* (ver
onde a faixa modula), não porque melhore a detecção. E é exactamente o tipo
de feature que a skill de produto do projeto manda comparar com o que
Traktor/Serato/Rekordbox/Virtual DJ fazem — **nenhum tem**.

---

## 5. O que as análises externas (Qwen) recommendam e como se saem

As análises anexas são bem escritas e acertam em várias direcções. Mas
várias das suas premissas não sobrevivem à verificação contra medição
publicada, e duas recomendariam **regressões**:

| Recomendação do Qwen | Verificação | Veredicto |
|---|---|---|
| "Essentia é a stack de produção, perfil Temperley por padrão" | Essentia `bgate` = 61,3 % exact / MIREX 69,5 vs KeyNet 66,7 % / 73,5[7][11] | **Regressão** contra o modelo atual |
| "Fallback: Essentia rápido, modelo CNN quando a confiança < 70 %" | O `key lime` mostra que **um reranker com quadros** é o que ganha; e o `drone-v2` sozinho já bate o Essentia[7][20] | Ordem invertida: o melhor é o modelo pequeno, não o Essentia+CNN |
| "KeyMyna / modelos de ISMIR de topo" | O próprio paper diz que é **"impractical for CPU-based applications (e.g., DJ software)"**[14]; repo **sem licença**[25] | **Descartado** |
| "Madmom como base" | medido local: MIREX 74,16 com **174 MB** instalados e dependências Python[20][29] | Pesado demais; e madmom é a *linha de base* do paper do key lime, não o estado da arte |
| "Escrever `INITIALKEY` no arquivo" | **correto como direcção**, mas a capacidade já existe e está desligada; e precisa de política de não-sobrescrita | **Certo, com política** |
| "Análise por seção / `8A → 9A`" | o valor medido é ≈2 % de faixas e o detector erra | Feature de vitrine, não de acurácia |
| "Viés de detecção por género (Krumhansl vs Temperley)" | a medição mostra que **bgate/edma (adaptados ao EDM) > krumhansl** em EDM[7]; e um viés à *pós* da inferência estraga o modelo treinado | **Contraried by medição** |
| "Pular os primeiros 15–30 s se a densidade harmónica for baixa" | o `drone-v2` lê a faixa **inteira** e o `key lime` usa os primeiros 256 quadros (≈32 s)[9][20]; a medição de 1 s de áudio mostra **43,9 % exact** para o drone-v2 vs 26,8 % libkeyfinder[7] | O problema é o ** detector**, não a janela inicial |
| "CQT com SIMD / kissfft" | o contrato do detector é a **projeção na base de wavelets**, e já está em 0,99997 de correlação[3]; o custo por quadro da projeção vs a FFT **não está medido no repo** | Ganho de cpu, não de acurácia — item de performance, e a medir |
| "Essentia.js / WebAssembly" | o djdeck é uma app desktop C++/JUCE; não há front-end web | **Fora de âmbito** |
| "CREPE como passo preliminar" | CREPE estima *pitch monofónico*; a key de uma faixa é polifónica. Não é aplicável | **Fora de âmbito** |
| "CREPE / Librosa / Madmom em Python" | o djdeck é C++ e embute ONNX; Python aqui é só a **fonte da verdade** do port (e o repo já tem o padrão: `tools/export_keynet_onnx.py` + `tools/verify_keynet_parity.py`) | Correcto **como pipeline de validação**, não como runtime |

---

## 6. O caminho recomendado, em detalhe

### E1 — Corpus + harness (o bloqueio de tudo)

**Objectivo:** um comando que mede um detector no corpus e imprime
exact / MIREX / confiança.

- **Corpus:** GiantSteps Key (604 previews, 2 min de EDM, rótulos de
  usuárioes)[11]. Label file: `github.com/GiantSteps/giantsteps-key-dataset`.
  Áudio: espelho JKU (≈1,8 GB, **não redistribuível** — Licensing está
  explícito[13]).
- **Ground truth melhor:** GiantSteps+ (re-anotação de peritos, Zenodo
  4153506) — 596 faixas, com a key dominante[13]. É este o número a comparar,
  porque as rótulos originais só concordam com as de peritos em 82 %[6].
- **Harness:** o de Cratefox (`ck92-commits/giantsteps-key-benchmark`) é
  **agnóstico de detector** e **só stdlib** — lê um CSV de predições e imprime
  exact / safe-to-mix / clash risk, com o **critério do DJ** (Camelot-exact,
  "safe to mix", "would clash")[13]. Aceita Camelot, Open Key ou nomes.
  **Reaproveitar, não reescrever.**
- **Metrica secundária:** o `MIREX` de `mir_eval.key` (1,0 / 0,5 / 0,3 / 0,2)
  para comparar com a literatura[2][7].
- **Fonte secundária de ground truth:** usar rótulos de peritos e um corpus
  público reproduzível; qualquer API de terceiro só é válida se a licença e a
  política de uso dos rótulos forem explicitamente compatíveis com o projecto.
- **Paridade de implementação (opcional):** o app OpenKeyScan usa o mesmo
  modelo; se a sua API local continuar disponível e licencialmente permitida,
  a comparação pode isolar bugs do frontend C++. Não é requisito do gate e não
  substitui a medição contra corpus com ground truth.

**Saída de E1:** `tools/bench_key.py` + `bench/` com o corpus (ou um script de
fetch), e um relatório com o número do `openkeyscan3`.

### E2 — Linha de base

Correr o `openkeyscan3` no corpus. O CQT em C++ já existe e está testado —
falta só um harness que extraia o PCM mono a 44,1 kHz e corra o modelo. Pode
ser feito em Python (librosa + onnxruntime) **antes** de qualquer código C++,
usando o mesmo `openkeyscan3.onnx` e o `tools/verify_keynet_parity.py` como
âncora de paridade.

**Este número é o que decide tudo o resto.** Se o `openkeyscan3` estiver nos
65-70 % exact, o `drone-v2` (69,9 %) é um ganho de ~3 pontos — e a decisão é
"vale o custo?". Se estiver nos 55 %, o ganho é grande. **Hoje ninguém sabe.**

### E3 — Validar o frontend do drone-v2 antes de portar

A regra do CQT do projeto, já aprendida: *"A representação em que o modelo foi
treinado é especificação, não detalhe interno"* — reconstruir a transformada
em Python e comparar com `librosa.cqt` **antes** de escrever C++. Para o
drone-v2: `librosa.cqt(sr=22050, hop_length=4096, n_bins=208,
bins_per_octave=24, fmin=25.9565)`, depois cortar as linhas 8..199[9]. Só se
a correlação der ≈0,9999 é que se porta.

### E4 — Portar como segunda opinião

Manter o `openkeyscan3` como motor principal e correr o drone-v2 em paralelo
durante a análise, guardando as 24 probabilidades de cada um. Isso dá:
- o número do drone-v2 **no corpus do usuário**, sem risco de piorar o
  produto;
- a **segunda opção** na UI (a segunda opção (runner-up) que a Euphoria mostra);
- os dados para decidir E5.

### E5 — Promover, se e só se o ganho for real no corpus do usuário

Bump de `currentAnalysisVersion` (3 → 4) para invalidar o cache, troca do
manifesto, da tabela de 24 classes (`tonic×2+minor` ≠ ordem do KeyNet) e do
frontend.

---

## 7. Itens fora do âmbito do detector (para não se perderem nisto)

O guia do OpenKeyScan e as análises do Qwen sugerem features de *fluxo de trabalho*
(destaque de keys compatíveis, filtros inteligentes, cue points por energia,
notação dupla). Elas são **features de produto**, não de detecção[19] — o
artigo do iGroove sobre os recursos do Rekordbox mostra o mesmo conjunto pelo
lado do usuário:

- **Destaque de keys compatíveis** — o rekordbox tem ("Compatible-key
  highlighting", "Related Tracks", "Track Filter")[16]. É idiomático em
  software de DJ. **Precisa de um nó no Figma** (a skill do projeto é
  explícita: sem nó no Figma não há onde clicar).
- **Notação dupla (Classic ↔ Camelot)** — o rekordbox faz exactamente isto nas
  Preferences[16]. O djdeck já tem a tabela canônica (`MusicalKey.cpp`).
  Falta o toggle.
- **Cue points automáticos** — o Mixed In Key marca até 8 cues (intro, drop,
  breakdown) e exporta para rekordbox/Serato/Traktor[1]. Nenhum dos quatro
  softwares de DJ tem equivalente nativo ao que o rekordbox chama de Hot Cue
  manual. **Fora do registo.**
- **Energy Level — o que é, de verdade.** O Mixed In Key classifica **1 a 10**
  e a página do produto diz o que o move: **conteúdo de alta frequência**
  (hi-hats, percussão brilhante, stabs de synth) e arranjo — **não é BPM**, e
  duas faixas a 120 BPM podem cair em níveis opostos[38]. O Mixed In Key 12
  acrescentou o *breakdown por segmento* ("see the energy level for each
  segment of your track")[37]. A regra de Misture do próprio produto é mover
  no máximo **um nível** de cada vez[37].
  - *O que o djdeck precisaria:* o valor da faixa inteira é uma estatística de
    espectro (centroide/rolloff de alta frequência) sobre o mesmo CQT que já
    calcula — **barato de implementar**. O valor por segmento precisa de
    segmentação (intro/breakdown/drop), que o djdeck ainda não tem.
  - *O que ninguém mediu:* não há medição publicada de que Energy Level
    correlaciona com algo ("danceabilidade", reação de pista). E a própria
    página do produto admite que "uma nota única por faixa não descreve cada
    breakdown"[38]. **É uma feature de curadoria, não de detecção.**
  - *Idiomaticidade:* está no Mixed In Key, **não** no rekordbox/Serato/Traktor
    — pela regra do projeto ("proponha só o que é idiomático em software de
    DJ"), fica **por decidir**, como o knob de filtro.
- **Motor de ideias de mashup/mixout e Dynamic Playlist** — o 12 Pro procura
  faixas compatíveis por Camelot **e** energia, e sugere o que tocar a
  seguir[35]. É a versão comercial do "destaque de keys compatíveis" acima —
  e confirma que o destaque é feature de prep, não de performance.
- **O mesmo padrão no ecossistema do autor do nosso modelo:** o "Ghost
  Curator" (que nasceu do "Mixable Tracks") diz ao DJ "o que tocar a seguir:
  as faixas da tua biblioteca que misturam melhor com a que está a tocar,
  ordenadas"[42]. É a mesma ideia do destaque de compatibilidade, noutro
  produto, do mesmo autor — sinal de que é uma feature de **preparação**, não
  de performance.
- **Análise de progressão de acordes + export MIDI** (12 Pro) e **Camelot Art**
  (queima a key na capa) — a data de lançamento (25 de novembro de 2026) e essa
  lista vêm de um blog de terceiros, não do produto[39]; separação de stems
  offline e análise de acordes estão noutro campeonato — Camelot Art é um truque
  de metadados, não de detecção[37].
- **Análise por seção** — medida acima: valor de vitrine, ≈2 % de tracks.
- **"Modo limpeza de biblioteca"** (detectar conflitos entre tags) — útil e
  barato: o djdeck já tem `tagged_key` (a tag) e `analysis_results.key_camelot`
  (o detectado) **no mesmo banco**. A comparação é uma query.

---

## 8. Riscos

| Risco | Como o levantamento o trata |
|---|---|
| Números de fornecedor apresentados como medição | Separação explícita: claim (MIK, OpenKeyScan, stratum-dsp docs) vs medição independente (Euphoria, Cratefox, key lime)[7][13][20][28] |
| Comparar benchmarks diferentes | As tabelas dizem o corpus; MIREX em GiantSteps ≠ MIREX em FMAKv2 ≠ % de um teste ao ouvido |
| GiantSteps não é cego para a família drone | Assinalado[9]; os números de perito (88,0 %) são os defensáveis |
| Licença dos pesos | `s-key` non-commercial → descartado[3]; `keymyna` sem licença → descartado[25]; drone-v2 MIT em código **e pesos**[8][9] |
| Tratar "o rekordbox faz template matching" como facto | O djdeck não replica o mecanismo do rekordbox; o guia do OpenKeyScan é documentação de fornecedor e as medições independentes são a referência decisória |
| CQT novo errado | Regra do projeto: validar contra `librosa` em Python antes de portar[3] |
| Cache obsoleto após troca de modelo | `currentAnalysisVersion` tem de subir (3 → 4) |
| Depender de um upstream de uma pessoa só | A Rekordcloud é "a empresa por trás do Lexicon DJ" e descreve-se como **"uma operação de uma pessoa só"**[40]. O modelo que o djdeck embute vem desse upstream[10]: a licença MIT protege o código, não o ritmo de manutenção |
| Confundir o número do marketing com o do motor que corremos | Distinguido em §2.8: os 79,4 % são do modelo **base**; o `openkeyscan3.pt` é a versão **melhorada**, sem medição pública[42] |

---

## Sources

[1]: https://mixedinkey.com/harmonic-mixing-guide/pioneer-dj-rekordbox-key-detection/ — "Pioneer DJ Rekordbox Key Detection" (página de fornecedor; claim, não medição)
[2]: https://arxiv.org/html/2501.12907 — "S-KEY: Self-Supervised Learning of Major and Minor Keys from Audio" (ICASSP 2025)
[3]: https://github.com/deezer/s-key — repo do S-KEY; **os pesos não estão sob MIT**
[4]: https://github.com/deezer/stone — repo do STONE (ISMIR 2024)
[5]: https://arxiv.org/html/2407.07408v2 — "STONE: Self-supervised Tonality Estimator" (ISMIR 2024)
[6]: https://github.com/lvndry/euphoria/blob/main/docs/concepts/accuracy.md — "Euphoria — Accuracy" (medições, generalidades, custo)
[7]: https://github.com/lvndry/euphoria/blob/main/bench/results/giantsteps.md — "Euphoria bench — GiantSteps results" (tabelas por detector)
[8]: https://github.com/lvndry/drone — repo do drone-v2 (MIT)
[9]: https://huggingface.co/lvndry/drone — ficha de modelo do drone-v2 (contrato nativo, tabelas de acurácia)
[10]: https://github.com/rekordcloud/openkeyscan-analyzer — repo do modelo atual do djdeck (MIT, © 2025 Alexander Sommer)
[11]: https://github.com/a1ex90/MusicalKeyCNN — benchmark MIREX vs Mixed In Key 8.3 e RekordBox 7.12 (mesmo autor do [10])
[12]: https://essentia.upf.edu/algorithms_reference.html — Essentia, `Key` / `KeyExtractor`
[13]: https://github.com/ck92-commits/giantsteps-key-benchmark — harness agnóstico de detector, graduação "the DJ way", GiantSteps+
[14]: https://arxiv.org/html/2604.10021 — "Masked Contrastive Pre-Training Improves Music Audio Key Detection" (KeyMyna)
[15]: https://github.com/rekordcloud — org do autor do modelo atual
[16]: https://www.openkeyscan.com/rekordbox-key-detection-guide — "Rekordbox Key Detection: How It Works & How to Improve It" (fornecedor; a descrição do mecanismo do rekordbox não é confirmada pela RE)
[17]: https://www.openkeyscan.com/benchmarks — página de benchmarks do OpenKeyScan (claim, sem números)
[18]: https://www.openkeyscan.com/cnn-music-analysis-explained — "How Convolutional Neural Networks Detect Musical Key" (explicação, fornecedor)
[19]: https://www.igroove.com.br/post/8-recursos-%C3%BAteis-do-rekordbox-para-djs — "8 recursos úteis do Rekordbox para DJs" (contexto de fluxo de trabalho)
[20]: https://arxiv.org/html/2611.02408v1 — "Deployment-constrained key estimation with a DSP-guided transformer reranker" (key lime; footprint e MIREX)
[21]: https://github.com/djpardis/trailmix — repo do trail mix / key lime (Apache-2.0)
[22]: https://github.com/HLLMR-VENTURES/stratum-dsp — stratum-dsp (MIT OR Apache-2.0); os docs prometem 72,1 % — medido: 30,6 %
[23]: https://github.com/MTG/essentia — Essentia (AGPL-3.0)
[24]: https://github.com/mixxxdj/libkeyfinder — libkeyfinder (GPL-3.0)
[25]: https://github.com/echo-cipher/keymyna — repo do KeyMyna (sem arquivo de licença)
[26]: https://arxiv.org/html/1808.05340 — "Genre-Agnostic Key Classification With Convolutional Neural Networks" (KeyNet, ISMIR 2018)
[27]: https://mixedinkey.com/best-key-detection-software/ — comparação de Bas Curtiz (2025), 2 700+ faixas
[28]: https://blog.dubspot.com/dubspot-lab-report-mixed-in-key-vs-beatport — teste de 200 faixas julgadas ao ouvido
[29]: https://github.com/CPJKU/madmom — madmom (referência supervisionada nos papers)
[30]: https://raw.githubusercontent.com/lvndry/euphoria/main/crates/euphoria-core/src/detect/drone/network.rs — port nativo do drone-v2 em Rust, sem runtime de inferência
[31]: https://www.openkeyscan.com — homepage do produto OpenKeyScan (do autor do modelo atual; alegação de outperform sustentada pelo teste [34])
[33]: https://www.openkeyscan.com/how-it-works — pipeline do analisador em 4 passos (contrato que bate com o do djdeck)
[34]: https://www.reddit.com/r/DJs/comments/1ms1yds/key_detection_comparison_2025/ — chart do Bas Curtiz: 2 700+ faixas aferidas de ouvido; MIK 85,2 %, MusicalKeyCNN 79,4 %, Traktor Pro 75,4 %, rekordbox 72,2 %, Serato 64,2 %; relativa maior/menor conta como acerto
[35]: https://mixedinkey.com/pro/ — Mixed In Key 12 Pro (página do produto): análise exige internet; Dynamic Playlist por key e energia
[36]: https://mixedinkey.com/holiday-sale-2026/ — Mixed In Key 12 Pro no Holiday Sale 2026 ($49 upgrade; $129 DJ Collection)
[37]: https://mixedinkey.com/learn-more/ — Mixed In Key 12, lista de features (inclui "energy level for each segment"; alegação de accuracy, sem corpus)
[38]: https://mixedinkey.com/workflows/use-energy-level-detection/ — como o Energy Level funciona: escala 1-10, alta frequência como fator, regra do "um nível", e a ressalva de que a nota por faixa não descreve cada breakdown
[39]: https://aidjsets.com/blog/mixed-in-key-12-pro-the-ultimate-dj-mashup-and-prep-studio — blog de terceiros sobre o lançamento do 12 Pro (25 de novembro de 2026): separação de stems, análise de acordes, Dynamic Playlist, Camelot Art
[40]: https://www.lexicondj.com/pt-br/about — Lexicon DJ "Sobre": a Rekordcloud é a empresa por trás do Lexicon; operação de uma pessoa só; o Lexicon deixou de ter parte de site
[41]: https://www.lexicondj.com/openkeyscan — Lexicon + OpenKeyScan: "79,4 % accuracy in independent tests" e 414 vs 98 faixas/min
[42]: https://www.lexicondj.com/blog/introducing-open-key-scan-free-key-detection — blog do autor: "OpenKeyScan is build with MusicalKeyCNN and improved beyond that"; integração no Lexicon 1.10 (março de 2026); Ghost Curator

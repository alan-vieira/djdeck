# Changelog

Todas as mudanças relevantes deste projeto são documentadas aqui.

O formato segue [Keep a Changelog](https://keepachangelog.com/pt-BR/1.1.0/) e
o versionamento segue [SemVer](https://semver.org/lang/pt-BR/).

## [0.10.6] - 2026-12-30

### Alterado

- **Geometria do layout unificada nos motores** (achado 3.1 da auditoria de
  layout): `DeckComponent`, `MixerComponent` e `ChannelStripComponent`
  delegam agora o seu `resized()` nos motores puros
  (`DeckLayout`/`MixerLayout`/`ChannelStripLayout::calculate`) - a geometria
  vive num só sítio e os testes gateiam o código que a app executa.
  `MixerLayout`/`ChannelStripLayout` reescritos para o modelo mock 10 v0.2
  que os componentes corriam (o motor velho descrevia o modelo Figma
  abandonado de 109 px - os testes validavam código que a app não executava).
  A divisão de zonas do deck usa a aritmética manual exacta que a produção
  corria (o `juce::FlexBox` trunca os bounds e divergia 1 px).
- **Escala neutralizada**: as delegações passam 1.0 - o mecanismo de escala
  dos componentes não chegava a qualquer geometria (achado 3.2).
- **Separação simétrica deck/mixer (grade)**: implementada a decisão de
  2026-12-28 - costura de 2px de CADA lado do mixer ("deck1 | 2px | mixer |
  2px | deck2"), decks (W-94-4)/2 = 671px a 1440. O motor (`ResponsiveLayout`)
  alinhado nos dois caminhos (fallback subtrai 2*gap; FlexBox com spacers de
  gap); a fixture `responsiveSpec` regenerada com `FULL_GAP=2` no gerador;
  `test_desktop_layout` passou de "full bleed" para grade. As linhas de 1px
  do `MainComponent` seguem os bounds do motor. O gate "responsiveSpec (Full)"
  (9 asserções vermelhas) fica verde. Altera a imagem: decks 672->671, aparece
  costura à direita do mixer.
- **Limpeza de avisos do compilador (Release /W4)**: 46 avisos corrigidos nos
  ficheiros manuais (`RegionLayouts`, `DeckTransportLayout`, `ResponsiveLayout`,
  `MainComponent`) — `static_cast` explícitos nas conversões dos motores FlexBox
  e `setBounds` (C4244), parâmetros/variáveis não usados marcados com `(void)`
  ou removidos (C4100/C4189), e os campos deprecados `Display::userArea`/
  `totalArea` substituídos por `userBounds`/`logicalBounds` + `toNearestInt()`
  (C4996, equivalência verificada em `juce_Displays`). Sem mudança de
  comportamento: suite 433 casos / 385057 asserções verde. Restam 2 avisos no
  ficheiro **gerado** `LayoutConfigCompact.hpp` (fora do âmbito; a correção
  certa vive no `layout_codegen.py`).

### Removido

- `Source/RekordboxColours.h` (paleta morta - sem consumidores desde a
  v0.10.2) e as secções `mirroring` e `mixer` (109 px) de `Source/layout.json`
  (modelo que o código já não seguia); o codegen deixa de emitir `mirroring`.
- `setLayoutScale()` do `MainComponent` (7 chamadas - escala morta: os
  componentes ignoravam-na).

### Corrigido

- **D6 — modelo ONNX tinha fallback para o diretório de trabalho atual**
  (plano de correções 2026-12-28, Onda 3). `locateBeatThisModel()`
  (`AnalysisService.cpp`) e `locateModelFile()` (`KeyModelSession.cpp`)
  aceitavam o modelo no CWD quando não existia ao lado do executável: uma
  instalação incompleta podia passar a carregar um modelo de um diretório
  não confiável apenas porque o processo foi lançado de lá. Agora procuram
  **apenas** no diretório do executável; ausente, o erro é claro e
  registado no log (o fallback DSP de BPM/tom continua disponível). FIX
  guardado por varredura de fonte em `tests/test_key_analyzer.cpp`
  (`[D6]`): nenhum dos dois localizadores pode voltar a consultar o CWD —
  o cenário de runtime do plano não é alcançável no processo de testes sem
  seams invasivos (singleton com `ready` pegajoso + `detect()` a
  sobrescrever o erro de `loadModel`), declaração no teste.

- **D8 — gate isolado dos modelos de tom saltava com o modelo presente**
  (plano de correções 2026-12-28, Onda 3). `KeyModelSession::isReady()`
  devolvia `modelEnabledForTest && ready`, mas `ready` só passa a `true`
  depois da primeira inferência (`loadModel()` é chamado dentro de
  `detect()`) — o filtro isolado `[KeyAnalyzer][Model]` saltava 2 casos
  (exit 4) **mesmo com o modelo ao lado do executável**, confundindo
  "ainda não carregado" com "ausente". Agora `KeyModelSession::isAvailable()`
  distingue os dois estados (ficheiros existem ≠ sessão carregada) e o gate
  salta apenas quando `!isAvailable()`. Gate verificado:
  `djdeck_tests.exe "[KeyAnalyzer][Model]"` isolado ⇒ **2 casos executados**
  (10 asserções, exit 0) com o modelo presente.

- **D7 — inferência ONNX copiava a saída sem validar o tensor real**
  (plano de correções 2026-12-28, Onda 3). `ort_bridge_run_chunk` e
  `ort_bridge_run_key` copiavam `totalChunk`/`numClasses` floats de cada
  saída sem verificar tipo nem forma do tensor devolvido pelo `Run` — um
  modelo substituído com saída `[1,1]` (que passa a `validate_signature`,
  que só vê nome/rank) fazia a cópia ler fora do limite do tensor e
  devolve-los como se fossem a inferência. Agora cada saída é validada
  depois do `Run` (FLOAT + rank 2 + dims `[1, totalChunk]` no Beat This;
  contagem de elementos `== numClasses` no KeyNet) e a divergência recusa
  a inferência — o detector trata o erro com o fallback DSP. RED provado
  em `tests/test_beat_this_feature.cpp` (`[D7]`: `rc == 0` com cópia OOB
  antes da correção) com fixture gerado por
  `tools/make_wrong_output_shape_fixture.py` (onnx 1.23.2, sha256/tamanho
  pinados no teste); guarda de não-falsos-positivos nos dois modelos reais
  (`beat_this_small0`, `openkeyscan3`).

- **A1 — encerramento do `AnalysisService` podia fechar a base sob um job vivo**
  (plano de correções 2026-12-28, Onda 2). O destrutor chamava
  `removeAllJobs(true, 5000)` sem observar o retorno: o sinal de saída do JUCE
  não era consultado pelo job nem pelo pipeline (que só olha para a flag de
  cancelamento do serviço), logo a interrupção não chegava — e se o timeout
  expirasse, `workerDb.close()` fechava a conexão sob um job vivo. Agora o
  destrutor posta a flag de cancelamento de todas as faixas **antes** do
  `removeAllJobs` (o pipeline aborta por bloco), o `runJob` consulta
  `shouldExit()`, há segunda espera com timeout maior, e a conexão **só é
  fechada se a drenagem for bem-sucedida** — em caso contrário fica registada a
  falha segura. RED provado em `tests/test_analysis_service.cpp`
  (`[A1-shutdown]`: job em curso não era cancelado — `sawCancel == false`;
  destruição demorava os 3 s do job em vez de abortar em ~5 ms).

- **A4 — reanálise de ficheiro alterado deixava linha mista**
  (plano de correções 2026-12-28, Onda 1). Em `persistAnalysisResult`, o
  ramo "sem grade nova" preservava o par BPM/grade anterior **sem comparar
  o `content_hash` persistido com o novo**: substituir os bytes de uma
  faixa e reanalisá-la sem deteção de beats gravava hash/waveform/tom
  novos ao lado de BPM/grade de OUTRO conteúdo — e `hasReusableAnalysis`
  congelava essa linha como reutilizável para sempre. O callback tardio do
  deck (`MainComponent`) piorava o efeito: aplicava o BPM novo ao deck com
  a grade antiga lida do banco. Agora a preservação só ocorre com
  evidência de conteúdo igual (hashes conhecidos e idênticos); com hashes
  conhecidos e diferentes, a grade antiga é removida na mesma transação
  (com registo no log) e o BPM novo é persistido. Hash vazio de qualquer
  lado mantém a regra M7 (reanálise sem grade não destrói a linha). RED
  provado em `tests/test_library_database.cpp` (`[A4-mista]`: `128 == 90`
  antes da correção) + guarda do contrato do deck em
  `tests/test_deck_bpm_display_source.cpp` (`[A4-guard]`).

- **A5 — decodificação truncada era aceite como análise completa**
  (plano de correções 2026-12-28, Onda 1). No `TrackAnalysisPipeline`, um
  `read()` falso depois do primeiro bloco era tratado sempre como fim de
  stream natural (`break` silencioso) e `waveformTotalSamples` passava a
  valer o offset onde a descodificação parou — um MP3 corrompido ou
  truncado terminava com `analysis_status='done'` e a cache passava a
  reutilizar o prefixo como se fosse a faixa inteira, para sempre. Agora o
  pipeline compara o offset final com o comprimento declarado do reader:
  a falta é tolerada até `max(2 blocos, 1 segundo)` — o overshoot natural
  do EOF do MP3Reader do JUCE 9 (overshoot medido nesta máquina: máximo
  0,685 s em 431 MP3s reais; nas 17 faixas da biblioteca ≤ 0,615 s) — e
  acima disso devolve erro ("descodificacao truncada"), que o
  `AnalysisService` já tratava como `failed` sem persistir. Tolerância
  validada contra os 431 MP3s de `D:\Músicas`: zero falsos positivos; os
  4 ficheiros acima da tolerância estão de facto corrompidos (faltam
  30–209 s de áudio — exatamente a classe de ficheiro que antes era
  aceite como análise completa). RED provado: truncamentos a
  5/10/25/50 % terminavam com sucesso antes da correção; regressão
  inversa (overshoot natural de ~0,62 s) continua a terminar bem.

- **A3 — submissão de análise rejeitada deixava a faixa presa em `queued`
  para sempre** (plano de correções 2026-12-28, Onda 1).
  `PlaylistComponent::submitVerificationFor` descartava o retorno de
  `AnalysisService::submit`, que devolve `false` quando a conexão da worker
  está indisponível (achado M3: `databaseUnavailable || !workerDb.isOpen()`).
  O estado ficava gravado como `queued` na memória e no banco, o indicador de
  atividade girava e nada terminava — e a fila/reabertura liam esse estado
  para sempre. Agora a submissão recusada termina em `failed` com um erro
  legível ("serviço de análise indisponível"), na memória e no banco, e o
  indicador desliga se não houver outra verificação ativa. RED provado:
  `tests/test_playlist_component.cpp` (caso `[hotfix][A3]`) falhava com
  `queued == "failed"` antes da correção.

- Teste do jog: cores alinhadas pela paleta padronizada (v0.10.2, commit
  58bf4da) e amostragem em 12 pontos (a premissa dos 4 cardinais era frágil
  ao corte de 16 graus).
- `tools/check_layout_snapshots.py` realinhado pela paleta padronizada (a
  premissa "mixer != sidebar por cor" já não é verificável - as superfícies
  convergiram para `#1E1E1E` por design).
- **Quoting RFC 4180 no CSV da ferramenta de batch de tom**
  (`tests/test_key_collection_scan.cpp`). O CSV concatenava os campos com
  vírgulas sem aspas — um filename/tag/error com vírgula partia as colunas da
  linha (bug observado no batch de 120: 1 linha malformada). Novo helper
  `csvField`: campo com vírgula/aspas vai entre aspas duplas (aspas internas
  duplicam-se), nova linha/CR torna-se espaço; aplicado aos campos de texto
  livres. Verificado end-to-end: `Artist, Song (feat. X).m4a` → filename entre
  aspas + colunas intactas.
- **Filtro LP/HP com varrimento exponencial + lado passa-alta corrigido +
  rampa one-pole** (`Source/DeckPlayer.{h,cpp}` — `filterCutoffHz` pura +
  `updateFilterCoefficientsIfNeeded`). O mapeamento linear antigo do knob
  concentrava a acção audível numa fracção minúscula do curso (o filtro
  "não fazia nada" durante a maior parte do varrimento e colapsava no fim —
  audível como trancos em vez de varrimento) e o lado passa-alta estava
  invertido no código histórico (o som sumia/voltava ao virar a manivela).
  O corte varre agora exponencialmente 20 Hz–20 kHz (3 décadas; medido no
  T5: -3.09/-3.10 dB no cutoff ≈632 Hz a ±0.5, paragem -36.7/-32.1 dB) e os
  parâmetros de EQ (low/mid/high) e de filtro passam por uma rampa one-pole
  (τ ≈ 20 ms, um passo por bloco de áudio) — os degraus audíveis nos
  coeficientes desaparecem. `filterCutoffHz` testada em
  `tests/test_deckplayer_filter.cpp`; curvas medidas em
  `tests/test_mixer_frequency_response.cpp` (T5).

### Adicionado

- `tests/test_layout_parity.cpp`: gate de paridade novo (3 casos / 34
  asserções) que compara os bounds dos filhos dos componentes reais com o
  `::calculate` dos motores puros - validado com RED (injecção de 1 px no
  crossfader -> gate falha).
- **Corpus de regressão de áudio fim-a-fim** (`tests/test_audio_corpus.cpp`
  + `tests/CorpusSignals.h`; T1 do plano de testes
  `.hermes/plans/2026-12-28_202113-test-strategy-djdeck.md`): os testes
  existentes cobriam cada elo isoladamente (TempoEstimator a partir de
  timestamps; BpmDetector/DSP a partir de áudio; BeatThisDetector a partir
  de frames golden), mas ninguém percorria o caminho COMPLETO de produção
  ficheiro→BPM. Este corpus alimenta o `TrackAnalysisPipeline::analyse` com
  cliques determinísticos de BPM conhecido (gerados em memória, LCG semeado
  — reprodutível byte a byte) e afirma: BPM dentro de ±1,0 (calibrado por
  medição — desvio máximo +0,45 BPM; apertado o suficiente para apanhar uma
  regressão de oitava, a classe de bug da v0.7.15); invariantes por caminho
  (ML → grade válida com bpm igual; DSP → nunca inventa grade de batidas);
  o caminho ML é exercitado pelo menos uma vez; e casos-limite (silêncio e
  ruído → erro limpo, sem inventar BPM; 0,5 s → não rebenta). 2 casos / 33
  asserções. Medido: o Beat This trava nos cliques a 120–140 BPM (confiança
  0,96–0,99, grade válida); a 90/174 BPM cai no fallback DSP, também exacto
  — a lógica ML→fallback fica provada fim-a-fim, não elo a elo.
- **Gate ASan para a suite (build de diagnóstico, default OFF)** — opção
  `DJDECK_ENABLE_SANITIZERS` + `tools/run_sanitizers.ps1`: corre a suite sob o
  AddressSanitizer do MSVC (`/fsanitize=address`). O MSVC **não tem UBSan/TSan**
  no Windows (`/fsanitize=undefined` é só Clang/GCC) — o ASan é o único
  sanitizador disponível e apanha justamente OOB (D7) e UAF (A1). Baseline
  medido: suite `~[responsive]` **CLEAN sob ASan** (406 casos / 227143
  asserções, 0 relatórios AddressSanitizer, exit 0); a mordida do gate foi
  verificada com um OOB deliberado (heap-buffer-overflow reportado). Exige
  instrumentar Catch2+TagLib junto (senão LNK2038 nas anotações de contentores
  do STL). Limite (§6-Q2): a DLL do ONNX Runtime não é instrumentada → bugs
  internos do ORT ficam fora; o OOB do djdeck nas cópias de `ort_bridge` (D7)
  é coberto. Build normal inalterado (opção OFF por defeito).
- Tipografia: literais "Segoe UI" substituídos pelo token
  `layout::typography::fontFamily` (BigWaveforms, HotCuePads, ChannelStrip).
- **Batch de tom — varredura diagnóstica da detecção de key em colecção real**
  (`tests/test_key_collection_scan.cpp`; caminho B, extensão do T1 do plano
  de testes). Ferramenta opt-in (tag `[collection]`, activada pela variável
  `DJDECK_KEY_COLLECTION`; salta em silêncio quando ausente, por não partir a
  suite hermética) que mede o que a app realmente detecta, não uma
  reimplementação: replica o caminho de produção exacto (`TrackAnalysisPipeline`
  a descodificar → observador de blocos → `KeyAnalyzer` a reamostrar a taxa
  nativa para 44,1 kHz + CQT + KeyNet → `finish()`), lendo a tag de tom com o
  `TagLibReader`. Reporta distribuição de keys, estatísticas de confiança,
  ambíguas, cobertura de tags e accurácia vs tag normalizada (tag→Camelot
  aceita Camelot directo, clássica completa/abbreviada e enarmónicos), com CSV
  incremental por faixa (sobrevive a corridas longas interrompidas). Opções:
  `DJDECK_KEYSCAN_LIMIT` (amostra), `DJDECK_KEYSCAN_SEGMENT_SECONDS` (limita a
  análise de tom aos primeiros N segundos — a key é estável ao longo da faixa;
  medido ~55 s/faixa inteira → ~27 s com segmento de 60 s, pois a inferência
  ONNX em CPU domina) e `DJDECK_KEYSCAN_CSV` (saída). A amostra é embaralhada
  (`std::shuffle`, mt19937 com seed fixa → reprodutível) para o `LIMIT` não
  apanhar as primeiras N da ordem do filesystem (viciado nas pastas alfabéticas
  iniciais). Validado na colecção real (`D:\Músicas`, 488 faixas): deteções
  reais, tags batem, mecanismo fim-a-fim.
- **T3 — fuzz determinístico do parser de beat-grid `decodeBeatGrid`**
  (`tests/test_parser_fuzz.cpp`; plano de testes
  `.hermes/plans/2026-12-28_202113-test-strategy-djdeck.md`). Alvo: o BLOB
  DJBG v1 que a LibraryDatabase descodifica em cada carregamento da
  biblioteca — o parser persistido/externo com mais tráfego. Sem libFuzzer
  (não corre em MSVC) → fuzz determinístico in-process com LCG semeado
  (semente fixa → corrida reprodutível). Três fases: (1) propriedade
  round-trip — 2000 grades válidas, encode→decode, descodificam e preservam
  os campos (confiança via float, com tolerância); (2) robustez a mutação —
  20000 blobs válidos mutados (flip de bit, truncagem, extensão, remoção,
  corruptão de uma word de 32 bits) não rebentam e, se descodificarem, o
  resultado é válido (contrato: sucesso ⇒ grade `isValid()`); (3) lixo
  aleatório — 20000 blobs (por vezes com a magia 'DJBG' válida) não rebentam.
  **156404 asserções**, verdes no build normal E sob ASan (gate T2, árvore
  `Builds_asan`, via `tools/run_sanitizers.ps1 -SuiteFilter "[fuzz]"`) —
  clean, sem OOB/UB. O parser já era robusto por construção (Cursor com
  limites + guardas de overflow + `isValid()` final), por isso o valor é de
  **regressão**: qualquer afrouxamento futuro rebenta aqui, e a mordida sob
  ASan está confirmada (o baseline do T2 provou que um OOB deliberado é
  reportado). O fuzz justifica-se já: apanhou o gerador a emitir
  `downbeatShiftBeats = -128`, que `isValid()` rejeita de propósito (domínio
  `[-127, 127]`, a par do limite de `shiftDownbeat`) — corrigido o gerador,
  o parser estava certo. Nota honesta sobre os restantes alvos do plano: o
  manifesto JSON (`BeatThisDetector::loadManifest`) é robusto por inspecção,
  mas file-based/privado — fuzzillar limpo exigiria uma seam de testabilidade
  (fora do âmbito do T3, que é teste e não refactor); os headers WAV não têm
  parser próprio no djdeck (JUCE/TagLib descodificam). Tags `[fuzz][grid]`.
- **T6 — invariantes property-based para DB/cache** (`tests/test_library_properties.cpp`;
  plano de testes `.hermes/plans/2026-12-28_202113-test-strategy-djdeck.md`).
  Complementa os casos pontuais (A4/A5/M5/M7 em `test_library_database.cpp`)
  com **geradores semeados adversariais** e invariantes afirmadas sobre muitas
  faixas/ops (semente fixa → corrida reprodutível; tags `[library][prop]`).
  Quatro invariantes: (1) round-trip `upsertTrack`→`loadTracks` preserva todos
  os campos, sobre 60 faixas com metadados adversariais (unicode acentuado/CJK/
  emoji, vazio, muito longo, apóstrofo/aspas/backslash/%); (2) o cache de
  análise só reutiliza com o MESMO `contentHash` — conteúdo alterado deixa de
  ser reutilizável e não há linha mista (A4), cobrindo a lição do A5 (hash
  trocado MANTENDO size/mtime) e truncamento; (3) ordem de playlist estável sob
  add/remove/re-add (M8: duplicata ignorada, remoção sem renumeração); (4)
  migração idempotente (duas passagens não duplicam; banco já contido → 0).
  **1235 asserções / 4 casos, verdes**; suite completa verde (412 casos) e zero
  warnings no ficheiro. As invariantes mantiveram-se sob os inputs adversariais
  (a camada DB já era robusta), por isso o valor é de **regressão**: qualquer
  afrouxamento futuro rebenta aqui.
- **T8 — métricas objectivas de artefacto no time-stretch**
  (`test_time_stretch_quality.cpp`, extensão dos casos existentes; plano de
  testes `.hermes/plans/2026-12-28_202113-test-strategy-djdeck.md`). Acrescenta
  a dimensão de ARTEFACTO aos 4 casos já existentes (pitch imóvel, taxa,
  latência×taxa), medida contra o motor actual (Signalsmith) e calibrada com
  margem — valor de **regressão** (tags `[TimeStretch][quality][artefacts]`).
  (1) **Dropouts**: RMS mínimo por janela num tom contínuo a 1.0/0.86/1.16 e
  numa transição de taxa 1.0→1.16 (key-lock on) — medido ~0.700 em todos (o ideal
  do seno unitário é 0.707), limiar 0.5: zero silgos inesperados. (2) **Pureza
  espectral** (FFT 4096 + Hann): fracção da energia concentrada a 440 Hz —
  medido ~0.99999 a todas as taxas, limiar 0.95: a saída é um seno quase perfeito,
  sem granularidade de fase. A mordida é real: um resampling disfarçado daria
  510 Hz a 1.16x (pureza ~0) e um dropout leva uma janela a ~0 — ambos rebentam
  nos limiares. O golden perceptivo (opcional no plano) ficou de fora. Suite
  completa verde (415 casos), zero warnings.
- **Suporte a m4a/aac no pipeline de análise** (`Source/TrackAnalysisPipeline.cpp`
  + teste `[Pipeline][m4a]` em `tests/test_analysis_pipeline.cpp`). Causa raiz
  investigada e verificada no código-fonte: o JUCE (registerBasicFormats) não tem
  decoder AAC/m4a — o `WindowsMediaAudioFormat` é o velho Windows Media Format SDK
  (wmvcore.dll), que só reivindica `.mp3/.wmv/.asf/.wm/.wma` — logo
  `createReaderFor(.m4a)` devolvia null e a faixa morria com "nao foi possivel
  abrir o reader de audio" (2 m4a de 120 falharam no batch de tom). **Fallback
  gracioso**: quando `createReaderFor` devolve null, descodifica-se via ffmpeg
  (se no PATH) para um WAV temp + abre-se esse (guard RAII apaga-o depois); sem
  ffmpeg, mantém-se o erro original — sem regressão para mp3/wav/flac.
  Verificado ponta-a-ponta: click 128 BPM → m4a (AAC) → pipeline descodifica +
  detecta 127.996 BPM. Alternativa limpa a longo prazo (sem dep. externa): reader
  Media Foundation nativo. Suite completa verde (416 casos).
- **T4 — stress de concorrência GUI-write/áudio-read no `DeckPlayer`**
  (`tests/test_audio_thread_stress.cpp`; plano de testes
  `.hermes/plans/2026-12-28_202113-test-strategy-djdeck.md`). A auditoria do
  passo 1 ("confirmar com grep/leitura antes de escrever") revelou que a lacuna
  "fase em playback a taxa ≠ 1" **já estava coberta**:
  `test_deckplayer_pitch_grid.cpp` afirma que o pitch não desloca a fase na
  grade (< 1% de batida — os números do fix v0.8.0: 635 amostras = 14,4 ms =
  2,9% de batida) e `test_deckplayer_keylock.cpp` afirma o delta de latência
  ≈ 635 amostras a 1.16x — por isso não se escreveu teste redundante. O
  entregável real foi o **stress de concorrência**: a thread de GUI martela
  ganho/EQ/filtro/pitch (varredura determinística) enquanto a thread de áudio
  puxa 800 blocos de 512 — afirma saída finita + encerramento limpo
  (`stop`/`releaseResources` sem UAF), nos dois modos (key lock com time-stretch
  e vinyl com resampler). Guarda a lição do M13 (ganho escrito sem atómico) e o
  contrato do WIP da rampa one-pole (a GUI publica alvos em atómicos; o áudio
  lê um passo por bloco). **Nota honesta**: o MSVC não tem TSan no Windows
  (facto medido no T2) — o ASan apanha OOB/UAF, não corridas de dados; este
  teste é um guard de "sem crash / saída finita", não um detector de raças.
  Suite completa verde (435 casos / 385065 asserções), zero warnings. Tags
  `[DeckPlayer][stress]`.
- **T5 — resposta em frequência medida do EQ/filtro do `DeckPlayer`**
  (`tests/test_mixer_frequency_response.cpp` + geradores `sine`/`pinkNoise` em
  `tests/CorpusSignals.h`; plano de testes
  `.hermes/plans/2026-12-28_202113-test-strategy-djdeck.md`). O passo "seno
  step" da tríade: um seno puro a frequência F é gravado em WAV, carregado no
  DeckPlayer (vinyl @ 1.0) e o RMS estacionário (salta 0.4 s de transitório +
  rampa one-pole) é dividido pela referência FLAT medida pelo MESMO caminho —
  o resampler cancela e a razão isola o EQ/filtro. Curvas medidas: **mid peak
  @ 1000 Hz** dá +6/-6 dB exactos (margem ±0.3; flat ±0.1) — no centro o ganho
  é o fator linear exato; **shelves** @ 250/4000 Hz na banda passante ~+6 dB
  (margem ±1.5); **LP/HP bipolar** (Q 0.7, cutoff = `filterCutoffHz`): a ±0.5 o
  cutoff é ≈632 Hz e o seno ali mede **-3.09/-3.10 dB** (margem ±1.0), com
  paragem forte — LP @5 kHz mede **-36.7 dB**, HP @100 Hz mede **-32.1 dB**
  (limiar < -18). O passo "rosa": `pinkNoise` semeado (método Kellet sobre o
  mesmo LCG do `whiteNoise`) dá smoke de banda larga — energia graves/agudos
  **1.86** contra **0.053** do branco (PSD ~1/f vs plana; a comparação
  rosa-vs-branco é robusta, a escala cancela). A rampa tau não se duplica (fica
  no `test_deckplayer_filter.cpp` do WIP); crossfader/gain ficam nos M12/M13. A
  mordida: passar dB como fator linear (a armadilha A2 da auditoria) ou mover
  centros/Q rebentam nas margens apertadas do peak. Nota de build: o ficheiro
  entrou na lista explícita do CMakeLists porque o GLOB do Visual Studio não
  deteta ficheiros novos de modo fiável (mesmo padrão dos dois anteriores).
  Suite completa verde (**441 casos / 385106 asserções**), zero warnings. Tags
  `[Mixer][freq]`.

### Notas

- Identidade da imagem provada empiricamente: snapshots ANTES/DEPOIS
  (1440x900 e 1024x640) com diff pixel a pixel = 0 diferenças.
- **Separação da linha de decks (grade)**: o estado actual é assimétrico - a
  costura deck1<->mixer leva o gap de `columnGapPx` (2 px; linha + seam
  visíveis) e a fronteira mixer<->deck2 é encostada (a linha de 1 px funde-se
  com o fundo escuro; o gate `responsiveSpec (Full)` tem 9 asserções vermelhas
  contra o fixture full-bleed do gerador, `FULL_GAP = 0`). Decisão do
  utilizador (2026-12-28): **separação simétrica** - "deck1 | costura 2 px |
  mixer | costura 2 px | deck2" (decks de 671 px a 1440: (1440-94-4)/2).
  Implementação pendente (docs-first por instrução do utilizador); a
  divergência fica registada em `Source/ResponsiveLayout.h`.
- **Reorganização da documentação**: secção [0.10.5] inserida (lacuna
  preenchida com a evidência do commit ce99b49); README reestruturado (o bloco
  de status acumulava seis notas de release duplicadas deste CHANGELOG -
  removidas; tabela de divisórias corrigida); cadeia de releases do ROADMAP
  com ponteiro para as intermédias (v0.9.0, v0.10.0-v0.10.4) e link do
  CHANGELOG corrigido (`../CHANGELOG.md` a partir de `docs/`);
  `DOCUMENTACAO_LAYOUT_UI.md` ganha a secção 2.5 (separação entre módulos).

## [0.10.5] - 2026-12-27

### Documentação

- **Release documental** (commit `ce99b49`): README actualizado com as secções
  "Divisorias entre modulos" e "Cores da UI" (+25 linhas) e o status da
  release. Sem mudanças de código.
## [0.10.4] - 2026-12-27

### Alterado

- **Separadores entre modulos** (estilo Rekordbox 7): adicionadas divisorias
  visiveis entre bigwaveform|decks+mixer, decks+mixer|biblioteca,
  deck1|mixer e mixer|deck2. Linhas finas de 1px na cor preta
  (`#000000`) desenhadas por `paintOverChildren()` para nao serem cobertas
  pelos fundos dos componentes filhos. Espaco de 2px entre deck1, mixer e
  deck2 (`columnGapPx` em `layout.json`).

## [0.10.3] - 2026-12-27

### Documentacao

- **README documenta paleta de cores padronizada** (v0.10.2/v0.10.3): adicionada tabela de cores canônicas ao README (texto primario `#ffffff`, fundos de modulo `#1e1e1e`, waveforms `#000000`, jog `#ffffff`/`#1473eb`/`#000000`, pads `#0f0f0f`, zebrado tabela `#0f0f0f`/`#1e1e1e`) e atualizado o status para v0.10.3.

## [0.10.2] - 2026-12-27

### Alterado

- **Padronizacao de cores da UI** (decisao do utilizador 2026-12-27, cores medidas no Rekordbox 7.3.0 como referencia): unificou fundos de modulos em `#1e1e1e` (mixer, display do deck, zona dos pads, sidebar do browse, retangulo ao redor do jog, header da tabela de faixas), fundos de waveform em `#000000` (big e mini), anel externo do jog em `#ffffff`, anel interno do jog em `#1473eb` com preenchimento preto, pads de hot cue em `#0f0f0f`, texto primario em `#ffffff`, zebrado da tabela em `#0f0f0f` / `#1e1e1e`. Fontes: `Source/layout.json` (text.primary), `Source/MockColors.h` (mock cores) e literais hardcoded em `JogWheelComponent.cpp` (anel, preenchimento, elipse interna). Nenhum componente referencia mais a paleta morta `RekordboxColours.h`.

## [0.10.1] - 2026-12-27

### Alterado

- **Paleta de cores padronizada (codigo)**: aplicou `#1e1e1e` ao fundo do `DeckComponent` (igual ao modulo dos pads), `#1e1e1e` ao fundo do retangulo do `JogWheelComponent` (substituindo `#1a1a1a`), `#000000` ao fundo da `BigWaveformsComponent` e da `MiniWaveformComponent` (substituindo `#0d0d12` e `#10131c`), `#ffffff` ao anel externo do jog, `#1473eb` ao anel interno do jog com preenchimento preto. Fontes em `MockColors.h` e literais em `JogWheelComponent.cpp`.

### Corrigido

- **Quantize (Q)**: o rotulo "Q" ao lado do slider de pitch era so um
  `juce::Label` estico — sem estado, sem botao, sem handler de clique. Clicar
  nele nao fazia nada. Substituido por um `TextButton` toggle com estado
  `quantizeEnabled`: ligado = Q em `pitchBlue`, desligado = Q em `textGray`
  (apagado). Testes em `tests/test_deck_quantize_button.cpp`.
- **Sync (rodando pesado)**: o servo de fase corria a cada quadro (30 Hz)
  mesmo com o sync desligado no escravo, reescrevendo a razão no motor de
  audio 30 vezes por segundo. Agora so roda quando o botao SYNC esta ligado
  no cabecalho do escravo, e a cada 6 frames (~5 Hz). Com sync desligado,
  zero trabalho de sync no timer.
- **Filtro (passa-alta/passa-baixa)**: o knob FILTER nao tinha `setRange`,
  ficando no padrao do JUCE (0 a 1) — so permitia passa-baixa. Agora emite
  -1..+1 (negativo = passa-alta, positivo = passa-baixa). O motor em
  `DeckPlayer` ja aplicava `lowPass` para positivo e `highPass` para
  negativo. Teste em `tests/test_deckplayer_filter.cpp`.

## [0.10.0] - 2026-12-25

### Migracao do layout desktop (fases 1-6 e 8-9 do plano)

- Topologia nova ligada em producao: bandas 232 (waveforms) | 274
  (decks + mixer 94 fixo) | biblioteca flex (arvore 218 | tracklist);
  janela auto-ajustavel ao ecran com piso 1024x640 (`--snapshot` para
  verificacao off-screen).
- Interior do deck: display 40 (mock 07: identidade + conteudo + botoes
  BEAT SYNC/GRID/MASTER), mini waveform 34, zona 412|261 com troca de
  zonas no deck 2 (sem espelho); CUE/PLAY circulares; Q do quantize
  visivel; pads cinza do mock 08 com borda laranja em cue definido.
- Mixer mock 10: colunas 40|14|40, VU de 2px com gradiente ao centro,
  knobs 21 com labels, cursores finos (MockSliderLAF).
- Browser mock 11: sidebar expandida com paleta do mock; tracklist com
  zebrado e selecao ao mock.
- Paleta centralizada em `Source/MockColors.h` (copiado do sandbox);
  `layout.json` com mixerBackground #121214.
- Gates: suite 400 casos / 227079 assercoes (Debug e Release); gate de
  pixels multi-tamanho `tools/check_layout_snapshots.py`.

### Adicionado

- **`Source/ResponsiveLayout.h` — o motor comum dos dois modos (etapa E1).**
  Funções puras (sem estado, sem árvore de GUI), no padrão de
  `DeckHeaderLayout.h`: `metricsFor()` dá a escala global, `full()` dá as
  regiões do modo Full (waveforms, decks, mixer, biblioteca) e `compact()` dá
  as do modo Compact (barra, sub-barra, ondas, coluna de FX, faixa de
  efeitos, rodapé). Nenhuma geometria está escrita à mão: as regras vêm do
  bloco `responsive` de `Source/layout.json` via `LayoutConfig.hpp`.
  Gate em `tests/test_responsive_layout.cpp`: compara a geometria do motor
  com a fixture `responsiveSpec` — a saída **exacta** do gerador nos seis
  tamanhos de referência (Full 1452×813, 1280×768 e 1024×600; Compact
  1452×813 performance e browse, e 1024×600). Se o motor divergir do gerador
  num pixel, o teste falha. Um caso compara ainda o motor com os nós do
  **canvas real do Figma** (`figmaNodes`), que é a forma mais forte do gate:
  a geometria que o utilizador vê hoje.
- **`MainComponent::resized()` delega ao motor.** A geometria dos decks, do
  mixer e da biblioteca passa a vir de `responsive::full()` em vez das
  constantes `figmaNodes` espalhadas pelo ficheiro. A mudança **não move um
  pixel**: o layout é calculado para o tamanho canónico e centrado na janela,
  exactamente como antes. A etapa E2 é que passa a esticar o Full com a
  janela.
- **`Source/layout.json` ganha os blocos `responsive`, `figmaFrames` e
  `responsiveSpec`**, e `tools/layout_codegen.py` passa a emiti-los para
  `LayoutConfig.hpp` (namespace `responsive` com as regras, `responsiveSpec`
  com a geometria de referência).
- **Spec do modo Compact e do Full responsivo**
  (`docs/superpowers/specs/2026-12-16-xdj-compact-dd400-design.md`). O gate
  do Figma passou — os 5 frames foram gerados pelo plugin local no Figma
  Desktop e verificados visualmente — e o spec fixa agora a anatomia
  (geometria medida de cada secção do Compact), o contrato do motor comum
  (`Source/ResponsiveLayout.h`, funções puras como `DeckHeaderLayout.h`), as
  regras do Full responsivo híbrido e as três etapas de implementação com o
  gate de cada uma. Regista também as seis armadilhas que já custaram tempo
  (offset da secção, dois renderers que divergem, passo fixo com piso,
  ordem de pintura, `node --check` vs modo script do Figma, e as 176
  coordenadas absolutas por refactorizar).
- **`tools/figma_layout_generator.py` + `tools/figma_layout_renderer.js` —
  fonte única da geometria dos dois modos de UI.** Um ficheiro Python calcula
  os cinco cenários do layout (Full a 1280×768 e 1024×600; Compact a
  1452×813 em performance e em browse, e 1024×600) e alimenta dois
  consumidores: `--figma-js`, que emite código de Plugin API para criar os
  frames no Figma, e `--layout-json`, que emite o fragmento
  `responsive`/`figmaFrames` para fundir em `Source/layout.json`. Os números
  deixam de existir em duplicidade entre o Figma e o C++.
  `--print-summary` imprime a geometria calculada sem escrever ficheiros.
  Documentado em `docs/DOCUMENTACAO_LAYOUT_UI.md` §0.1.
- **Anatomia v2 do modo Compact, transcrita do Nexus DJ.** Das 8 capturas
  oficiais (`nexusdjapp.com/assets/`) e da homepage: barra de topo com
  `SOURCE`/`BROWSE`/`TAG LIST`/`PLAYLIST`/`SEARCH`/`MENU`, pílula do hardware
  ligado e modos `DECKS`/`MIXER`/`PADS`, relógio e `INFO`; sub-barra de
  estado (`REMAIN` com barra de progresso, `VINYL 1`/`VINYL 2`); duas big
  waveforms empilhadas com bloco de info à esquerda (`DECK n`, source, key,
  compassos) e playhead fixo a ~1/3; coluna da direita (`BEAT FX`,
  `COLOR FX`, `CH SELECT`, `FX LEVEL`, `BPM`, `TIME`, `BEAT`, `ZOOM`, `GRID`);
  faixa de efeitos com Beat FX (7 nomes), Color FX (6 nomes) e X-PAD de
  1/16 a 4; linha divisória a cheio; rodapé com dois decks lado a lado
  (número em círculo, título, key, artista, `TRACK`/`CONTINUE`/`QUANTIZE`/
  `A.HOT CUE`/`AUTO CUE`, `REMAIN` grande, `TEMPO %`, BPM, mini waveform com
  marcadores A–F e barra de espectro). O browse entra como overlay sobre o
  rodapé, com as colunas e acções das capturas (`BACK`, `+ TODAS NA TAG
  LIST`, `CARREGAR 1ª NO DECK LIVRE`, rating em estrelas, botões `1`/`2`).

### Decisões

- **O X-Pad ENTRA no modo Compact.** O X-Pad do RX3 é uma superfície *touch no
  ecrã* ("touch or slide your finger on X-PAD"), e o Nexus herdou-o por
  correr num ecrã touch. O ecrã do Compact vive no PC/tablet, logo também
  pode ser touch — é isso que dá ao DDJ-400 o poder que o RX3 tem
  nativamente. A faixa de efeitos traz o X-PAD de 1/16 a 4 batidas.
- **Plugin local do Figma Desktop (`tools/figma_plugin/`).** O MCP do Figma
  tem um teto de 20 chamadas/mês no assento `View` do plano Starter. O
  plugin local não passa pelo MCP, não usa a rede e é idempotente. Gerado por
  `python3 tools/figma_layout_generator.py --figma-plugin`; a spec fica
  embutida porque o Figma Desktop não lê o disco do gerador.
- **Mock do runtime do Figma (`tools/figma_plugin/mock_runtime.js`).**
  Executa o `code.js` sem abrir o Figma e reproduz as restrições que o
  Figma impõe — `characters = undefined` atira, `resize()` num texto sem
  conteúdo atira, `textAutoResize = 'HEIGHT'` sem largura atira. Sai com
  código 3 se algum texto ficar vazio.
- **Especificação por dicts, não posicional.** O encoding posicional obrigava
  a duplicar posições com placeholders e causou dois bugs silenciosos (um
  campo a cair na posição de outro). Com objectos, um campo novo não pode
  deslocar outro.

### Corrigido

- **O bloco `responsive.compact` exportava uma fração de altura das ondas que
  não era o contrato.** As ondas do Compact são a região *elástica* — o que
  sobra depois da barra, da sub-barra, da faixa de efeitos e do rodapé — por
  isso não têm fração: têm um piso (`minWavesHeightPx`). A fração que era
  exportada (medida no Nexus, 604/1200) dava 409px a 813 quando o layout
  real dá 468px: quem implementasse a partir dela não reproduzia os frames.
  As frações que realmente são usadas passaram a 12 casas decimais (6 casas
  podiam trocar 1px num arredondamento).

- **O plugin atirava `SyntaxError: expecting ';'` no Figma Desktop, na linha
  do `await figma.listAvailableFontsAsync()`.** A causa nao era sintaxe de
  JSON nem espacos em chaves: era `await` NO TOPO do ficheiro. O sandbox do
  Figma (QuickJS) corre o `code.js` como *script*, onde `await` nao e'
  palavra reservada — o parser le `const available = await` e tropeca no
  `figma` que se segue. O `node --check` passava porque o Node trata o
  ficheiro como modulo ES, onde `await` de topo e' valido. Todo o codigo
  passou a viver dentro de `async function main()`, e o mock do runtime
  passou a correr o ficheiro no MESMO modo script — e' ele que apanha esta
  classe de erro.
- **O rodape do Compact era desenhado em cima das waveforms.** O rect do
  filho da seccao `deckfooter` e' relativo (y=0) e o frame do deck e' filho
  do root: faltava somar o offset da seccao (r.y=610). Medido no mock:
  `deck1 y=0` em vez de `y=610`. O SVG de verificacao usava outra formula e
  nao apanhou — o que motivou a regra de os dois renderers avançarem juntos.
- **A coluna de FX transbordava para a faixa de efeitos a 1024x600.** O passo
  era fixo (50px por item): a 1452x813 os 9 itens cabiam nos 468px, mas a
  1024x600 a coluna tem 334px e os tres ultimos caiam fora, por cima do
  X-PAD. O passo passou a ser proporcional a altura da coluna.
- **Os grupos BEAT FX e COLOR FX sobrepunham-se a 1024x600.** A largura do
  botao tinha um piso de 52px: o grupo de 7 botoes acabava em x=376 e o
  seguinte comecava em 338 (`DELAY` batia em `SPACE`, medido no SVG). O piso
  foi removido e a largura encolhe com o ecra.
- **Os itens da barra de navegacao batiam nos modos de visualizacao a
  1024x600.** A largura era fixa (104px): os seis itens ocupavam 624px e o
  aglomerado da direita comeca em 392 (`MENU` batia em `DECKS`). Passou a ser
  o espaco LIVRE entre a marca e o aglomerado, com tecto de 104.
- **As linhas da tabela do browse colavam umas nas outras.** O pitch era
  `(h-96)/9 = 11,9px` para texto de 11px (62 sobreposicoes medidas). O numero
  de linhas passou a depender da altura, com pitch minimo de 18px.
- **O titulo longo do deck batia na tonalidade.** `On My Knees (MEDUN Remix)`
  transbordava a caixa e colidia com a key. Passa a ser truncado ao espaco
  livre, que e' o que o Figma acabaria por fazer.
- **O plugin atirava ao correr no Figma, por dois motivos de runtime.**
  O `DECK_TRACKS` passou a ter `remain` (formato Nexus, `04:55.334`) e o
  renderer do modo Full continuava a ler `meta.time` — o `undefined` chegava
  ao `characters` de um texto e o Figma atirava. E o item `GRID` da coluna de
  FX tem valor vazio, que o Figma recusa redimensionar. Ambos apanhados pelo
  mock do runtime, não por revisão de código.
- **Filhos de secção usavam coordenadas absolutas do canvas dentro de frames
  filhos.** A mini waveform dos decks desaparecia e a zona de browse aparecia
  vazia. Agora as coordenadas são relativas ao pai.
- **Os dois decks mostravam a mesma faixa no cabeçalho.** Cada um leva os
  seus metadados pelo spec.
- **O renderizador JS vive num ficheiro próprio**, em vez de uma string
  dentro do Python: um `"""` dentro do JS calava a string Python e o gerador
  emitia o ficheiro a meio. A sintaxe dos dois ficheiros é agora validada
  independentemente (Node para o JS, `ast` para o Python).

## [0.9.0] — 2026-12-12

### Corrigido

- **O servo de fase perseguia o ruído da rede de marcadores e reescrevia a
  razão sem parar.** Relato: «quando o sync é ligado o deck escravo fica
  ajustando a grade toda hora e não de forma completa no início». Os marcadores
  da grade vêm da rede Beat This a 50 fps — uma rede de 20 ms — e a posição
  audível é contínua, pelo que a fracção medida carrega um desvio de
  arredondamento que muda a cada batida. Com os dois decks **perfeitamente
  alinhados** (BPMs efectivos iguais, fase igual, zero erro real), o servo
  ficou activo em **655 de 1200 ticks** e chegou a reescrever a razão com
  factor 1,02 — medido por simulação. A banda morta era 1% de batida e o
  fantasma ocupava até **4,2%**: cada deck mede contra o seu próprio marcador,
  quantificado até meia rede, e a diferença de dois arredondamentos
  independentes chega a uma rede **inteira**. A banda passou a ser
  `phaseServoDeadband + ruído`, onde o ruído é `rede / período local` —
  passado pelo `MainComponent`, que é quem conhece os marcadores. A banda
  **excede** o fantasma em vez de o igualar (a igualdade vinha com o fio da
  navalha: 626 ticks ao lado do limite por arredondamento de vírgula flutuante)
  e o servo continua a **fechar um erro real** — provado por simulação de 90 s
  a 60 Hz, que converge e não oscila. Em segundos, a folga é uma rede (20 ms) —
  o limite físico do que estes marcadores permitem medir.

- **A grande waveform desenhava a grade em tempo de FICHEIRO, e com o sync
  ligado as duas grades nunca encaixavam.** O relato: «a partir do momento que
  ajustamos o BPM, a grade das duas faixas tem que bater, como dentes a
  encontrar-se». A informação já estava no modelo e no motor — o BPM efectivo,
  a taxa do motor, o sync e o seek de fase — mas o **desenho** não ouvia a
  taxa: `BigWaveformComponent` usava `pxPerSecond = largura / windowSeconds`
  sobre tempos de ficheiro. Com o pitch a zero as duas grades coincidiam por
  acidente; com pitch ≠ 0 (e portanto com o sync ligado) os marcadores do
  escravo ficavam a 60/BPM-nativo de distância, e as grades deslizavam uma
  contra a outra — medido no synth: ao fim de 30 s musicais, 46 px de
  desfasamento. Correção: a janela visível passa a ser musical e a taxa do
  motor multiplica a janela de ficheiro (`fileWindow = windowSeconds × taxa`),
  aplicada **ao mesmo tempo** à waveform e à grade, no mesmo eixo. Duas
  grades coincidem se e só se os BPMs efectivos coincidirem — que é
  exactamente o que o sync escreve; não há seek nem offset. A taxa usada é a
  **rampada** (`DeckPlayer::getPlaybackRateForDraw` → `getCurrentRate`), não a
  pedida: o mesmo critério que a latência, provado no teste por quebra
  deliberada. Com pitch a zero a expressão é a identidade — o comportamento
  sem sync não muda.

  O modelo é o do Mixxx (a taxa multiplica a escala de pixels, e a waveform e
  a grade partilham o eixo), aplicado a partir do conceito e não do código:
  três linhas de aritmética e uma condição, sem código copiado. A inspiração
  para o comportamento é o rekordbox — duas faixas no mesmo relógio. Ficou no
  levantamento `grade-tempo-efectivo.md` (workspace RE) que o modelo PPQ do
  rekordbox **não** é necessário para este comportamento: a grade do djdeck já
  basta.

- **A grade persistida continha batidas que não existiam no áudio.** O
  peak-picking da rede Beat This corre a 50 fps (um frame a cada 20 ms) e
  dispara duas vezes na mesma batida. O BPM safava — o `TempoEstimator`
  descarta os intervalos fora do núcleo — mas os **marcadores** iam para a
  grade tal qual. Medido na biblioteca real (read-only): **114 marcadores
  falsos numa faixa** (*It's My Life*, intervalos de 80 a 220 ms entre
  batidas reais) e um desvio acumulado de **32,7 s** no fim da faixa; em
  *Out Of Control* faltavam batidas (um intervalo de 8,6 s) e em
  *Charlie's Angels* três (1,2 s, 2,3 s e 6,4 s). Como o beat jump conta os
  marcadores e a fase do sync se mede entre marcadores adjacentes, o salto
  errava e a fase media lixo. Correção: `filterBeatTimes`
  (`Source/BeatTimesFilter.h`) filtra os marcadores com o **mesmo critério
  do estimador** — período do núcleo, tolerância `max(30 ms, 5%)` — antes de
  `mlToBeatGrid`. Um marcador a meio de uma batida conhecida cai; um
  **intervalo grande sobrevive** (faltaram batidas — silêncio, introdução,
  corte — e o marcador seguinte é real). Sem período válido, nada é
  afirmado e os marcadores passam tal qual. A versão do analisador subiu
  para **4**: as grades gravadas com a v3 contêm esse lixo e voltam a ser
  analisadas.

### Adicionado

- **Remover uma faixa de UMA playlist escolhida, a partir de qualquer vista.**
  O item "Remover da playlist" só existia quando a vista era uma playlist
  concreta: na vista "Biblioteca" — o estado inicial da app e aquele em que
  se passa a maior parte do tempo — o clique direito numa faixa não oferecia
  remoção, mesmo que ela estivesse em playlists. Fora de uma playlist o
  destino tem de ser escolhido, e só o banco sabe onde a faixa está: nova
  consulta `LibraryDatabase::loadPlaylistsForTrack` (as playlists que contêm
  a faixa, ordenadas por nome) e nova lógica pura `planPlaylistRemoval`
  (`Source/PlaylistRemovalMenu.h`) que decide entre item directo (dentro da
  playlist visível), submenu com as playlistas ou nada (faixa sem playlist).
  A UI usa a mesma técnica já conhecida do "Adicionar à playlist": submenu
  com IDs `2000+n`. A associação é `playlist_tracks(playlist_id, track_id)`
  — a mesma faixa em N playlists são N linhas e remover apaga só uma.
- **Mover uma playlist para outra pasta.** `movePlaylist` existia desde o
  schema v3 — declarado, implementado e testado — sem nenhuma chamada na UI:
  a única forma de pôr uma playlist numa pasta era criá-la lá dentro. Novo
  item "Mover para pasta…" no menu de contexto da playlist, com o plano puro
  `planPlaylistMove` (`Source/PlaylistMoveMenu.h`: a raiz e cada pasta,
  EXCEPTO a actual) e IDs `3000+n`. O nó da árvore passou a conhecer a pasta
  onde a playlist mora (`LibraryTreeModel::getFolderId`), preenchido em
  `rebuildPlaylistTree`.

### Corrigido

- **A análise escrevia por cima da tag do ficheiro.** O UPDATE final de
  `persistAnalysisResult` gravava o BPM detectado em `tagged_bpm` e o tom
  detectado em `tagged_key` — as colunas que existem para guardar o que veio
  do ficheiro. A coluna passava a ser circular: mostrava sempre o valor do
  nosso detector, e a biblioteca perdia a única referência independente que
  tinha. Corrigido: a análise deixa de escrever as duas colunas e mantém
  apenas `content_hash` (que descreve o ficheiro analisado, não um valor
  detectado). O resultado detectado continua em `analysis_results`, e
  `loadTracks` continua a dar-lhe prioridade sobre a tag quando existe —
  a UI não muda, o que muda é a tag deixar de ser destruída. Provado por
  `tests/test_analysis_tag_integrity.cpp`, que afirma as duas direcções: a
  tag preservada **e** a análise persistida.
- **`movePlaylist` aceitava um destino inexistente.** Um `-1` ou um id que
  não existe gravavam um `folder_id` órfão — a playlist saía da árvore sem
  ninguém a poder ver. Agora rejeita: `0` (a raiz) é o único valor especial
  e legítimo, qualquer outro tem de existir em `playlists_folders`.

## [0.8.1] — 2026-12-09

### Corrigido

- **O BPM do jog e do cabeçalho não era o BPM persistido da faixa.** O
  utilizador reportou a divergência na captura de 2026-12-09: «o BPM que
  aparece no jog não é o mesmo que está na tabela». Deck 1 (*Out Of Control*)
  mostrava **130,86** com a tabela em **131,95**; Deck 2 (*Charlie's Angels*)
  mostrava **145,20** com a tabela em **139,98**. O tom batia nos dois deck
  (5A e 9A) — e foi essa assimetria que denunciou a causa: o tom tem uma
  fonte, o BPM tinha duas. A tabela lê `analysis_results.bpm` (o valor
  detectado, priorizado sobre a tag pelo `LEFT JOIN` de `loadTracks`); o deck
  convergia para `active_grid.bpm`, porque `loadFileURL` chamava
  `applyBeatGrid` **depois** de publicar o BPM persistido, e
  `applyBeatGrid` sobrescrevia `player`/jog/cabeçalho com o BPM da grade. Com
  o pitch em 0,00% o jog mostrava o BPM da grade — um número que não existe
  em nenhuma coluna do banco — e o pitch passava a escalar *esse* número
  (145,20 × 1,10 = 159,72). MEDIDO em `%APPDATA%/djdeck/library.sqlite`
  (read-only), a divergência atinge **7 das 17 faixas** — todas com grade
  ativa `userEdited`: 145,20 vs 139,98 (#9), 130,86 vs 131,95 (#11),
  130,86 vs 128,98 (#1), 126,40 vs 122,99 (#6), 126,40 vs 127,01 (#10),
  126,40 vs 124,77 (#12) e 113,92 vs 114,94 (#17).
  A partir de agora o jog e o cabeçalho mostram o **BPM persistido da faixa**
  — o mesmo número da tabela — e só mudam enquanto o utilizador mexe no
  pitch, voltando ao nominal ao zerar. A grade continua a ser a fonte dos
  **marcadores** (beat jump e fase do sync), que é o que ela é: os dois
  consumidores ficam separados por desenho. `DeckComponent::activeBpm`, que
  era escrito e nunca lido, foi removido com o comentário que prometia um
  uso que o beat jump não faz.
- **O caminho tardio da análise contradizia-se a si mesmo.** O
  `MainComponent::addCompletionListener` punha o resultado novo
  (`applyLateBpm`) e a grade ativa em seguida (`applyLateGrid` →
  `applyBeatGrid`), e a grade desfazia o BPM: qualquer reanálise concluída
  com a faixa no deck voltava a mostrar o valor da grade. A ordem deixou de
  importar porque o caminho da grade já não escreve a exibição.

### Adicionado

- `tests/test_deck_bpm_display_source.cpp` — 4 casos / 16 asserções que fixam
  a separação das duas fontes: o caminho de carga (com a grade `userEdited` a
  145,1993 ao lado do BPM persistido 139,9828 da faixa 9), o pitch (que
  escala o persistido, e volta a ele), o caminho tardio
  (`applyLateBpm` + `applyLateGrid` na ordem em que o `MainComponent` os
  chama) e a faixa sem grade. **RED provado** contra o comportamento
  anterior: `player.getBpm()` dava 145,1993 em vez de 139,9828, e o pitch
  dava 159,71923 (= 145,1993 × 1,10) em vez de 153,9810. **Prova de que o
  teste não é vazio:** reintroduzindo as três escritas na `applyBeatGrid`,
  3 asserções voltam a falhar.

### Fica em aberto (não é deste fix)

- **A edição manual da grade mantém a tabela desatualizada.** `persistAndPublishGrid`
  grava só `beat_grids.active_grid`: se o utilizador mexer no BPM dentro do
  editor de grade (ou usar ×2/÷2), o jog mostra o novo valor e a tabela
  continua a mostrar o antigo. É uma decisão de desenho — `analysis_results`
  é o registo da **detecção** e a 0.7.15 grava a derivar dela — mas convém
  fechar: ou a edição da grade actualiza também o BPM persistido, ou o editor
  deixa de escrever a exibição.

### Verificação

- Suite Catch2: **350 casos / 226 488 asserções**, zero falhas, em Debug e em
  Release, com a faixa real e com `DJDECK_TEST_FORCE_SYNTHETIC=1`.
  (Baseline antes do fix: 346 casos / 226 472 asserções — as contagens novas
  são exactamente baseline + 4 casos e + 16 asserções.)
- Builds Debug e Release: **zero avisos, zero erros**.
- Configure com `-DDJDECK_ENABLE_TESTS=OFF` + build do app: exit 0, zero
  avisos.
- `git diff --check` limpo.

## [0.8.0] — 2026-12-09

O detector de tom deixou de estar deslocado, o *beat jump* passou a seguir a
grade, mexer no pitch deixou de arrastar a fase, e o sync ganhou um mecanismo
de recuperação que não depende de o utilizador mexer em nada.

### Adicionado

- **Watchdog de fase — um mecanismo de recuperação para o sync.** O servo de
  fase *afina*; o watchdog *salta*. Abaixo de um limiar afina-se por razão;
  acima, salta-se com um **único seek**. A divisão — afinar enquanto o desvio
  é pequeno, saltar quando é grande — é *inspirada no comportamento observado
  no rekordbox 6.6.8*; a implementação, os limiares e a aritmética são do
  djdeck, escritos de raiz. Até agora o seek de fase só disparava ao **ligar**
  o SYNC e ao **tornar-se** MASTER: depois de um salto do utilizador (arrastar
  o *position slider*) ou de um ajuste de pitch, a fase ficava a recuperar pelo
  servo, que fecha meia batida em ~12 s. O watchdog passa a correr no
  `timerCallback`, como mecanismo de recuperação normal e não só como evento
  de ligação.
- **O desvio de fase passa a medir-se em BATIDAS**, não em segundos — o mesmo
  desvio musical dá a mesma resposta a qualquer BPM. A banda morta do watchdog
  é de **um quarto de batida** (acima do alcance do servo, que já fecha 1 %
  de batida em ~0,24 s), e o salto é limitado a **meia batida** — o limite que
  se observa no rekordbox 6.6.8.
- **`BeatGrid::nearestBeatTo`** — a batida mais próxima de uma posição, com o
  deslocamento em batidas. É a primitiva do *beat jump* quantizado e do
  arredondamento do seek de fase (arredonda para a mais próxima, dá a volta a
  meia batida — como se observa no rekordbox 6.6.8).
- **`BeatGrid::jumpTarget`** — o alvo do *beat jump*: N batidas contadas nos
  **marcadores** da grade, caindo numa posição da grade (um salto inteiro num
  marcador, um meio a meio de dois).

### Corrigido

- **O CQT do detector de tom não era o CQT que o modelo foi treinado para
  receber.** O `openkeyscan3.onnx` foi exportado do upstream
  (`rekordcloud/openkeyscan-analyzer`), que treina sobre
  `librosa.cqt(sr=44100, hop_length=8820, n_bins=105, bins_per_octave=24,
  fmin=65)` com `log1p(abs(...))`. O C++ fazia outra coisa: uma janela de Hann
  de 131072 amostras, uma FFT por frame, e a magnitude **interpolada** na
  frequência central de cada bin — uma aproximação, não a transformada.
  Medido contra o `librosa.cqt` 1.0.1 numa faixa real: correlação dos espectros
  log de **0,278** e escala média **37x maior** (0,067 -> 2,496). O modelo
  recebia uma entrada fora da distribuição: a confiança caía de 5,39 para 2,19
  e o top-5 dos logits mudava.
  Agora é a transformada a sério: uma base de wavelets de comprimento
  **variável** (um por bin, norma L1, `N = 32768`), a projeção de cada frame
  sobre essa base e a escala `1/sqrt(len)` do upstream. A reconstrução foi
  verificada contra o `librosa` (correlação 0,99997 dos espectros log; no
  modelo, `max |logits|` 0,057 e o top-5 idêntico).
- **"Verificar novamente" nunca reexecutava o detector.** O `AnalysisService`
  consultava o cache **antes** de correr o pipeline e devolvia o resultado
  persistido, sem qualquer forma de forçar. Depois de o detector melhorar, o
  utilizador não conseguia reanalisar uma faixa já verificada: só um ficheiro
  novo, ou um bump de versão, escapavam ao cache. Agora o comando do menu
  ("Verificar novamente") passa `force`, e o cache é saltado.
- **A TAXA DE AMOSTRAGEM do detector de tom: uma faixa a 48 kHz saía com o tom
  deslocado em +1,47 semitons.** O `KeyAnalyzer` era inicializado a 44 100 Hz
  *fixo*, e o seu reamostrador — que só dispara quando a taxa declarada difere
  de 44 100 — nunca arrancava. O mono nativo era analisado como se fosse a
  44 100 Hz. O pipeline entregava a taxa do ficheiro ao observador sem que
  ninguém a usasse; agora o observador expõe a taxa nativa e o `KeyAnalyzer`
  reamostra com o estado contínuo (o resultado é igual ao de processar o
  ficheiro inteiro de uma vez).
- **A compactação do buffer de entrada destruía os dados — no frontend do Beat
  This e no detector de tom.** Ambos realocavam o buffer de amostras brutas
  para descartar o prefixo já consumido, com `AudioBuffer::setSize` e
  `keepExistingContent=false`: a realocação *não copia*, e o `memmove` anterior
  ficava destruído — o reamostrador passava a ler lixo a partir daí. No frontend
  do Beat This os frames de mel divergiam até **7,68** entre o mesmo sinal num
  bloco e a pedaços (o sintoma só aparecia quando o offset passava de 8192, e
  um teste de determinismo não o apanhava). Corrigido no `KeyAnalyzer` com
  `std::vector` (que não tem essa armadilha) e no `BeatThisFeatureExtractor` com
  `keepExistingContent=true`. Nos testes: o de continuidade do `KeyAnalyzer` e o
  de compactação do frontend, ambos alimentando o mesmo sinal de uma vez e aos
  pedaços.
- **O beat jump saltava `fração × 60/BPM` — o BPM nominal.** Numa grade
  dinâmica (os marcadores reais da faixa) o BPM nominal não diz onde estão as
  batidas, e o salto aterrava **entre** marcadores. Agora o salto segue a
  grade, como se observa no rekordbox 6.6.8.
- **O beat jump usava o *read head* em vez da posição audível, e não
  realinhava o motor de tempo.** O salto saía de um ponto adiantado pela
  latência do motor, e o motor ficava com o estado interno anterior ao seek.
  Agora usa `setAudiblePosition` — que compensa a latência e realinha o motor
  de tempo.
- **Mexer no pitch fazia a grade recuar 14,4 ms.** A latência do motor de
  tempo depende da taxa — `latencia(R) = inputLatency + R × outputLatency`
  (MEDIDO a 44100, split=true: inputLatency = 2646, outputLatency = 3969), e
  por isso a R = 1,16 ela é 635 samples maior do que a R = 1,00. Mas a
  posição audível desconta **a latência da taxa pedida**, que muda de
  repente: no instante em que o pitch mexia, o playhead recuava 635 samples
  (14,4 ms) **sem que o conteúdo se mexesse**. O motor não salta — a taxa é
  rampada em 20 ms —; o que saltava era a conta. E como a fase do sync se
  mede na posição reportada, o servo passava a perseguir um erro de
  14,4 ms: **2,9 % de batida** a 120 BPM, e um erro de *posição*, que a
  velocidade não fecha. Agora a latência que se desconta é a do motor **agora**
  (`TimeStretchAudioSource::getCurrentRate()`, a taxa a que a rampa vai
  buscando), e a posição audível e a fase dentro da grade ficam contínuas.
  O seek, pelo contrário, usa a latência da **taxa alvo** — porque o seek
  reposiciona o motor na taxa alvo, e é essa que vale a seguir.

### Notas

- **As faixas já analisadas voltam a ser analisadas.** O versionador do
  analisador subiu de 2 para 3: o CQT mudou, e o tom guardado passou a estar
  errado. A reanálise é automática e **substitui** o resultado guardado — não
  duplica a faixa na biblioteca.
- **O que é do rekordbox e o que é do djdeck.** O comportamento observado no
  rekordbox 6.6.8 serviu de referência para o desenho de três mecanismos: o
  watchdog de fase, o *beat jump* sobre a grade, e a correção da latência ao
  mexer no pitch. **Não houve cópia nem portagem de código** — o binário do
  rekordbox é proprietário, e o que dele foi usado foi a *observação do
  comportamento*, não o código. As implementações do djdeck são de raiz, com a
  aritmética, os limiares e a estrutura de dados do djdeck. Onde a diferença é
  de fundo — o watchdog do djdeck mede uma correção *relativa* entre dois
  *playheads* e por isso não quantiza o destino — está escrito na documentação
  do mecanismo.
- **O CQT é do `librosa` (MIT), não do rekordbox.** O modelo vem do upstream
  `rekordcloud/openkeyscan-analyzer`, que treina sobre `librosa.cqt`; a
  implementação em C++ segue o algoritmo publicado do `librosa`
  (ver `LICENSES.md`).

## [0.7.15] — 2026-12-07

O BPM, a grade e a fase do sync estavam errados **em conjunto**: com BPMs
nativos diferentes — e o pitch já acertado para o BPM efectivo coincidir — a
grade do escravo nunca batia com a do mestre. Esta release fecha os três ao
mesmo tempo, e acrescenta o servo que segura a fase depois de um seek.

### Corrigido

- **O BPM vinha do centro de uma casa do histograma.** Quantizado em passos de
  3,526% e depois "corrigido" para [70, 180], o valor trocava de oitava. Medido:
  Pump Up The Jam dava **126,403 BPM** em vez de **124,766** (1,3% de erro —
  ~2,8 s de deriva numa faixa de 4 minutos). O estimador novo (`TempoEstimator`)
  deriva o BPM dos **timestamps** dos beats (mediana → tolerância → núcleo →
  média), sem clamp de oitava: **124,766355 / 131,945463 / 127,022215** nas três
  faixas de referência.
- **A reanálise substituía a grade detectada por uma Linear.** Perdia os
  timestamps reais do modelo, fixava 4/4 sem evidência de métrica e anulava a
  fase. Agora a grade **Dynamic detectada fica activa**, a **editada à mão é
  preservada byte a byte**, e uma reanálise que não devolve grade mantém o par
  BPM/confiança anterior em vez de escrever um BPM novo ao lado de uma grade
  velha.
- **A fase do sync media-se pelo período do MESTRE.** A fracção de batida dos
  dois decks era calculada com uma só unidade, e com BPMs nativos diferentes
  (130,86 / 126,40) o escravo saía **16 ms** fora — com o erro a **crescer com
  a posição**, que é exactamente o sintoma "a grade ainda não bate". Agora cada
  deck mede a fase **na sua própria grade**, pelos marcadores que envolvem a
  posição (o beat anterior e o seguinte), com o **período local** — nunca o
  nominal e nunca o do outro deck.

### Adicionado

- **Servo de fase contínua** (`DeckSyncController::phaseServoFactor`). Depois de
  um seek — ou de um salto pedido pelo utilizador — o servo recupera a fase por
  **razão**, sem salto audível: banda morta de 1% de batida, ganho 0,7, passo
  máximo 2% e tecto 0,95–1,05 (os números do `calcSyncAdjustment` do Mixxx).
  O erro mede-se em **fração de batida** — limitado por construção a ±1/2
  batida — e não em posição absoluta: é isso que o faz convergir em vez de
  saturar e empurrar o BPM do escravo para longe do mestre, como happened na
  v0.7.11. Dentro da banda morta o factor volta a 1,0 — o escravo corre na razão
  limpa, sem desvio de tom residual.
- **Backfill da biblioteca.** À abertura do banco, as linhas existentes são
  recalculadas de forma **idempotente**: o BPM vem dos timestamps, as grades
  detectadas são promovidas a Dynamic e as manuais não são tocadas.

### Notas

- A fase continua a ser **alinhada** pelo seek único (o servo é o que a
  **segura**); os dois nunca mexem no mesmo erro ao mesmo tempo.
- Ao abrir a app com esta release, a **biblioteca é reescrita** (BPM e grades
  detectadas). As grades editadas à mão ficam como estão.
- A **oitava trocada** ainda é truncada em silêncio quando a razão pedida foge
  da faixa do motor: fica reportada como `octaveAdjusted` na spec do editor de faixa
  (§5.4), por fazer.

## [0.7.14] — 2026-12-05

O escravo do sync **derivava do mestre** sem que nada de pelo. Medido na
captura do utilizador: Deck 1 (mestre) a 130,86 BPM e Deck 2 (escravo) a
**130,60 com pitch −0,20%** — a conta fecha exactamente (130,60 ÷ 130,86 =
0,998), e 0,2% de erro de tempo são **0,119 s por minuto**, ou seja **1,06
batidas numa faixa de 4 minutos**. Era o "as grades não permaneceram
alinhadas".

### Corrigido

- **O slider de pitch do escravo ficava vivo.** O timer re-activava o slider
  de qualquer deck que estivesse desactivado, 30 vezes por segundo, sem
  perguntar quem era o dono: o sync desactivava o slider do escravo (o sync
  manda no tempo) e o timer re-activava-o logo a seguir. Um toque no slider
  mexia no trim, e o trim multiplicava a base do sync. Agora a regra é uma
  função pura (`DeckSyncController::pitchOwnedByUser`): o pitch é do utilizador
  em todo o deck que **não** é escravo de um sync.
- **A razão passa a ser re-derivada, não escrita uma vez.** A compensação do
  trim (que divide a razão pelo factor do trim) era uma *fotografia* do trim
  no momento da escrita; se o trim mudasse depois, o tempo efectivo fugia do
  mestre sem que o gatilho do sync — que só olhava para o par de BPMs — dés
  pelo. Agora `needsRatioUpdate` pede uma nova escrita quando o par de BPMs
  muda **ou** quando o BPM efectivo do escravo deixou de coincidir com o do
  mestre. É o que o Mixxx faz (`synccontrol.cpp:271`: o `rate_ratio` do
  seguidor é reposto sempre que o líder muda).
- **O pitch do jog era aplicado duas vezes.** O caminho antigo punha o trim
  (no slider) **e** a base (no jog): o pitch ficava `base × trim`, e um toque
  de +1% no jog tocava a +2,01% — com o sync ligado, destruía a razão que o
  sync tinha escrito e o deck ficava com o tempo errado enquanto o jog
  mostrava o valor antigo. O jog escreve agora só o trim.

### Testes

RED primeiro (com o código antigo, 4 asserções falham): a re-derivação da
razão, a propriedade do slider, e as duas do pitch do jog. A invariante nova
fica num teste: **com qualquer trim** (−16, −0,2, 0, +3,5, +16%), o tempo
efectivo do escravo é o do mestre.

Suite: 299 casos / 131 051 asserções, zero falhas.

### Notas

- **Fica em aberto:** o servo de fase contínuo do Mixxx (`calcSyncAdjustment`,
  `bpmcontrol.cpp:574`) — uma correcção limitada à *fração de batida*, com
  banda morta de 1% de batida e tecto de ±5%. No djdeck a fase alinha-se com
  um seek único e, com os BPMs iguais, o erro é constante (não cresce), por
  isso não é a causa do que se viu. Fica como o próximo passo para recuperar
  a fase sem um salto audível depois de um seek.

## [0.7.13] — 2026-12-04

Duas correcções, ambas a partir da **medição nas faixas reais**: a fase do SYNC
media-se pelo **primeiro pico** da grade, e a própria grade ganhou um snap ao
áudio.

### Corrigido

- **A fase do SYNC media-se pelo primeiro pico da grade, não pelo 0 do
  ficheiro.** Reportado pelo utilizador (Out Of Control como master, Pump Up
  The Jam como sync: "alinhei os beats e as grades não permaneceram
  alinhadas"). Medição nas 17 faixas da biblioteca, descodificando a grade e os
  picos persistidos: **só 1 das 17 tem a âncora em 0** — a âncora vai de 0,045 s
  a 4,5 s. Nas duas faixas do relato a diferença é **169 ms**, exactamente o que
  a fase errava. `alignPhaseToGrid` mede o erro na fase das **batidas**; com
  âncora desconhecida cai ao comportamento antigo.
- **O beat deixa de ser medido a partir do 0** — `beatGridAnchorSeconds` dá a
  âncora (o downbeat; senão o primeiro beat).

### Adicionado

- **Snap da grade ao envelope** (`snapGridToEnvelope`, canónica) — desloca a
  grade inteira pela **mediana** das diferenças entre cada batida e o pico/ataque
  mais próximo. Medido: a grade está **12,4 ms antes** dos picos (mediana sobre
  as 17 faixas; a gama foi −47 ms a +12 ms).
- **Botões `Ataque` e `Pico`** no editor de grade (o mesmo caminho do nudge e do
  ×2/÷2: o editor pede, o deck aplica e publica, o MainComponent dá o envelope
  do banco).
- **`buildEnvelopeFromPeaks`** — deriva o envelope de magnitude dos picos
  persistidos. Os picos **não são um envelope**: são os pares `int8 min/max` do
  formato "jatm" do `AudioThumbnail`.

### Notas

- **O snap alinha o sistemático, não o milímetro**: o envelope de nível 1024
  (samples_per_point = 1024) tem **23,2 ms por ponto** a 44,1 kHz. Para
  milissegundos seria preciso um nível mais fino (256 → 5,8 ms) ou o áudio; o
  ajuste fino continua a ser da mão (os botões ±1 ms).
- **Fica para depois:** o arrasto contínuo do grid na waveform. Na big waveform
  não dá (a faixa inteira, ~200 ms por px, e `setWindowSeconds` nunca é
  chamado) — pertence à mini waveform, que é a vista ampliada do deck.

### Gates

Suite 294 casos / 131 033 asserções, zero falhas, em Debug e em Release e com
`DJDECK_TEST_FORCE_SYNTHETIC=1`; suite duas vezes em Debug; zero avisos nos dois
builds; configure com testes OFF a sair com 0; `git diff --check` limpo.
## [0.7.12] — 2026-12-04

Correcção do **SYNC contínuo** entregue na v0.7.11. Reportado pelo utilizador:
"o sync está a recalcular em relação ao master toda a hora, quando deveria
apenas setar o mesmo número de BPM".

### Corrigido

- **O BPM do escravo já não foge do do mestre** (o sintoma: na captura do
  utilizador, o mestre a 128,48 e o escravo a 125,95 — 2% abaixo). Causa: a
  correcção de fase por **deriva** corrigia a *velocidade* com base num erro de
  *posição*, e uma diferença de posição nunca se fecha com velocidade. O erro
  era permanente: a latência do motor do escravo (key lock, ~150 ms) difere da
  do mestre (vinyl, ~13 ms) e aparece na diferença das posições audíveis. A
  correcção saturava nos seus ±2% e empurrava o BPM para baixo sem nunca
  alinhar — confirmado pela aritmética da captura: `128,48/126,40 = 1,01646`,
  `1,01646 − 0,02 = 0,99646`, e `126,40 × 0,99646 = 125,95`.
- **A razão deixa de ser reescrita a cada quadro.** Agora aplica-se por
  **evento**: só quando o par (BPM do mestre, BPM do escravo) muda — uma faixa
  nova em qualquer dos decks ou um trim do mestre. Enquanto nada muda, o motor
  fica quieto.

### Alterado

- **A fase alinha-se com um SEEK único**, no momento de ligar o SYNC, e só com
  os dois decks a tocar. `DeckSyncController::phaseAlignedPosition` dá a
  posição audível a que o escravo vai; `DeckPlayer::setAudiblePosition`
  compensa a latência do motor, pelo que o áudio começa exactamente onde a
  waveform aponta. O salto é no máximo meio beat. **Com o escravo parado** (o
  fluxo clássico de cuear o ponto de entrada) não há seek: o SYNC acerta o
  tempo e a fase alinha-se na mão, como no Serato.
- **Removida a correcção de fase por deriva** (`phaseCorrectionRatio`) e as
  suas constantes. Verde nos testes, zero chamadores de produção e matematicamente
  incapaz de cumprir o que prometia: era código morto por via de um erro de
  modelo, não por falta de ligação.

### Gates

Suite 286 casos / 131 015 asserções, zero falhas, em Debug e em Release e com
`DJDECK_TEST_FORCE_SYNTHETIC=1`; zero avisos nos dois builds; `git diff --check`
limpo. RED provado primeiro (a invariant "o BPM efectivo do escravo é o do
mestre" falhava antes da correcção).
## [0.7.11] — 2026-12-04

O **SYNC passa a ser contínuo** e o escravo entra **na fase** das batidas — e,
ao verificar o plano contra o código, descobriu-se que o botão SYNC ainda usava
o *one-shot* que a v0.7.8 dizia ter substituído.

### Adicionado

- **SYNC contínuo** — o `timerCallback()` (30 Hz) repete o que o clique faz: o
  escravo acompanha o mestre quando ele muda de faixa, sem novo clique. Antes, a
  razão era aplicada uma vez e o mestre mudar de BPM deixava o escravo para
  trás.
- **Alinhamento de fase por deriva** — `DeckSyncController::phaseCorrectionRatio`
  (puro, testado): fecha o desalinhamento somando à razão uma velocidade
  relativa, com **banda morta de 10 ms** e **saturação em ±2%**, em 8 batidas de
  aproximação. Escolhida a deriva em vez do salto (`setPosition`): o salto é a
  mesma classe de defeito de que o utilizador se queixou no key lock.
- **Um caminho só** — o botão SYNC passou a usar a máquina de estado do MASTER
  (`DeckMasterState::setSyncFollower`). O caminho antigo (`setPitchPercent`)
  truncava a ±16% **em silêncio** e deixava a faixa do escravo desafinada, sem
  key lock.
- **Prova do caminho botão → callback** — `DeckHeaderComponent::clickSyncButton()`
  e um caso que liga, desliga e vê distinguir os dois.

### Corrigido

- **A fase empurrava a razão para além do limite do motor** (2,0 + 0,02 =
  2,02) e o motor truncava em silêncio — o defeito que a v0.7.8 corrigiu,
  reaberto por esta feature. A razão total é limitada e o `clamped` reporta a
  truncatura **final**.
- **Tranco ao desligar o SYNC** — com o sync ligado, a base é escrita por ele e
  o trim multiplica-a; ao desligar, o tempo saltaria pelo factor do trim.
  `DeckPlayer::freezeAudibleSpeedIntoBase()` congela o tempo audível na base (o
  trim continua onde o utilizador o deixou).
- **O slider desactivado parecia vivo** — o `RekordboxLookAndFeel` diminuía os
  botões desactivados mas não o slider. Agora diminui também.

### Alterado

- **Com o SYNC ligado, o SYNC é quem manda no tempo** (decisão do utilizador,
  como no Serato/Rekordbox): o trim do escravo é compensado na base e o slider
  de pitch fica **desactivado** enquanto o sync está ligado, com a etiqueta a
  dizer porquê. O trim não é apagado — volta a valer quando o sync se desliga.

### Notas

- **Limitação conhecida:** a fase é alinhada pelas **posições**, o que
  pressupõe que ambas as grades começam em 0. Não há marcador de *downbeat*
  persistido, pelo que a entrega alinha "batida contra batida", não "compasso
  contra compasso".
- **Os números da fase não são medidos** — `phaseDeadbandSeconds` (10 ms),
  `phaseCatchUpBeats` (8) e `phaseMaxRatio` (±2%) são constantes nomeadas num
  único sítio, propostas como ponto de partida: a previsão é a fórmula (fechar
  `d` segundos a uma velocidade relativa `c` leva `d / c` segundos; meio beat a
  120 BPM fecha-se em ~12,5 s a 2%).
- **A fase só corre com os dois decks a tocar** — a deriva precisa de áudio a
  andar dos dois lados.

## [0.7.10] — 2026-12-04

A validação dos **caminhos Unicode** no Windows. O adaptador (`_wfopen`)
existia desde o início, mas nunca tinha sido exercitado por um teste — e um
adaptador que nunca corre pode estar errado na mão, no nome ou na codepage.

### Adicionado

- **Teste do caminho Unicode** (`tests/test_unicode_paths.cpp`) — uma faixa
  WAV real num directório e num ficheiro acentuados (e com caracteres fora do
  Latin-1: `Ç`, `ü`, `Á`, `日本`). Cobre a leitura, a reescrita das tags no
  mesmo caminho e a ida e volta pelo SQLite. O `TagLibReader` deixa de ser o
  único componente sem um teste sequer.
- **A guarda de UTF-8 varre também `tests/`** — antes só varria `Source/`.
  Um literal cru com acentos num teste nasce em mojibake (o MSVC lê na
  codepage do sistema): num valor esperado, fabrica um bug que não existe; num
  valor lido de um ficheiro, masca um bug que existe.

### Corrigido

- **Um nome de ficheiro temporário em mojibake** — `tests/test_hotfix.cpp`
  criava `djdeck_hotfix_a2_estéreo.wav`; em disco o ficheiro chamava-se
  `djdeck_hotfix_a2_estÃ©reo.wav`. Era inofensivo, mas era um bug real.
- **A guarda de UTF-8 não dizia o que apanhou** — o `INFO` ficava dentro do
  `for` e o seu escopo fechava antes do `CHECK`, de modo que a falha saía sem
  dizer *qual* ficheiro nem *qual* literal. O relatório passou a ser
  acumulado e mostrado, e a guarda passou a distinguir o *nome* de um caso de
  teste (legitimamente acentuado) de um *valor*.

### Notas

- A distinção nome/valor na guarda: o nome de um caso de teste vai para o
  relatório do Catch2, nunca para a tela da aplicação; o valor vai para o
  código.
- O `TagLib` escreve os mesmos caracteres duas vezes em WAV — uma no frame
  ID3v2 (UTF-8) e outra no chunk RIFF INFO. O `TagLibReader` lê pela tag, que
  é a fonte UTF-8; o mapa de propriedades fundido põe o chunk INFO (Latin-1)
  à frente, o que produz mojibake no álbum. **O `firstValue` do mapa fundido
  é o ponto a vigiar** se um dia o TagLib mudar a ordem.

## [0.7.9] — 2026-12-03

O **botão** do Key Lock e as correcções que o botão tornou necessárias: sem
ele, o motor de tempo só se podia activar por API e as duas direcções da
troca de motor davam um tranco audível.

### Adicionado

- **Botão do Key Lock** — um cadeado ao lado do slider de pitch, como no
  Serato: cinzento quando desligado, a cor de destaque quando ligado, sem
  moldura (o glifo *é* o botão). Clicar alterna o modo do deck.
  - `Source/KeyLockButton.{h,cpp}` — o glifo é desenhado à mão (o Figma não
    exporta SVG para o código): corpo preenchido + haste em arco
    **rectangular**. A haste é rectangular porque, medido, um arco circular
    a 10 px cabe em 2–3 px e lê-se como uma diagonal.
  - A geometria vem do Figma: nós `keyLock1`/`keyLock2` (12×12, no terço
    superior do fader) no `Source/layout.json`, com `tools/layout_codegen.py`
    a gerar o `LayoutConfig.hpp`.
  - O botão comanda o **modo** no player; o modo é a verdade de baixo. Um
    comando externo (o SYNC, que aplica em key lock) actualiza o botão sem
    o utilizador tocar nele.

### Corrigido

- **Tranco ao desligar o Key Lock** (reportado pelo utilizador). Medido: o
  salto entre samples era **0,1096** contra 0,0156 de regime — 7×.
  - Causa: o motor de tempo tem uma latência própria (~150 ms) — o que sai
    dele é o áudio que entrou há esse tempo. Ao trocar de motor, esse buffer
    é descartado e o outro motor lê do transporte na posição actual: o
    áudio salta 13–150 ms **para a frente**.
  - Correção: ao comutar, o transporte anda exactamente o que a latência do
    motor mudou. Medido depois: **0,0078** (metade do regime) e posição
    audível **idêntica**.
- **Tranco ao ligar o Key Lock** (reportado pelo utilizador). Medido com um
  impulso: o impulso saía numa posição do transporte **diferente** conforme
  o motor já estava quente ou ainda a aquecer.
  - Causa: ao arrancar, o motor consome da fonte o **pré-roll** (o
    `outputSeek` = `inputLatency + taxa × outputLatency` — a *mesma*
    expressão da latência). Esse consumo avança o transporte sem o conteúdo
    avançar. Como o pré-roll é a mesma quantia que a latência que o motor
    acrescenta, os dois **cancelam** — e a correcção anterior somava essa
    quantia duas vezes.
  - Correção: o shift desconta o pré-roll. Medido depois: deslocamento
    **0,000 s** — o impulso sai na mesma posição do transporte, com o motor
    quente ou a frio.
- **A latência do motor era convertida pela taxa errada.** Os samples do
  motor (`inputLatency`/`outputLatency`) são do **dispositivo** (o motor é
  configurado a taxa do dispositivo) — o código convertia-os pela taxa do
  **ficheiro**. Só coincidem quando são iguais (44100).
  - Medido com um impulso, dispositivo a 48000 e faixa a 44100: a latência
    real é **150,0 ms** — a mesma a 44100 e a 48000 (o STFT é temporal) — e
    **166,0 ms** a 48000 com razão 1,16. A app declarava 163,4 ms: **13,4 ms
    de mentira no playhead**, em silêncio.
  - RED provado: com a conversão antiga, o teste falha
    (`0,1633958333 == Approx(0,1500208333)`).
- **O playhead recuava ~150 ms durante um frame** ao ligar o Key Lock (a
  fórmula da posição audível já subtraía a latência antes do motor
  arrancar). O wrapper passa a publicar o **pré-roll pendente** e a posição
  audível desconta-o até o motor arrancar.

### Verificação

- Suite Catch2: **273 casos / 130.878 asserções**, zero falhas, zero SKIPs,
  em Debug e Release, com faixa real e com
  `DJDECK_TEST_FORCE_SYNTHETIC=1`.
- Builds Debug e Release: **zero avisos, zero erros**.
- Configure com `-DDJDECK_ENABLE_TESTS=OFF`: exit 0, zero avisos.
- `git diff --check` limpo.

### Notas de implementação (o que a medição ensinou)

- **A sonda do impulso, não a rampa.** Com uma rampa (o valor do sample =
  a posição no ficheiro) a medição dava "81 ms de deslocamento" — mas é
  inválida: o phase-vocoder embaralha a fase de uma serra, e a posição
  implícita que dela se lê é lixo. O teste da rampa foi **removido** em vez
  de afrouxado, e substituído pelo do impulso.
- **O salto entre samples não apanha um buraco de silêncio** (silêncio →
  silêncio dá um salto de zero). A suite mede também o **nível por bloco**.
- **A latência do motor é uma constante no tempo** (150 ms a 44100 e a
  48000), não um número de samples: o STFT é temporal.

---

## [0.7.8] — 2026-12-03

Primeira release da série de **Key Lock / Master Tempo** — o primeiro
incremento de funcionalidade (não correcção) do §7 da auditoria.
Especificação: `docs/superpowers/specs/2026-12-02-key-lock-sync-design.md`.
Plano: `.hermes/plans/2026-12-02_112950-key-lock-sync.md`.

### Adicionado

- **Motor de time-stretch** (`Source/TimeStretchAudioSource.{h,cpp}`): uma
  `juce::AudioSource` que altera o tempo **sem alterar o pitch**, sobre o
  Signalsmith Stretch 1.4.0 (MIT, header-only, obtido por `FetchContent`
  com tag versionada; aviso em `third_party/signalsmith/LICENSE.txt`, índice
  em `LICENSES.md`).
- **Modo Key Lock no `DeckPlayer`**: `SpeedMode { vinyl, keyLock }`. Os dois
  motores são fontes *paralelas* do mesmo transporte e apenas uma corre por
  bloco — o sinal nunca passa por dois estágios de velocidade.
- **`DeckSyncController`** (`Source/DeckSyncController.{h,cpp}`): matemática
  pura de BPM Match e alinhamento de fase, sem áudio, sem GUI e sem JUCE.
- **`getEffectiveBpm()` no `DeckPlayer`** — o BPM efectivo passa a ter uma
  fonte de verdade única no produto.

### Alterado

- **O SYNC funciona de verdade.** Passa a comandar a razão no *player*
  (através de `DeckComponent::applySpeedRatio`) em modo Key Lock, em vez de
  passar pelo slider de pitch, que truncava a ±16% em silêncio — o achado
  §6.3 da auditoria. A razão fora da faixa do slider, ou o truncamento aos
  limites do motor, passam a ser registados no log em vez de falharem em
  silêncio.
- **O slider de pitch é agora um trim relativo** à razão base (1,0, ou a que
  o sync escreveu). Antes era a velocidade absoluta: um toque no slider
  cancelava o sync sem querer.
- **O BPM efectivo no jog wheel** passa a ser escrito pelo player, não
  calculado a partir do valor do slider.
- `getEngineLatencySeconds()` soma a latência do motor de tempo (que
  **depende da taxa**) ao lead do transporte; um seek realinha o motor.

### Verificação

- Suite Catch2: **263 casos / 130.798 asserções**, zero falhas, zero SKIPs,
  em Debug e Release, com faixa real e com
  `DJDECK_TEST_FORCE_SYNTHETIC=1`; executada duas vezes seguidas
  (idempotência).
- Builds Debug e Release: **zero avisos, zero erros**.
- Configure com `-DDJDECK_ENABLE_TESTS=OFF`: exit 0, zero avisos.
- `git diff --check` limpo.
- Pitch intacto **medido**: 440 Hz na saída a 1,16× e a 0,86× (contagem de
  passagens por zero); taxa média exacta a 1,16 ± 0,2%; latência medida por
  impulso compatível com a fórmula `inputLatency + taxa × outputLatency`.

### Notas de implementação (o que a execução ensinou)

- **O motor precisa de um `outputSeek` inicial.** Sem ele o pitch saía a 23 Hz
  em vez de 440 — descoberto por probe contra o motor directo. O `outputSeek`
  alinha o motor com a posição da fonte *e* é o que lhe permite inferir a taxa.
- **A FIFO tem de aguentar o pré-roll do `outputSeek`** (~7250 samples a
  1,16×). Com a dimensão original, o preenchimento nunca progredia e a suite
  **ficou travada** num laço infinito.
- **A FIFO é linear, não circular**: o motor lê `inputSamples` samples a
  partir de um único ponteiro por canal.
- **Sem alocação no callback de áudio**: buffers e vectores de ponteiros
  pré-alocados em `prepareToPlay()`; a entrada é puxida em blocos fixos.
- O modo Key Lock fica **activo apenas por API** nesta release: não há nó no
  Figma para um botão, e a regra do projecto é não inventar geometria.

---

## [0.7.7] — 2026-12-02

Sétimo bloco: fecha os dois últimos itens da dívida da auditoria de
2026-11-30 (M15 e o §6.3 do `detectAsync`), com um achado novo pelo caminho.

### Corrigido

- **D5 — a deteção de BPM no deck: código morto e documentação contraditória.**
  O produto tinha **duas verdades escritas** sobre a mesma coisa:
  - o `CHANGELOG` prometia "disparando a detecção ao carregar uma faixa sem
    BPM conhecido";
  - o comentário da `Task 9` em `loadFileURL` dizia o contrário — "o deck NAO
    deteta BPM ao carregar … uma faixa sem BPM conhecido fica a `--.--` até a
    análise explícita";
  - e o `ROADMAP` (Task 9) só prometia *restaurar* o BPM persistido.

  A verdade é a segunda: a análise pesada corre no `AnalysisService` (worker
  thread, callback na message thread) e o deck apenas consome o resultado do
  banco ou da tag. Os dois caminhos de "detetar ao carregar" —
  `BpmDetector::detectAsync()` e `DeckPlayer::detectBpm()` (com o seu
  `DeckBpmDetectionJob` e o `bpmPool`) — **não tinham um único call-site**:
  eram resíduo de uma funcionalidade abandonada, e o plano de 2026-11-21 já
  mandava removê-los ("é órfão. Removê-lo é limpeza, não correção de bug
  ativo"). Foram removidos, e com eles o comentário contraditório de
  `DeckComponent::loadFile`.
- **M15 (final) — a camada de integração não era testável.** Faltavam **10
  `.cpp`** do produto fora do target de testes, com o argumento "dependem de
  toda a árvore GUI". O argumento era falso: tudo o que eles usam já estava
  ligado ao target. Entraram os 9 componentes (`DeckComponent`,
  `MixerComponent`, `LibraryComponent`, `GlobalHeaderComponent`,
  `BigWaveformsComponent`, `HotCuePadsComponent`, `BeatJumpComponent`,
  `MainComponent`, `RekordboxLookAndFeel`). `Main.cpp` fica fora de propósito
  — define `main()`, que colidiria com o do Catch2. Agora **todos os 41
  `.cpp` do produto** compilam no target de testes.
- **D6 — achado novo: o `BpmDetector::detectAsync` da v0.7.6 já vinha com a
  promessa errada.** A v0.7.6 corrigiu a thread da estimativa (ela corria na
  message thread, dentro de um `callAsync`) e deixou o wrapper no lugar. Só
  agora, resolvendo o "sem chamadores" do §6.3, se viu que a promessa do
  `CHANGELOG` ("disparando a detecção ao carregar") **nunca foi cumprida** — o
  comentário do `Task 9` que a contrariava é mais antigo e a decisão não foi
  registada em nenhum documento. A resolução honesta foi alinhar o código à
  decisão documentada no `ROADMAP` e remover o resto — não reescrever a
  história, mas deixar o `CHANGELOG` correcto.

### Adicionado

- `tests/test_deck_bpm_policy.cpp` — 2 casos que fixam a decisão da D5 como
  comportamento observável, usando a camada de integração que o M15 acabou de
  trazer para o target:
  - carregar uma faixa com BPM **desconhecido** não produz BPM (não há
    análise no caminho de carga);
  - carregar uma faixa com BPM **conhecido** usa esse valor — para a guarda
    anterior não passar porque o caminho de carga deixou de funcionar.
  - Porque sem `SECTION`s: um `static ThreadPool` reintroduzido vaza de uma
    section para a outra e a falha que aparece primeiro é a da fuga. **Medido**:
    a primeira versão usava sections e só falhou na segunda.
  - Validado por RED: reintroduzindo temporariamente a análise no caminho de
    carga, o teste falha com `127.9902779154 == 0.0`.

### Verificação

- Suite Catch2: **233 casos / 130.708 asserções**, zero falhas, zero SKIPs,
  em Debug e Release, com faixa real e com `DJDECK_TEST_FORCE_SYNTHETIC=1`;
  executada duas vezes seguidas para confirmar a idempotência.
- Builds Debug e Release: **zero avisos, zero erros**.
- Configure com `-DDJDECK_ENABLE_TESTS=OFF`: exit 0, zero avisos.
- `git diff --check` limpo.
- Prova de que a remoção foi completa: `grep` de `detectAsync`,
  `detectBpm`, `setBpmDetectedHandler`, `onBpmDetected` e
  `BpmDetectionJob` em `Source/` e `tests/` só encontra os comentários D5.

---

## [0.7.6] — 2026-12-01

Sexto bloco de hotfixes da auditoria de 2026-11-30: dívida técnica do
§6.3 — a medição do VU, o `detectAsync` que bloqueava a interface e os
avisos de compilação pré-existentes.

### Corrigido

- **D1 — o VU media pico mas o código e a documentação diziam RMS.**
  `juce::AudioBuffer::getMagnitude()` devolve o valor absoluto **máximo**
  do trecho (`findMinMax`), não a raiz da média quadrática — confirmado na
  fonte do JUCE 9 (`juce_AudioSampleBuffer.h:1092`). O comentário do
  `DeckPlayer`, o do header e a secção 5.7 do guia de layout afirmavam
  "RMS". **A medição está certa** (o LED de clip assume pico:
  `incoming > -0.1f` só dispara com pico), pelo que a correção foi alinhar
  a descrição com o comportamento, e fixar a semântica com testes.
- **D2 — `BpmDetector::detectAsync()` bloqueava a interface.** A
  estimativa corria dentro de um `MessageManager::callAsync`, ou seja, **na
  message thread** — a FFT travava a UI apesar do nome "async". A correção
  usa o mesmo padrão já existente no `DeckPlayer::detectBpm`: um
  `ThreadPoolJob` faz a estimativa em thread de fundo e só o callback
  volta para a message thread.
- **D4 — o teste de SHA-256 falhava a partir da segunda execução.**
  Encontrado durante este bloco: o helper `writeBytes` dos testes usava
  `juce::File::createOutputStream()`, que **não trunca** — o
  `juce::FileOutputStream` abre com `OPEN_ALWAYS` e posiciona a escrita no
  **fim** do ficheiro (`juce_Files_windows.cpp:429`). Encontrando o ficheiro
  de uma execução anterior, a escrita anexava no fim, a posição final não
  batia com o número de bytes e o `REQUIRE` abortava **sem apagar o
  ficheiro** — que crescia 50.000 bytes por execução e fazia o teste falhar
  cada vez mais. O helper apaga agora o ficheiro antes de escrever.
  (Bug pré-existente, revelado pela execução — não foi introduzido por este bloco.)
- **D3 — os 19 avisos de compilação pré-existentes.** Zero avisos agora
  no build Debug **e** Release. Cada aviso foi corrigido pela sua causa
  real, não silenciado:
  - 10 × C4267 (`size_t` → `int`): `juce::Array<T>::operator[]` aceita
    `int`; os loops usavam `size_t` com casts. Passaram a usar `int`.
  - 2 × C4127 (condição constante): as guardas `if (hopStep <= 0) break;`
    eram código morto — o salto é `windowSize × (1 − overlap)` com
    `overlap = 0,5`, logo sempre positivo. Substituídas por `jassert`.
  - 3 × C4189 (locais não usadas): `f1` (interpolação triangular), `q`
    (constante do CQT, agora documentada como tal) e `binWidth`.
  - C4457: `numSamples` local escondia um parâmetro — renomeado.
  - C4100: o parâmetro `replace` de `insert()` era **ignorado** — o
    contrato do TagLib é *substituir* `replace` bytes, e o código
    escrevia por cima deles. **Bug real**, corrigido.
  - C4996 (`_wfopen` deprecado no MSVC): passou a `_wfopen_s`, a variante
    recomendada, com a mesma semântica.
  - C4189 em `ort_bridge.c`: local `api` não usada numa das funções.

### Adicionado

- `tests/test_level_semantics.cpp` (D1) — 3 casos que fixam a semântica de
  pico: uma senoide de amplitude 0,5 publica −6,02 dB (pico) e não
  −9,03 dB (RMS); a escala acompanha a amplitude; o silêncio publica o piso.
- `tests/test_bpm_async.cpp` (D2) — 2 casos com um `AudioFormatReader` de
  teste que **regista em que thread** foi lido: a estimativa não pode
  correr na message thread, e o callback tem de correr nela.

### Verificação

- Suite Catch2: **233 casos / 130.713 asserções**, zero falhas, zero SKIPs,
  em Debug e Release — com a faixa real e com
  `DJDECK_TEST_FORCE_SYNTHETIC=1`. Executada duas vezes seguidas para
  confirmar a idempotência (D4).
- Build Debug e Release: **zero avisos, zero erros** (os 19 avisos
  pré-existentes do §6.3 estão eliminados).
- Configure com `-DDJDECK_ENABLE_TESTS=OFF`: exit 0.
- `git diff --check` limpo.

---

## [0.7.5] — 2026-12-01

Quinto bloco de hotfixes da auditoria de 2026-11-30: higiene do build
(target de testes e codegen) e reprodutibilidade do toolchain Python.

### Corrigido

- **M14 — os testes podiam compilar contra um header obsoleto.**
  `djdeck_layout_codegen()` era chamada ao lado de `juce_add_gui_app`, quando
  `djdeck_tests` ainda não existia — o `if (TARGET djdeck_tests)` em
  `cmake/LayoutCodegen.cmake` avaliava falso e a dependência pretendida pelo
  comentário nunca era criada. RED provado: tocar em `Source/layout.json` e
  compilar apenas `djdeck_tests` **não regenerava** o `LayoutConfig.hpp`.
  A chamada passou para o fim do bloco de testes.
- **M17 — um teste novo nunca entrava na suíte.** Os 22 ficheiros de teste
  eram listados à mão, enquanto os fontes do produto usam glob: um
  `tests/test_*.cpp` novo no repositório simplesmente não era compilado, sem
  aviso. RED provado: ficheiro novo não aparecia em `--list-tests`. Passa a
  haver glob com `CONFIGURE_DEPENDS` (`main.cpp` entra explicitamente porque
  não segue a convenção `test_*.cpp` — é o ponto de entrada, e é por isso que
  o target usa `Catch2::Catch2` sem main).
- **H2 — toolchain Python sem pins e manifestos que mentiam.** Não havia
  `requirements.txt`/lock versionado; `export_keynet_onnx.py` exige
  `torch 2.15.0+cpu` mas gravava `torch 2.8.0` no manifesto (literal
  hardcoded) e o próprio docstring do exportador dizia `2.8.0`. Agora:
  - `tools/requirements-keynet.txt` e `tools/requirements-beat_this.txt`
    versionam os pins — a mesma lista de `REQUIRED_VERSIONS`;
  - os dois exportadores gravam as versões do **ambiente** que exportou o
    artefacto (`torch.__version__` etc.), nunca literais escritos à mão;
  - `check_versions()` passa a comparar sem a tag local PEP 440
    (`2.15.0+cpu` vs `2.15.0`) — a exigência de igualdade literal rejeitaria
    o ambiente correto, porque o `producer_version` do ONNX grava a versão
    sem a tag;
  - os manifestos em disco ficaram alinhados com a **verdade de campo** dos
    artefactos: `models/openkeyscan3.onnx` tem `producer_version = 2.15.0`
    (o manifesto dizia 2.8.0) e `models/beat_this_small0.onnx` tem
    `producer_version = 2.8.0`; ambos ganham o `numpy`;
  - **`tools/verify_toolchain_contract.py`** (gate novo) exige que as três
    coisas coincidam: `REQUIRED_VERSIONS` do exportador, versões gravadas no
    manifesto e pins. RED provado: 14 violações. GREEN: zero.
- **H1 — docstring que prometia um gate inexistente.**
  `tools/verify_keynet_parity.py` anunciava "C major → 8B" e "A minor → 8A",
  mas o código diz — corretamente — que o gate é paridade de implementação
  (PT == ONNX), não rótulo absoluto: um acorde sintético de senóides puras
  não ativa necessariamente a classe "certa". O docstring passou a
  descrever o gate que o script realmente executa.

### Verificação

- Suite Catch2: **228 casos / 130.693 asserções**, zero falhas, zero SKIPs,
  em Debug e Release — com a faixa real e com
  `DJDECK_TEST_FORCE_SYNTHETIC=1`.
- Gate do toolchain: `python tools/verify_toolchain_contract.py` → exit 0.
- Configure com `-DDJDECK_ENABLE_TESTS=OFF`: exit 0.
- `git diff --check` limpo.
- Os RED de M14/M17/H2 foram todos provados por execução no estado anterior
  ao fix, e cada GREEN re-executado no mesmo turno.

### Avisos de compilação PRE-EXISTENTES (não introduzidos por esta release)

O build continua com avisos antigos, **todos em ficheiros que este bloco não
toca** — medido por comparação com o baseline (`git stash` das mudanças +
recompilação):

| Ficheiro | Avisos | Onde |
|---|---|---|
| `Source/BeatThisDetector.cpp` | 10 × C4267 | `size_t` → `int` em parâmetros |
| `Source/KeyAnalyzer.cpp` | 2 × C4127, 2 × C4189 | condicional constante; locais não usadas (`q`, `binWidth`) |
| `Source/BeatThisFeatureExtractor.cpp` | C4100, C4189, C4457 | parâmetro/local não usados, shadowing |
| `Source/TagLibFileStream.cpp` | C4100, C4996 | parâmetro não usado; `_wfopen` "unsafe" (usado de propósito) |
| `Source/ort_bridge.c` | C4189 | local `api` não usada |

A contagem difere entre Debug (19) e Release (20) porque cada configuração
recompila as mesmas unidades mas o C4996 do `_wfopen` só aparece no Release.
**Nenhum aviso vem de ficheiro alterado nesta release.** A limpeza fica para
um bloco de dívida técnica explícito — não foi arrastada para cá, porque o
escopo deste bloco é higiene de build e reprodutibilidade.

---

## [0.7.4] — 2026-12-01

Quarto bloco de hotfixes da auditoria de 2026-11-30: falha de banco
avisada, análise sem grade persistida e documentação alinhada ao build.

### Corrigido

- **M4 — o banco da biblioteca falhava em silêncio.** A falha de abertura da
  conexão da GUI ia apenas para o log: a aplicação seguia com a base fechada,
  a biblioteca aparecia vazia e nada era persistido — e o utilizador não tinha
  como saber. Agora o `MainComponent` publica um aviso na fila de mensagens
  (com a causa técnica e a consequência: biblioteca vazia, nada gravado).
  A regra do que dizer ficou isolada em `LibraryOpenReport`, testada sem GUI.
- **M7 — a análise sem grade não era persistida.** O relatório da auditoria
  descrevia "grades vazias persistidas"; a realidade medida era mais grave:
  `juce::MemoryBlock` vazio tem `getData() == nullptr`, e `sqlite3_bind_blob`
  com ponteiro NULL liga **SQL NULL**. Como `detected_grid`/`active_grid` são
  `BLOB NOT NULL`, o STEP falhava com `SQLITE_CONSTRAINT` e a transação
  **inteira** era desfeita — no fallback DSP (faixa sem beats) a análise
  completa (BPM, tonalidade e picos de waveform) nunca chegava ao banco.
  Agora uma análise sem grade detectada não escreve nada em `beat_grids`: o
  registo da análise e a waveform são persistidos e a linha de grades
  existente fica intacta.
- **M9 — exceções engolidas sem registo.** Os dois `catch (...)` do
  `PlaylistComponent` (construtor e `loadLibrary`) limpavam a biblioteca em
  silêncio: o sintoma (biblioteca vazia) aparecia muito depois da causa, sem
  deixar rasto. Ambos passam a registar no log.
- **M10 — o README prometia plataformas que o build rejeita.** Dizia
  "Windows, macOS ou Linux" e ensinava a compilar no Linux/macOS (com
  `apt install libasound2-dev` etc.), mas o `CMakeLists.txt` aborta com
  `FATAL_ERROR` fora de Windows x64/MSVC. Os requisitos passam a declarar o
  que é verdade (CMake ≥ 3.25, MSVC, x64, Windows apenas) e as instruções
  inválidas foram substituídas por uma nota explicando a limitação.

### Adicionado

- `tests/test_library_open_report.cpp` (M4) — 6 casos do relatório de
  abertura, incluindo falha sem descrição de erro (texto genérico, sem
  placeholder).
- Dois casos `[hotfix][M7]` em `tests/test_hotfix.cpp`: a análise sem grade
  persiste e não deixa linha indecodificável; a reanálise preserva a linha
  de grades existente.
- `Source/LibraryOpenReport.{h,cpp}` — regra do aviso de banco indisponível.

### Verificação

- Suite Catch2: **228 casos / 130.693 asserções**, zero falhas, zero SKIPs,
  em Debug e Release — com a faixa real e com
  `DJDECK_TEST_FORCE_SYNTHETIC=1`.
- Build Debug e Release: **0 warnings, 0 erros**.
- Configure com `-DDJDECK_ENABLE_TESTS=OFF`: exit 0.
- `git diff --check` limpo.
- A causa raiz de M7 foi provada por probe executado (bind de blobo vazio →
  `stepRaw()` = 19 = `SQLITE_CONSTRAINT`, transação revertida) e o probe foi
  removido antes do commit.

---

## [0.7.3] — 2026-11-30

Terceiro bloco de hotfixes da auditoria de 2026-11-30: dados da playlist,
botões MASTER/CUE, integridade das tags e thread-safety do ganho.

### Corrigido

- **M1 — botão MASTER.** `onMasterToggled` era disparado pelo cabeçalho do deck
  e **ninguém** recebia o callback: o botão não fazia nada. Agora o MASTER define
  quem é o master (regra isolada em `DeckMasterState`, testada sem GUI) e o
  escravo passa a seguir o tempo do master.
- **M2 — botão CUE.** O botão CUE do canal do mixer não tinha listener: o clique
  não chegava ao deck. O estado de PFL vai para o `DeckPlayer` e é refletido
  na UI (`setCueActive` também propaga ao deck).
- **M3 — base de dados.** O `AnalysisService` ignorava a falha de abertura do
  banco e aceitava jobs que falhavam em silêncio. Agora recusa as submissões.
- **M5 — resultado da análise na biblioteca.** `loadTracks` lia só a tag do
  ficheiro: depois de reabrir a aplicação o BPM e a tonalidade analisados
  sumiam. Passa a ler `analysis_results` (LEFT JOIN). Como o valor em memória
  passou a ser o analisado, as colunas `tagged_bpm`/`tagged_key` deixaram de ser
  reescritas — a tag do ficheiro não é corrompida ao gravar a biblioteca.
- **M6 — faixa importada invisível.** Os caminhos de importação acrescentavam a
  faixa a `songs` mas só chamavam `updateContent()`, sem reconstruir o mapa
  "linha visível → índice": a faixa não aparecia na tabela.
- **M8 — ordenação.** `sortOrderChanged` ignorava a coluna e a direção: clicar
  num cabeçalho não ordenava nada. A ordenação passa a ser aplicada às linhas
  visíveis (a ordem persistida da playlist não é destruída).
- **M11 — warnings.** Eliminados os C4458 (`DeckComponent.h`, `KeyModelSession.cpp`)
  e os C4244 (`CamelotKeyComponent.cpp`, `DeckPlayer.cpp`) do build Release.
- **M13 — corrida no ganho.** O ganho era escrito no transporte a partir da
  thread da GUI enquanto a thread de áudio o lia sem lock. Passa a ser
  publicado num atómico e aplicado na thread de áudio.
- **M15 (parcial) — testabilidade.** `PlaylistComponent`, `ChannelStripComponent`,
  `KnobComponent`, `VUMeterComponent` e `TagLibReader` passam a ser compilados no
  target de testes.

### Adicionado

- `tests/test_playlist_component.cpp` (M6/M8), `tests/test_channel_strip.cpp` (M2),
  `tests/test_deck_master_state.cpp` (M1) e novos casos em `tests/test_hotfix.cpp`
  (M3/M5/M13).
- `Source/DeckMasterState.{h,cpp}` — regra master/escravo isolada da GUI.

### Verificação

- Suite Catch2: **220 casos / 130.646 asserções**, zero falhas, zero SKIPs, em Debug
  e Release — tanto com a faixa real presente quanto com
  `DJDECK_TEST_FORCE_SYNTHETIC=1`.
- Build Debug e Release: **0 warnings, 0 erros** (os C4458/C4244/C4390/C4189/C4834/C4702
  que ainda existiam foram eliminados).
- Configure com `-DDJDECK_ENABLE_TESTS=OFF`: exit 0.
- `git diff --check` limpo.

---

## [0.7.2] — 2026-11-30

Segundo bloco de hotfixes da auditoria de 2026-11-30.

### Corrigido

- **A4 — cancelamento da análise.** `AnalysisService::runJobFor()` copiava a flag de
  cancelamento uma única vez; `cancel()` escrevia no `atomic` original, que o pipeline
  nunca mais lia. A flag agora é passada **por referência** e lida a cada bloco.
  `cancel()` também deixou de criar entradas vazias para `trackId` nunca submetido.
- **A5 — cache de análise.** `hasReusableAnalysis()` passou a ser consultada antes de
  decodificar qualquer arquivo; uma análise válida devolve o resultado persistido.
  A chave agora inclui o **SHA-256 dos bytes** e o `model_id` — antes, alterar o arquivo
  mantendo tamanho e mtime reaproveitava um resultado obsoleto. O hash é calculado uma
  única vez por job.
- **M12 — ganho inicial do crossfader.** `CrossfaderComponent::setGainsCallback()`
  publica imediatamente os ganhos correntes (0,707/0,707 no centro), e o
  `MixerComponent` passou a usá-lo. Antes os decks começavam em 1,0/1,0.
- **M16 — testes que viravam SKIP verde.** `test_waveform.cpp` gera um WAV determinístico
  quando não há faixa externa; `test_analysis_pipeline.cpp` usa o WAV de clique já
  existente. `DJDECK_TEST_FORCE_SYNTHETIC=1` força o fallback em qualquer máquina.
  Os 7 SKIPs ambientais viraram asserções reais.
- **A3 — contradição na documentação.** O estágio passa-baixa/passa-alta existe no
  `DeckPlayer`, mas o layout Figma do mixer só prevê TRIM/HIGH/MID/LOW e não sobra espaço
  para um quinto knob. README, ROADMAP, guia de layout e o diagrama do
  `ChannelStripComponent` agora declaram que o estágio **não está exposto na UI**.

### Adicionado

- Testes de regressão em `tests/test_hotfix.cpp` para A4, A5 (chave por conteúdo e
  consulta ao cache) e M12; teste do fixture sintético em `tests/test_waveform.cpp`.

### Verificação

- Suite Catch2: **209 casos / 130.570 asserções**, zero falhas, zero SKIPs, em Debug
  e Release — tanto com a faixa real presente quanto com
  `DJDECK_TEST_FORCE_SYNTHETIC=1`.
- `git diff --check` limpo.

---

## [0.7.1] — 2026-11-30

Hotfixes de integridade de dados, áudio e configuração de build resultantes da auditoria de 2026-11-30.

### Corrigido

- **A1 — risco de perda irreversível da biblioteca.** `LibraryDatabase::replaceTracks` agora
  aceita `allowRemovals`; quando é `false` a cláusula `DELETE` é pulada. O
  `PlaylistComponent` só permite remoções quando `loadTracks(out)` reportou leitura
  bem-sucedida (`libraryReadSucceeded`). Antes, uma leitura falha devolvia um array vazio
  e o `saveLibrary()` do destrutor apagava todas as faixas e, por cascata, suas análises.
- **A2 — crosstalk estéreo no EQ/filtro.** `DeckPlayer` passou a ter um conjunto de
  `IIRFilter` por canal (`eqFilters[2]`). `juce::IIRFilter` mantém estado `v1/v2` no
  objeto; reutilizar a mesma instância em L e R fazia o canal direito herdar o
  histórico do esquerdo. Com sinal idêntico em L/R e EQ em −6 dB, a diferença entre
  canais caiu de `0.01616` para `< 1e-5`. A troca LP/HP também reseta o estado do
  filtro que ficou inativo.
- **A6 — build com testes desligados.** O `add_custom_command(TARGET djdeck_tests ...)`
  foi movido para dentro de `if(DJDECK_ENABLE_TESTS)`. Configurar com
  `-DDJDECK_ENABLE_TESTS=OFF` falhava com `No TARGET 'djdeck_tests' has been created`.

### Removido

- **Relatórios de implementação por tarefa** (`reports/task-7b-report.md`,
  `task-7b-review-final.md`, `task-9b-report.md`, `task-10-report.md`,
  `task-11-report.md`, `task-12-report.md`). Eram logs de etapas antigas, já
  cobertos pelo `CHANGELOG.md`. Os dois achados **ainda abertos** que vinham
  deles foram verificados no código atual e preservados na seção 11 de
  `reports/auditoria-2026-11-30.md` (H1: docstring do
  `tools/verify_keynet_parity.py` promete um gate que o script não executa;
  H2: toolchain Python sem `requirements.txt`/lock e com divergência de `torch`
  entre `tools/export_keynet_onnx.py` e `models/openkeyscan3_manifest.json`).
- **Tags de tarefa legadas** na suíte (`[Task8]`, `[Task9b]`, `[Task10]`,
  `[Task11]`, `[Task12]`, `[task12b]`). Todos os casos afetados já tinham uma
  tag semântica (`[analysis]`, `[DeckSync]`, `[BeatGrid]`, `[KeyAnalyzer]`,
  `[Pipeline]`, `[DeckHeader]`, `[DeckPlayer]`); as tags de tarefa só faziam
  sentido junto com os relatórios removidos. Nenhuma cobertura foi alterada —
  o filtro por tag é o único comportamento afetado.

### Adicionado

- Testes de regressão em `tests/test_hotfix.cpp`: proteção contra apagar o banco com
  lista vazia, remoção explícita ainda funcional, falha de leitura reportada e
  isolamento estéreo do EQ com sinal idêntico em L/R.

### Verificação

- Suíte Catch2: **204 casos / 130.535 asserções**, zero falhas, zero SKIPs, em Debug e Release.
- Configure e build do produto com `-DDJDECK_ENABLE_TESTS=OFF`: exit 0.
- `git diff --check` limpo; árvore de trabalho limpa.

---

## [0.7.0] — 2026-11-29

Primeira release com navegação real da biblioteca: árvore persistida, filtros por nó e arraste multi-faixa para playlists.

### Adicionado

- **Navegação real da biblioteca.** Árvore à esquerda com `Biblioteca`, `Playlists`
  (pastas e playlists persistidas em SQLite) e `Explorer` (disco lido em thread
  separada). `Devices`, `Histories` e `Recordings` são nós inertes, não
  selecionáveis, com texto apagado.
- **Quatro modos de visão da tabela:** `all`, `playlist`, `playlistFolderUnion`
  (união deduplicada das playlists descendentes) e `path` (pasta do disco).
- **`visibleRows`:** mapa linha visível → índice em `songs`, usado por todas as
  leituras da tabela — incluindo o arraste para os decks, que antes podia
  carregar a faixa errada quando havia filtro ativo.
- **CRUD virtual de pastas e playlists** com menu de contexto na árvore: criar,
  renomear, mover e excluir. Excluir remove só o registro do SQLite; nenhum
  arquivo de áudio no disco é apagado ou renomeado.
- **Arrastar faixas da tabela para uma playlist** com payload tipado; texto
  externo arrastado para a árvore é ignorado. A seleção inteira é transportada
  (`PlaylistDragPayload::trackIds`), não apenas a primeira linha.
- **Menu de contexto na linha:** "Adicionar à playlist" e "Remover da playlist",
  agora aplicados a todas as faixas selecionadas. Clique direito dentro de uma
  seleção múltipla preserva a seleção.
- **Schema SQLite v3** com `playlist_folders`, `playlists` e `playlist_tracks`,
  migração v2→v3, `foreign_keys = ON` e `busy_timeout = 5000` em toda abertura.
- **Filtro de caminho** com limite de separador (`D:\Music` nunca casa
  `D:\Music2`), normalizando barras e caixa.

### Corrigido

- **Rótulos da árvore invisíveis.** `TreeViewItem::paintItem` passava o valor
  devolvido por `Rectangle::removeFromLeft()` a `drawText()`: esse valor é a
  faixa **removida** (~12 px, sobre o ícone), e não o restante. O texto agora é
  desenhado no restante de `area`. Regressão em `tests/test_library_tree.cpp`
  conta pixéis claros à direita do ícone (3 antes, 223 depois).
- **Arraste multi-faixa inseria apenas uma.** `getDragSourceDescription()`
  usava só `rows.getRange(0).getStart()`. Agora percorre todos os intervalos da
  `SparseSet`, e `itemDropped()` da árvore repassa a lista completa. Regressão
  em `tests/test_playlist_drag.cpp`.
- **Clique direito colapsava seleção múltipla.** `selectRow(row, true, true)`
  desmarcava as outras linhas; agora só seleciona a linha clicada se ela ainda
  não estiver selecionada.

### Verificação

- Suíte Catch2: **200 casos / 130.515 asserções**, zero falhas, em Debug e Release.
- `git diff --check` limpo; build Debug e Release concluídos.

## [0.6.4] — 2026-11-29

Ajustes de interface pedidos após a v0.6.3: marcador do jog na calha preta, grade de beats apenas na big waveform e painel de grade com botão para fechar.

### Adicionado

- **Botão X no painel da grade.** `BeatGridEditor` agora tem um botão `X` no canto direito do título; ao clicar, dispara `onClose`, que esconde o overlay e desmarca o botão GRID.
- **Testes de pixel das quatro camadas do jog** em `tests/test_jog_wheel.cpp`: conferem o anel branco externo, o anel azul fechado, o espaço preto e a posição do retângulo vermelho em 0% e 25% da faixa, garantindo que ele não invada o anel azul.

### Alterado

- **Botão GRID movido para a esquerda do MASTER.** Antes as coordenadas do Figma colocavam `GRID` em cima de `SYNC`/`MASTER`. A geometria dos três botões agora vem da função pura `DeckHeaderLayout::calculate()` em `Source/DeckHeaderLayout.h`, usada por `DeckComponent` e `DeckHeaderComponent`; `GRID` fica imediatamente à esquerda de `MASTER`, na mesma linha.

### Corrigido

- **Retângulo vermelho do jog fora da calha preta.** Ele estava sobreposto ao anel azul em vez de correr no espaço preto entre o anel branco e o anel azul. A geometria foi ajustada: o marcador agora fica centrado no raio 39, dentro da banda preta (anel azul em raio 32, anel branco em raio 46).

### Removido

- **Grade de beats da mini waveform.** `MiniWaveformComponent::paint()` não desenha mais as linhas de beat/downbeat — a grade visual fica **apenas na big waveform**. O método `drawBeatGrid()` foi removido; o clique na mini para definir o downbeat continua funcionando (`onDownbeatClicked`).

## [0.6.3] — 2026-11-29

Transporte por deck, pads e jog wheel corrigidos conforme a interface usada na prática.

### Corrigido

- **Jog wheel redesenhado com as camadas pedidas.** De fora para dentro: (1) **anel branco** com um pequeno **corte/gap preto** no topo, que gira com o **tempo da música** — uma volta por compasso de 4 batidas, velocidade angular constante proporcional ao BPM, e o arrasto (scratch) soma nesse ângulo porque o `DeckComponent` já move a posição do player; (2) **banda preta** com um **retângulo vermelho** que marca o **tempo da faixa**, andando junto com a agulha móvel da mini waveform (`positionRelative`); (3) **anel azul fechado e parado**; (4) fundo preto. O centro continua mostrando BPM efetivo e pitch em porcentagem, sem alteração. Não há ponteiro radial tipo ponteiro de relógio, nem marca fixa no topo, nem escala de pitch — todos removidos.
- **Slider de posição inexistente.** O README anunciava o "slider inferior a posição na faixa", mas `DeckComponent` nunca tinha esse controle — `resized()` chegava a calcular um `transportArea` e nunca o usava. Agora cada deck tem um slider horizontal no rodape, ligado a `DeckPlayer::setAudiblePosition()` (seek com compensação de latência), com proteção contra o timer de 30 fps atropelar o arrasto do usuário.
- **Pads de cada deck nunca apareciam.** `BeatJumpComponent` (deck 1) e `HotCuePadsComponent` (deck 2) eram membros com callbacks configurados, mas nunca entravam na árvore de componentes nem recebiam bounds. Agora são adicionados e dimensionados dentro da área do próprio deck, espelhados (deck 1 à esquerda do jog, deck 2 à direita). Os botões CUE azuis da coluna central permanecem onde devem: são o PFL do mixer, não pads de deck.
- **Acentuação quebrada nos cabeçalhos da playlist** (`TÃtulo`, `Ã□bum`). A causa não era a flag `/utf-8` do MSVC — os fontes já estavam corretos. `PlaylistColumns.cpp` passava literais UTF-8 (`"Título"`, `"Álbum"`) direto para um campo `juce::String`; no JUCE 9, `String(const char*)` usa `CharPointer_ASCII`, que converte cada byte ≥ 0x80 em um code point Latin-1. Os rótulos agora usam `juce::String::fromUTF8(u8"...")`. `Artista`, `BPM`, `Tempo` e `Tonalidade` nunca quebraram porque são ASCII puro — o padrão de quais colunas quebraram foi justamente a pista.
- **Mesmo defeito nos demais textos acentuados da UI**: tooltip do botão de adicionar, título do seletor de arquivos, título da janela de configurações, rótulos `DECK 1/2 — ` das big waveforms, log do scanner de dispositivos, mensagem de erro do pipeline de análise e mensagem de erro de schema do SQLite. Todos passaram a declarar UTF-8 explicitamente. As caixas de erro de startup do Windows foram para `MessageBoxW` (a versão `A` interpretava os bytes pela codepage ANSI do sistema).

### Adicionado

- `tests/test_ui_utf8.cpp`: dois testes de regressão — (1) compara byte a byte os sete cabeçalhos da playlist contra os bytes UTF-8 esperados e rejeita as assinaturas `Ã`/`â€`/`□`; (2) varre todo literal não-ASCII em `Source/*.cpp` e `Source/*.h` e exige codificação explícita (`u8"..."` ou `L"..."`), para impedir que um rótulo novo volte a quebrar.
- `Source/DeckTransportLayout.h`: geometria pura do slider de posição e da grade de pads, extraída de `DeckComponent::resized()` para poder ser testada sem instanciar o deck inteiro. `tests/test_deck_transport_layout.cpp` verifica área útil, espelhamento, contenção no deck e ausência de sobreposição.
- `JogWheelComponent::setPlayhead(relative, seconds)` + `getPlatterRevolutions()`/`getPlatterAngle()`: `tests/test_jog_wheel.cpp` cobre a rotação por compasso, o fallback sem BPM e o recálculo quando o BPM muda.

### Verificação

- Suíte Catch2: **172 casos, 172 aprovados, zero SKIPs, 130.375 asserções**, exit 0.
- Testes de geometria e rotação executados isoladamente: verdes após a implementação; o teste de geometria falhou em compilação antes de `DeckTransportLayout.h` existir (RED).
- Teste de acentuação executado isoladamente antes da correção: 2 casos falharam, reproduzindo `TÃtulo` e `Ãlbum` exatamente como reportado.
- Debug e Release compilados com exit 0; `git diff --check` limpo.

---

## [0.6.2] — 2026-11-28

Correção do painel de ajuste de grade: o botão **GRID** passa a abrir o menu de edição de fato.

### Corrigido

- **Clique em GRID não mostrava o menu de ajuste.** O `BeatGridEditor` é um `addChildComponent` que nasce invisível; `DeckComponent::resized()` só chamava `setBounds()` nele quando ele já estava visível, então ele ficava com geometria 0×0. `setVisible(true)` não dispara `resized()`, e a linha `setVisible(isVisible())` era um *no-op*. Nova `updateGridEditorBounds()` é chamada em `resized()` (sem condição de visibilidade) e no handler do botão, antes de mostrar o overlay; `toFront(false)` garante que ele fique acima do cabeçalho.
- **GRID com nenhuma faixa carregada.** O handler de botões retornava cedo quando `player == nullptr`, silenciando também o GRID. Agora o botão GRID abre o painel mesmo sem faixa (grade inválida, botões sem efeito), e `onBpmChanged` protege o acesso ao player.
- `git diff --check` limpo; suíte Catch2 inalterada (161 casos, zero SKIPs).

### Nota de uso

Painel **GRID**: `−10ms`, `−1ms`, `+1ms`, `+10ms` (deslocam a grade), `BPM/2`, `BPMx2` (meio tempo / tempo duplo), `Linear`/`Dynamic` (modo) e clique na mini waveform para marcar o downbeat. Toda alteração é gravada em `active_grid` no SQLite e republicada na big waveform, mini waveform e jog.

---

## [0.6.1] — 2026-11-28

Correções de UI pointedas pelo usuário sobre a v0.6.0: grade de beats, notação Camelot no deck e BPM efetivo no jog.

### Corrigido

- **A grade de beats não aparecia nas faixas carregadas** — no arraste da playlist para o deck, o payload já carregava a grade ativa (553 marcadores lidos do banco) mas `DeckComponent::itemDropped` chamava `loadFileURL` com apenas 5 argumentos e **descartava grade e picos**. O drop agora passa `payload->grid`, registra o `trackId` e entrega os picos persistidos.
- **Arraste de arquivo do Explorer carregava sem grade** — o drop externo resolvia a faixa na biblioteca e passava a usar o mesmo caminho do duplo-clique (metadata, trackId, grade ativa e picos).
- **Tom do deck em notação clássica** — a coluna Tom do cabeçalho mostrava `E m`/`G m` (TagLib). Agora mostra sempre Camelot (`12B`, `6A`, `1A`), com o código detectado pela análise sobrepondo a conversão da tag.
- **BPM do jog não variava com o pitch** — o slider de pitch atualizava só a taxa de reprodução; o disco continuava com o BPM original. O jog passou a mostrar o BPM efetivo (base × (1 + pitch/100)) e o arrasto no modo PITCH move slider, velocidade e leitura do disco.
- **Palavra `TOUCH` no rodapé do jog** — removida; o indicador de modo ocupava espaço sem informação útil.

### Adicionado

- **SYNC casa o tempo dos decks** — acionar SYNC ajusta o pitch do deck para igualar o BPM efetivo do outro deck; o novo valor aparece imediatamente no jog. (Casamento de tempo, não de beat: o alinhamento de fase continua fora do escopo.)
- **Barras de grade mais legíveis** — batidas a 1,5 px com 62% de opacidade e downbeats a 3 px, tanto na big waveform quanto na mini waveform do deck.

### Verificação

- Suíte Catch2: **161 casos, 161 aprovados, zero SKIPs, 130.141 asserções**, exit 0 (inclui os novos casos de BPM efetivo no jog e de Camelot no cabeçalho).
- Release e Debug compilados com exit 0; `git diff --check` limpo.

---

## [0.6.0] — 2026-11-28

Release focada na análise offline, na grade editável e na coerência temporal entre áudio e UI.

### Adicionado

- **Indicador de atividade na verificação** — pontos giratórios na coluna BPM enquanto a faixa está `queued` ou `analyzing`. A worker passa a gravar o status `analyzing` ao iniciar o job, para a UI distinguir "na fila" de "em análise".
- **Análise offline em SQLite** — `AnalysisService` (uma worker, conexão própria) verifica uma faixa sob comando explícito **Verificar / Verificar novamente**. Um único `AudioFormatReader` alimenta BPM, grade de beats/downbeats, tonalidade e picos de waveform, em blocos de 8192 samples.
- **Beat This! `small0` via ONNX Runtime** — beats e downbeats com contrato de pré-processamento validado contra Python; `bpm_source=beat_this_ml` e `model_id=beat_this_small0` no banco.
- **Detecção de tonalidade offline** — `KeyAnalyzer` com modelo KeyNet e tabela Camelot canônica Harmonia (12 números × A/B) compartilhada entre analisador e badge.
- **Editor de grade por deck** — botão GRID com nudge ±1/±10 ms, BPM ×2/÷2 e alternância Linear/Dynamic; clique na mini waveform reposiciona o downbeat. Arquitetura delegada em `BeatGrid.cpp`, com persistência antes da publicação.
- **Persistência transacional** — `tracks`, `analysis_results`, `beat_grids` (detectado + ativo) e `waveform_levels` gravados em uma transação; importar ou reabrir nunca dispara análise.

### Alterado

- **Alinhamento waveform/VU/áudio** — posição audível única como referência; o lead do transporte passou a ser derivado do mecanismo do JUCE (≈0,136 ms), não de uma constante interpolada.
- **Documentação** — README, ROADMAP, guia de layout e planos reconciliados com o estado implementado; relatórios por tarefa em `reports/`.

### Corrigido

- **BPM não aparecia no jog ao carregar faixa com BPM** — quando o valor vinha do TagLib dentro de `loadFileURL` (arraste de arquivo sem payload), o header era atualizado mas o jog ficava em `--.--`. Ambos agora leem `player->getBpm()` ao final do carregamento.
- **Editor de grade aberto ao iniciar** — `addAndMakeVisible()` reaplicava `setVisible(true)` depois do construtor esconder o editor; trocado por `addChildComponent()`, o botão GRID passa a ser o único a abri-lo.
- **Descoberta de áudio real nos testes** — `File::getFileExtension()` devolve `.mp3` com ponto no JUCE 9; os 6 testes que saltavam como "ambientais" agora rodam (suíte 158/158, zero SKIPs).
- **Fim de arquivo MP3 tratado como erro** — `MP3Reader::readSamples()` devolve `false` no EOF e `lengthInSamples` é estimativa; o pipeline agora encerra no fim real e reporta o total decodificado. Blocos parciais não arrastam samples velhos para os picos.
- **Badge Camelot** — duas rodas divergentes unificadas; 24/24 tonalidades passam a aparecer corretamente.

### Versão

- `CMakeLists.txt` e `Source/Main.cpp` atualizados de `0.5.0` para `0.6.0` (`ProjectInfo::versionNumber` de `500` para `600`).

---

## [0.5.0] — 2026-11-20

Release focada na centralização do layout e na reformulação visual do cabeçalho dos decks.

### Adicionado

- **Layout centralizado em `Source/layout.json`** — cores, tipografia, geometria e regras de espelhamento passam a ser a fonte de verdade da UI. `tools/layout_codegen.py` gera `Source/LayoutConfig.hpp` durante o build, sem parsing de JSON em runtime.
- **Cabeçalho dos decks reformulado** — placeholder de capa/arte, número do deck, título, artista, BPM e tom em colunas separadas (70% / 30%), tempos decorrido/restante e botões SYNC/MASTER empilhados no canto direito.
- **Propagação da key musical** — `PlaylistDragPayload` e `Song` transportam a key até o `DeckHeaderComponent`, que a exibe na coluna de tom.
- **Testes do cabeçalho dos decks** — `tests/test_deckheader.cpp` cobre a separação BPM/tom, a área de artista, os tempos, o placeholder de capa e o empilhamento SYNC/MASTER.

### Alterado

- **Precisão geométrica alinhada ao Figma/HTML** — decks, mixer, biblioteca, waveforms, knobs, sliders, crossfader e header usam as medidas e coordenadas da referência visual.
- **Knobs do mixer como componentesJUCE** — `KnobComponent` desenha e posiciona cada knob; valores pequenos preservam o diâmetro real em vez de desaparecer com a área reservada ao rótulo.
- **Biblioteca** — árvore com largura fixa de 249 px, lista ocupando o restante, fundo da tabela conforme o tema e botão de importação flutuante no rodapé.
- **Sliders lineares** — pinos de referência fixos em mínimo, centro e máximo.

### Corrigido

- **Z-order do mixer** — o mixer é adicionado antes dos decks para que os decks fiquem desenhados por cima.
- **Exibição dos decks** — títulos, artistas, BPM e tempos não desaparecem mais após repaints sucessivos; os retângulos de pintura não são mutados entre quadros.
- **Codificação UTF-8** — fontes compilados com `/utf-8`, metadados do TagLib e rótulos acentuados da biblioteca convertidos explicitamente com `juce::String::fromUTF8()`.
- **Build paralelo** — opção `/FS` habilitada para evitar conflitos do compilador em builds paralelos do MSVC.

### Versão

- `CMakeLists.txt` e `Source/Main.cpp` atualizados de `0.4.0` para `0.5.0` (`ProjectInfo::versionNumber` passou de `2` para `500`).

---

## [0.4.0] — 2026-11-15

### Corrigido
- **Display dos decks: títulos e artistas truncados nos cabeçalhos** — `DeckHeaderComponent::paint()` usava `useClipping=true` nos `drawText`, recortando títulos longos e nomes de artista. Removido o clipping para que o texto seja desenhado completo.
- **Miniwaveform do deck 2 desalinhada** — `layout.json` / `LayoutConfig.hpp`: `figmaNodeminiwaveform2.xPx` corrigido de 780 para 789 (medida real do Figma).

### Adicionado

- **Detecção de BPM por análise de áudio** (`Source/BpmDetector.h/.cpp`):
  pipeline sem dependências externas (JUCE DSP): envelope de onsets por
  fluxo espectral + autocorrelação na faixa de 60–200 BPM, com correção de
  oitava e interpolação parabólica. Roda em thread de fundo ao importar ou
  carregar uma faixa, com fallback: tag BPM do arquivo → detecção por áudio →
  placeholder de “--.--” quando o BPM é desconhecido. O valor detectado é
  persistido em `library.xml`.
- Testes `tests/test_bpm_detector.cpp` (Catch2): detecção de 90/128/170 BPM
  em sinais sintéticos e retorno de zero para silêncio.

### Alterado

- `PlaylistComponent` dispara a detecção de BPM por áudio para faixas sem tag
  ao importar, abrir biblioteca ou soltar arquivos; atualiza a linha da tabela
  quando o resultado fica pronto.
- `DeckPlayer` expõe `setBpmDetectedHandler` e `detectBpm`, disparando a
  detecção ao carregar uma faixa sem BPM conhecido; o handler atualiza o
  cabeçalho e o jog wheel.

### Corrigido

- **BPM no deck e no jog wheel ao arrastar da playlist** — o `PlaylistDragPayload`
  agora transporta `bpm`, `title` e `artist` além do `file`; `DeckComponent::loadFileURL`
  aplica o BPM no player, no cabeçalho e no jog wheel antes de carregar o áudio.
  Quando nenhum BPM vem do payload, `TagLibReader` é consultado antes de recorrer
  à detecção por análise de áudio.

---

## [0.3.1] — 2026-11-13

Atualização de documentação visual.

### Alterado

- `docs/screenshots/main-window.png` — screenshot da janela principal atualizado para refletir a versão mais recente da aplicação.

---

## [0.3.0] — 2026-11-13

Versão estável com mixer completo, equalizador de 3 bandas, filtro, crossfader,
big/mini waveform sincronizadas, carregamento de waveform via `FileInputSource`
e testes automatizados.

### Adicionado

- **Testes automatizados** com Catch2 v3.5.2:
  - `tests/main.cpp` — ponto de entrada que inicializa o JUCE dentro de `main()`
    (compatível com app de console).
  - `tests/test_song.cpp` — `Song::getFormattedLength`, `getDisplayName`,
    `applyMetadata`.
  - `tests/test_deckplayer.cpp` — `setGain/getGain`, `setChannelGain`,
    `setTrimDb`, `setCrossfadeGain/getCrossfadeGain`, `setCue/isCue`,
    `setSpeed/getSpeed`, `setPositionRelative/getPositionRelative`,
    `applyGain`.
  - `tests/test_crossfader.cpp` — `CrossfaderComponent::computeGains`
    (curva constant power).
  - `tests/test_waveform.cpp` — registro de MP3 no `AudioFormatManager`,
    `createReaderFor` de MP3 real, `AudioThumbnail` com `FileInputSource`,
    caches separados (mini/big) sem corrupção, recarregamento e troca de
    arquivo.
- **`.gitignore`** — ignora artefatos de build, scratch e logs
  (`Builds/`, `BuildsTests/`, `Scratch/`, `*.log`, etc.).
- **Carregamento de waveform via `FileInputSource`** — o `AudioThumbnail`
  abre o arquivo por demanda, sem carregar o áudio inteiro em memória.
- **Caches de thumbnail separados:** `miniThumbnailCache` e
  `bigThumbnailCache` em `MainComponent` — evitam corrupção entre a mini e a
  big waveform do mesmo arquivo.
- **Sincronização deck ↔ waveform** via callback `onTrackLoaded` em
  `DeckComponent`, evitando includes circulares.

### Corrigido

- **Buffer de waveform** — `BigWaveformComponent` agora rastreia estado
  `fileLoaded` e repinta após o carregamento; não há mais leitura parcial ou
  silenciosa de falhas.
- **Big/mini waveform sincronizadas** — cada uma usa seu próprio
  `AudioThumbnailCache`, evitando que o carregamento de um sobrescreva o
  outro.
- **Inicialização JUCE para testes de console** — `tests/main.cpp` inicializa
  o JUCE dentro de `main()`; `Catch2::Catch2` (sem main) é usado no target de
  testes, não `Catch2::Catch2WithMain`.
- **Versão** — atualizada para `0.3.0` em `CMakeLists.txt` e
  `Source/Main.cpp` (`ProjectInfo::versionString`), consistente com a tag
  `v0.3.0`.

### Alterado

- `CMakeLists.txt` — target de testes usa `Catch2::Catch2` (sem main) e inclui
  `tests/test_waveform.cpp`; `Source/Song.cpp`, `Source/DeckPlayer.cpp` e
  `Source/CrossfaderComponent.cpp` são linkados nos testes.
- `Source/Main.cpp` — `ProjectInfo::versionString = "0.3.0"`.
- `Source/LibraryStore.cpp` — versão da biblioteca XML atualizada para `2`.

---

## [0.2.0] — 2026-11-09

Segundo release estável. Inclui as correções de build do JUCE 9, suporte a
drag-and-drop de faixas, mixer de dois canais, configuração de dispositivo de
áudio e persistência da biblioteca em XML.

### Adicionado

- **Dois decks** com controles de transporte (`Play`, `Stop`, `<<`, `>>`),
  gain, velocidade (0.5×–3.0×) e seek.
- **Mixer** de dois canais summed (`juce::MixerAudioSource`).
- **Playlist** em `TableListBox` com colunas de título, artista e duração.
- **Arrastar faixa da playlist para um deck** — drag-and-drop com payload
  tipado (`PlaylistDragPayload`).
- **Duplo-clique** na playlist carrega no Deck 1.
- **Waveform** com `AudioThumbnail` compartilhado entre os decks.
- **Diálogo de configurações de áudio** (device, sample rate, buffer size).
- **Detecção de troca de dispositivo de áudio** via `AudioDeviceScanner`.
- **Runtime estático do MSVC** (`/MT`).
- **JUCE 9.0.5** via `FetchContent`.
- Documentação inicial: README, CHANGELOG, LICENSE, `docs/ROADMAP.md`.

### Corrigido

- Build quebrado por `MainMinimal.cpp` (símbolo removido no JUCE 9).
- Tela preta por `setSize()` chamado antes de `addAndMakeVisible()`.
- Crash de device manager (declaração duplicada em `MainComponent`).
- Herança inválida de `DragAndDropContainer`.
- Use-after-free no `AudioThumbnail` e no `thumbnailCache`.
- Double-free no `SettingsDialog`.
- Ponteiro para temporário (`getUnchecked()` → `getReference()`).
- Layout dos botões de transporte e controles sem clique.
- Vazamento de diálogo e carregamento duplo no drag.

### Removido

- Caixas de diagnóstico de arranque e protótipos movidos para `Scratch/`.

---

## [0.1.0] — 2026-11-09

Primeira versão funcional. A aplicação **compila sem erros e sem warnings**,
abre com a interface completa e o fluxo principal (importar → arrastar para um
deck → reproduzir) está verificado em execução.

### Adicionado

- **Dois decks** com controles de transporte (`Play`, `Stop`, `<<`, `>>`),
  gain, velocidade (0.5×–3.0×) e seek.
- **Mixer** de dois canais summed (`juce::MixerAudioSource`) alimentado pelos
  decks e ligado à saída do dispositivo de áudio.
- **Playlist** em `TableListBox` com colunas de título, artista e duração.
  - Importação via botão *Adicionar faixa* (seletor multi-arquivo).
  - Importação via arrastar arquivo do Explorer para a playlist.
- **Arrastar faixa da playlist para um deck** — drag-and-drop interno com
  payload tipado (`PlaylistDragPayload`), e destaque visual do deck sob o
  cursor durante o arraste.
- **Duplo-clique** numa linha da playlist carrega a faixa no Deck 1.
- **Waveform** com `AudioThumbnail` compartilhado entre os decks, desenhada em
  laranja com playhead branco.
- **Diálogo de configurações de áudio** com seletor de dispositivo, sample
  rate e tamanho de buffer.
- **Detecção de troca de dispositivo de áudio** via `AudioDeviceScanner`.
- **Runtime estático do MSVC** (`/MT`), dispensando DLLs redistribuíveis.
- **JUCE 9.0.5** obtido por `FetchContent` — não requer instalação manual.
- Documentação inicial: README, CHANGELOG, LICENSE e `docs/ROADMAP.md` com as
  decisões de arquitetura.

### Corrigido

Bugs que impediam a aplicação de compilar ou de funcionar corretamente:

- **Build quebrado:** `Source/MainMinimal.cpp` usava
  `juce::NativeMessageBox::showMessageBox()`, removida no JUCE 9 (o símbolo só
  existe sob `JUCE_MODAL_LOOPS_PERMITTED`, que é `0` no Windows), e definia um
  segundo `START_JUCE_APPLICATION` causando `main()` duplicado no link.
  Arquivo movido para `Scratch/` e excluído do glob do CMake.
- **Tela preta:** `setSize()` era chamado antes de `addAndMakeVisible()`,
  disparando `resized()` sem filhos — todos ficavam com bounds `0×0` e, como a
  janela depois definia bounds idênticos, `resized()` não re-disparava.
- **Crash de device manager:** `MainComponent` declarava o próprio
  `deviceManager`, escondendo o `protected AudioDeviceManager&` herdado de
  `AudioAppComponent`. Passavam a existir dois managers distintos, e o
  `SettingsDialog` controlava um device já destruído.
- **Herança inválida:** `MainComponent` herdava de `juce::DragAndDropContainer`
  sem ser um `Component`. A herança foi restaurada de forma correta
  (mixin convivendo com `AudioAppComponent`), o que habilitou o drag-and-drop.
- **Use-after-free no `AudioThumbnail`:** o `AudioBuffer` era uma variável
  local, mas `AudioThumbnail::setSource()` não copia os dados — mantém o
  ponteiro e o lê numa thread de background. O buffer passou a ser member.
- **Use-after-free no shutdown:** `thumbnailCache` era destruído antes dos
  decks, e o `AudioThumbnail` de cada deck o acessa no destructor.
- **Double-free:** `SettingsDialog` passava um `AudioDeviceSelectorComponent`
  alocado como member por valor ao `setContentOwned()`, que também o deleta.
  Passou a ser alocado no heap.
- **Ponteiro para temporário:** `&songs.getUnchecked(...)` no JUCE 9 retorna o
  endereço de uma cópia temporária (`operator[]` e `getUnchecked()` retornam
  por valor). Substituído por `getReference()`.
- **Propriedade do reader de áudio:** `createReaderFor()` devolvia um ponteiro
  cru sem dono; o reader agora é devolvido ao `AudioFormatReaderSource`, e a
  taxa de amostragem é capturada antes de soltar o ponteiro.
- **Layout dos botões de transporte:** `removeFromTop()` encadeado devolvia
  retângulos novos a cada chamada, empilhando os quatro botões no mesmo
  lugar. Agora o mesmo retângulo é dividido em quatro partes.
- **Controles sem clique:** `setInterceptsMouseClicks(false, false)` desligava
  o clique dos filhos; corrigido para `(true, true)`.
- **Vazamento de diálogo:** `dialog.release()` após `setVisible(true)`
  transferia a posse sem liberar a memória. O diálogo passou a ser member
  (`std::unique_ptr`).
- **Carregamento duplo no drag:** a seleção da linha carregava a faixa no
  Deck 1 *e* o drop carregava no Deck 2. A seleção agora apenas marca a linha.
- **Drop ignorado silenciosamente:** com `setInterceptsMouseClicks(false, …)`,
  o `hitTest()` do `DeckGUI` falhava nas áreas sem filho e o
  `getComponentAt()` devolvia `nullptr`, descartando o drop.

### Removido

- Caixas de diálogo de diagnóstico (`NativeMessageBox::showMessageBoxAsync`)
  que apareciam no arranque da aplicação.
- Arquivos de diagnóstico e protótipos (`MainMinimal.cpp`, `MainWindowTest.cpp.bak`,
  `AudioTestComponent.*`, `MinimalMainComponent.*`), movidos para `Scratch/` e
  mantidos fora do build.

### Decisões de arquitetura

- **TagLib** será a biblioteca de metadados (título, artista, álbum, BPM),
  substituindo o preenchimento manual atual.
- **Xwax não será usado.** O projeto não vai trabalhar com timecode, então o
  DVS / vinyl control fica fora do escopo por ora.

### Conhecido

- **Acentuação quebrada nos textos da interface** (`DuraÃ§Ãqo`, `TÃtulo`).
  Causa identificada: `juce::String(const char*)` no JUCE 9 usa
  `CharPointer_ASCII` e não decodifica UTF-8. Requer
  `juce::String::fromUTF8()` — correção pendente.
- A coluna **duração** exibe sempre `0:00` e o **artista** sempre
  *“Artista desconhecido”* — os metadados ainda não são extraídos dos arquivos.
- A playlist não é persistida entre execuções.
- Não há crossfader, equalização nem hotcues (adicionados na v0.3.0).

[0.10.0]: https://github.com/alan-vieira/djdeck/releases/tag/v0.10.0
[0.9.0]: https://github.com/alan-vieira/djdeck/releases/tag/v0.9.0
[0.8.1]: https://github.com/alan-vieira/djdeck/releases/tag/v0.8.1
[0.8.0]: https://github.com/alan-vieira/djdeck/releases/tag/v0.8.0
[0.7.15]: https://github.com/alan-vieira/djdeck/releases/tag/v0.7.15
[0.7.3]: https://github.com/alan-vieira/djdeck/releases/tag/v0.7.3
[0.7.2]: https://github.com/alan-vieira/djdeck/releases/tag/v0.7.2
[0.7.1]: https://github.com/alan-vieira/djdeck/releases/tag/v0.7.1
[0.7.0]: https://github.com/alan-vieira/djdeck/releases/tag/v0.7.0
[0.6.4]: https://github.com/alan-vieira/djdeck/releases/tag/v0.6.4
[0.6.3]: https://github.com/alan-vieira/djdeck/releases/tag/v0.6.3
[0.6.2]: https://github.com/alan-vieira/djdeck/releases/tag/v0.6.2
[0.6.1]: https://github.com/alan-vieira/djdeck/releases/tag/v0.6.1
[0.6.0]: https://github.com/alan-vieira/djdeck/releases/tag/v0.6.0
[0.5.0]: https://github.com/alan-vieira/djdeck/releases/tag/v0.5.0
[0.4.0]: https://github.com/alan-vieira/djdeck/releases/tag/v0.4.0
[0.3.1]: https://github.com/alan-vieira/djdeck/releases/tag/v0.3.1
[0.3.0]: https://github.com/alan-vieira/djdeck/releases/tag/v0.3.0
[0.2.0]: https://github.com/alan-vieira/djdeck/releases/tag/v0.2.0
[0.1.0]: https://github.com/alan-vieira/djdeck/releases/tag/v0.1.0

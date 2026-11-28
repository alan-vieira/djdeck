# djdeck Offline ML Beat Grid + SQLite Implementation Plan

> **Documento histórico — concluído e publicado.** Executado em `main` entre as
> tags `v0.5.0` e `v0.6.0`. As 12 tarefas foram verificadas (suíte 159/159,
> zero SKIPs; Release OK); o resultado está em `reports/task-*-report.md` e a
> documentação vigente em `README.md`, `docs/ROADMAP.md` e
> `docs/DOCUMENTACAO_LAYOUT_UI.md`.


> **For agentic workers:** REQUIRED SUB-SKILL: Use `superpowers:subagent-driven-development` (recommended) or `superpowers:executing-plans` to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Persistir no SQLite a biblioteca, seus metadados TagLib e os resultados de uma verificação heavy que só é executada quando o usuário solicita **Verificar / Verificar novamente**. Cada job pesado abre um único `AudioFormatReader`, produz um stream mono 22,05 kHz e distribui os mesmos samples a: (1) frontend Log-Mel/ONNX do Beat This!, (2) análise de key, e (3) construtor de picos da waveform. O modelo ML produz beats e downbeats dinâmicos; o editor converte essa grade em modo Linear ou Dynamic e guarda uma revisão editável separada do resultado detectado.

**Comportamento aprovado:** na importação, apenas os metadados leves do TagLib são lidos e gravados automaticamente. Na reabertura, o app usa o cache SQLite sem varrer os arquivos. A análise heavy (BPM detectado, tom, grade de beats/downbeats e waveform) **nunca** começa automaticamente: ela é acionada pelo menu de contexto da faixa por **Verificar** ou **Verificar novamente**. O estado inicial é `not_analyzed`; `queued` significa solicitação explícita do usuário aguardando worker.

**Tech Stack:** C++17, JUCE 9.0.5, SQLite 3.54.1 amalgamation (API C), TagLib 2.3.2, ONNX Runtime 1.32.0, Beat This! `small0` ONNX, Catch2 v3.5.2, CMake/FetchContent, Windows x64/MSVC `/MT`.

**Spec:** `.hermes/plans/2026-11-21-lightweight-analysis.md` (seções 3–8; este plano substitui as decisões de persistência e BPM ML daquela proposta).

## Global Constraints

- C++17 e JUCE 9.0.5; não usar `JuceHeader.h`.
- O arquivo de áudio deve ser decodificado uma única vez por job; nunca carregar PCM integral em memória.
- Nenhuma inferência, decodificação ou escrita significativa de banco na message thread.
- SQLite deve ser acessado pela API C `sqlite3*`; o JUCE 9 não possui `juce::SQLite`, `juce::SQLiteDatabase` nem `juce::SQLiteStatement`.
- Toda consulta parametrizada deve usar `sqlite3_prepare_v2()` e `sqlite3_bind_*()`; nunca concatenar valores em SQL.
- Beat This! deve usar o contrato exato: mono 22.050 Hz, n_fft 1024, hop 441, 128 bandas Mel Slaney 30–11.000 Hz, Hann **periódico**, `log1p(1000*x)`, 50 frames/s, chunks de 1500 frames com borda de 6.[1][2][3]
- Beat This! produz timestamps de beat e downbeat; não inventa um vetor de BPM diretamente do tensor.
- `BpmDetector` JUCE atual permanece como fallback explícito, não como resultado silenciosamente misturado ao ML.
- Resultados detectados e revisões do usuário são dados diferentes; reanalisar não pode apagar edições manuais.
- Linear é o modo padrão; Dynamic só é escolhido pelo usuário ou por uma futura detecção confiável de não-linearidade.
- Tempo da grade é persistido em milissegundos; a sample rate do arquivo não é a unidade canônica.
- Chave Camelot usa a tabela Harmonia canônica 1–12 × A/B; a tabela atual em `CamelotKeyComponent.cpp` está incorreta.
- O djdeck usa SQLite padrão local **sem criptografia do banco**: sem SQLCipher, sem `PRAGMA key`, sem chave ou senha de abertura. Essa é uma decisão definitiva do projeto; não haverá fase futura de criptografia do banco.
- O djdeck **não importa nem migra** bancos, coleções, playlists ou grades do Rekordbox, Serato, Traktor, Engine DJ ou qualquer outro software de DJ. A única migração de persistência é do `library.xml` legado do próprio djdeck para o `library.sqlite` do próprio djdeck. Referências ao Rekordbox neste plano são apenas de UI/comportamento e não implicam migração ou importação.
- **Licença do Beat This! verificada em 2026-11-21: MIT** — tanto o código
  quanto os pesos publicados (`small0`/`final0`), pelo `LICENSE` oficial do
  repositório `CPJKU/beat_this` (Copyright (c) 2024 Institute of Computational
  Perception, JKU Linz, Austria). Uso comercial é permitido, com o aviso de
  copyright junto do modelo. **Não confundir** com `md_beat_this` (o sucessor
  ISMIR 2026), que é CC BY-NC 4.0 **não-comercial**, nem com `madmom` (DBN
  opcional do Beat This!), cujos pesos são CC BY-NC-SA e portanto proibidos
  aqui. A implementação em C++ reimplementa apenas o *contrato* de
  pré/pós-processamento, sem copiar código Python.

---

## File Map

### Criar

- `Source/BeatGrid.h` — modelo canônico, revisão editável e serialização compacta.
- `Source/BeatGrid.cpp` — implementação dos modos, edição e codec binário.
- `Source/LibraryDatabase.h` — API do repositório SQLite, migrações e statements.
- `Source/LibraryDatabase.cpp` — wrapper da API C, schema, transações e prepared statements.
- `Source/AnalysisResult.h` — resultado completo e status por módulo.
- `Source/AnalysisService.h` — fila, callbacks e API de submit/cancel.
- `Source/AnalysisService.cpp` — job de background e ciclo de vida.
- `Source/BeatThisFeatureExtractor.h/.cpp` — resampler/frontend Log-Mel exato.
- `Source/BeatThisDetector.h/.cpp` — sessão ONNX, inferência e pós-processamento.
- `Source/KeyAnalyzer.h/.cpp` — chroma e correlação de templates.
- `Source/WaveformPeakBuilder.h/.cpp` — picos min/max e mipmaps.
- `Source/TrackAnalysisPipeline.h/.cpp` — Decode uma vez e fan-out para analisadores.
- `tools/export_beat_this_onnx.py` — exportação reproduzível do checkpoint oficial.
- `tools/verify_beat_this_onnx.py` — paridade Python/ONNX e golden vectors.
- `models/manifest.json` — hashes e metadados do modelo empacotado.
- `tests/test_beat_grid.cpp` — modo Linear/Dynamic, nudge e downbeat shift.
- `tests/test_library_database.cpp` — schema, upsert, blobs, migração e cache key.
- `tests/test_beat_this_feature.cpp` — contrato do frontend e limites.
- `tests/test_analysis_pipeline.cpp` — fan-out, cancelamento e determinismo.
- `tests/test_key_analyzer.cpp` — templates e confiança.

### Modificar

- `CMakeLists.txt` — SQLite, ONNX Runtime, modelo, sources e testes.
- `Source/LibraryStore.h/.cpp` — manter como importador XML de uma vez; remover XML como armazenamento primário.
- `Source/Song.h` — carregar IDs/status/resultados do banco, sem duplicar blobs.
- `Source/PlaylistComponent.h/.cpp` — importar via banco; metadados TagLib automáticos somente na importação; análise heavy apenas por comando manual; remover BPM ad hoc e save XML recorrente.
- `Source/PlaylistDragPayload.h` — transportar `trackId` e snapshot da grade.
- `Source/MainComponent.h/.cpp` — criar `LibraryDatabase`/`AnalysisService` e propagar grid ao deck e à big waveform.
- `Source/DeckComponent.h/.cpp` — receber grid/beat jump quantizado e usar BPM persistido.
- `Source/BigWaveformComponent.h/.cpp` — consumir `BeatGrid`, não apenas `BeatMarker` solto.
- `Source/MiniWaveformComponent.h/.cpp` — consumir `BeatGrid` e waveform persistida.
- `Source/BpmDetector.h/.cpp` — remover o wrapper `detectAsync` que roda na
  message thread; manter apenas o fallback DSP. **Verificado em 2026-11-21:**
  `detectAsync` não tem nenhum call-site em `Source/` (grep: só a própria
  definição e a declaração no header) — é órfão. O caminho **ativo** é
  `DeckPlayer::detectBpm` → `DeckBpmDetectionJob : juce::ThreadPoolJob`, que
  já é assíncrono e correto. Removê-lo é limpeza, não correção de bug ativo.
- `Source/CamelotKeyComponent.h/.cpp` — mover a tabela canônica para utilitário compartilhado.
- `docs/ROADMAP.md` — registrar SQLite, Beat This!, Linear/Dynamic e estado real.
- `docs/DOCUMENTACAO_LAYOUT_UI.md` — documentar edição de grade e integração visual.

---

### Task 1: Integrar SQLite amalgamado sem dependência de sistema

**Files:**
- Create: `Source/LibraryDatabase.h`, `Source/LibraryDatabase.cpp`
- Modify: `CMakeLists.txt`
- Test: `tests/test_library_database.cpp`

**Interfaces:**
- Produces: `class LibraryDatabase` com `open(const juce::File&)`, `close()`, `execute(...)`, `prepare(...)`, `getDatabaseFile()` e `migrateFromXml(...)`.
- Produces: `class Statement` com `bindText`, `bindInt64`, `bindDouble`, `step`, `columnText`, `columnInt64`, `columnDouble`, `columnBlob`, `reset`.

- [ ] **Step 1: Escrever teste RED para abrir banco temporário e consultar `PRAGMA user_version`**

```cpp
TEST_CASE ("LibraryDatabase abre e_version", "[Database]")
{
    const auto file = juce::File::getSpecialLocation (juce::File::tempDirectory)
                          .getChildFile ("djdeck_db_test.sqlite");
    file.deleteFile();

    LibraryDatabase db;
    REQUIRE (db.open (file));
    REQUIRE (db.getUserVersion() == 1);

    db.close();
    file.deleteFile();
}
```

- [ ] **Step 2: Executar e confirmar falha**

Run:

```bash
cmake --build Builds --config Debug --target djdeck_tests
Builds/djdeck_artefacts/Debug/djdeck_tests.exe "[Database]"
```

Expected: compile failure because `LibraryDatabase.h` does not exist.

- [ ] **Step 3: Adicionar SQLite 3.54.1 ao CMake**

Usar `FetchContent_Declare(SQLITE URL https://www.sqlite.org/2026/sqlite-amalgamation-3540100.zip URL_HASH SHA256=0a9c8e34352dad46006aa82836d5383bff9dc6bc9ce5a60553c05aa30e6ad1f9 DOWNLOAD_EXTRACT_TIMESTAMP TRUE)`, compilar `sqlite3.c` como library estática com `SQLITE_THREADSAFE=1`, `SQLITE_OMIT_LOAD_EXTENSION=1` e `SQLITE_DQS=0`.

- [ ] **Step 4: Implementar wrapper RAII mínimo**

`sqlite3*` deve ser fechado com `sqlite3_close_v2`; todo `sqlite3_stmt*` deve ser finalizado. Erros devem virar `juce::String` com `sqlite3_errmsg`, sem exceções escapando.

- [ ] **Step 5: Executar teste e confirmar GREEN**

Expected: 1 test case, 0 failures.

- [ ] **Step 6: Commit**

```bash
git add CMakeLists.txt Source/LibraryDatabase.h Source/LibraryDatabase.cpp tests/test_library_database.cpp
git commit -m "feat(db): add embedded sqlite repository"
```

### Task 2: Criar schema normalizado e codec da grade

**Files:**
- Create: `Source/BeatGrid.h`, `Source/BeatGrid.cpp`
- Modify: `Source/LibraryDatabase.h/.cpp`, `tests/test_library_database.cpp`

**Interfaces:**
- Produces:

```cpp
enum class BeatGridMode { linear, dynamic };
enum class BeatGridSource { detected, userEdited, fallbackDsp };

struct BeatGrid
{
    BeatGridMode mode = BeatGridMode::linear;
    BeatGridSource source = BeatGridSource::detected;
    double bpm = 0.0;
    double confidence = 0.0;
    int64 firstDownbeatMs = 0;
    int64 gridOffsetMs = 0;
    int downbeatShiftBeats = 0;
    juce::Array<int64> beatTimesMs;
    juce::Array<bool> downbeatFlags;

    juce::Array<BeatMarker> toMarkers() const;
    bool isValid() const;
};

juce::MemoryBlock encodeBeatGrid (const BeatGrid&);
bool decodeBeatGrid (const juce::MemoryBlock&, BeatGrid&);
```

- [ ] **Step 1: Escrever testes RED para round-trip Linear/Dynamic**

Criar grid com BPM 128.5, offset 37 ms, downbeat shift 2, beats `[0,469,938,1406]` e flags `[true,false,false,false]`; codificar/decodificar e comparar todos os campos.

- [ ] **Step 2: Executar e confirmar falha**

Expected: compile failure por `BeatGrid.h` ausente.

- [ ] **Step 3: Implementar `BeatGrid` e codec versionado**

O blob deve começar com magic `DJBG`, versão `uint16`, BPM `double`, offset `int32`, shift `int8`, confidence `float`, count `uint32`; cada beat é `int32` ms e cada downbeat é um byte `0/1`.

- [ ] **Step 4: Criar schema v1**

```sql
PRAGMA user_version = 1;
CREATE TABLE tracks (
  id INTEGER PRIMARY KEY,
  path TEXT NOT NULL UNIQUE,
  -- Identidade ESTAVEL do conteudo: sobrevive a mover/renomear o arquivo.
  -- `path` identifica a entrada na biblioteca; `content_hash` identifica o
  -- audio. Um arquivo movido continua sendo a MESMA faixa (mesmo id, mesma
  -- analise, mesma grade) e apenas o `path` e atualizado.
  content_hash TEXT NOT NULL DEFAULT '',
  file_size INTEGER NOT NULL,
  file_mtime_ms INTEGER NOT NULL,
  title TEXT NOT NULL DEFAULT '',
  artist TEXT NOT NULL DEFAULT '',
  album TEXT NOT NULL DEFAULT '',
  genre TEXT NOT NULL DEFAULT '',
  year TEXT NOT NULL DEFAULT '',
  track_number TEXT NOT NULL DEFAULT '',
  tagged_bpm REAL,
  tagged_key TEXT,
  rating INTEGER NOT NULL DEFAULT 0,
  duration_seconds REAL NOT NULL DEFAULT 0,
  analysis_status TEXT NOT NULL DEFAULT 'not_analyzed',
  analysis_error TEXT NOT NULL DEFAULT '',
  created_at INTEGER NOT NULL,
  updated_at INTEGER NOT NULL
);
CREATE TABLE analysis_results (
  track_id INTEGER PRIMARY KEY REFERENCES tracks(id) ON DELETE CASCADE,
  analyzer_version INTEGER NOT NULL,
  bpm REAL,
  bpm_confidence REAL,
  bpm_source TEXT NOT NULL,
  key_classical TEXT,
  key_camelot TEXT,
  key_confidence REAL,
  model_id TEXT,
  model_version TEXT,
  completed_at INTEGER NOT NULL
);
CREATE TABLE beat_grids (
  track_id INTEGER PRIMARY KEY REFERENCES tracks(id) ON DELETE CASCADE,
  detected_grid BLOB NOT NULL,
  active_grid BLOB NOT NULL,
  updated_at INTEGER NOT NULL
);
-- Nivel de waveform em resolucao FIXA (amostras por ponto), para os DOIS
-- consumidores ao vivo (bigwaveform e miniwaveform). Ver "Waveform: duas
-- formas, uma fonte" abaixo.
-- O blob esta no formato nativo do JUCE ("jatm"), igual ao que
-- AudioThumbnail::saveTo() produz — assim o ao vivo recarrega direto com
-- loadFrom(), sem decodificar o audio.
CREATE TABLE waveform_levels (
  track_id INTEGER NOT NULL REFERENCES tracks(id) ON DELETE CASCADE,
  samples_per_point INTEGER NOT NULL,   -- 1024 (miniwaveform) | 2048 (bigwaveform)
  num_channels INTEGER NOT NULL,
  sample_rate INTEGER NOT NULL,
  total_samples INTEGER NOT NULL,
  point_count INTEGER NOT NULL,
  data BLOB NOT NULL,                   -- pares min/max int8, intercalados por canal
  PRIMARY KEY (track_id, samples_per_point)
);
CREATE INDEX tracks_bpm_idx ON analysis_results(bpm);
CREATE INDEX tracks_key_idx ON analysis_results(key_camelot);
CREATE INDEX tracks_content_hash_idx ON tracks(content_hash);
```

**Identidade por conteudo (regra):** o `path` identifica a *entrada* na
biblioteca; o `content_hash` identifica o *audio*. A chave de cache da
analise e `(content_hash, analyzer_version)` — nao `(path, mtime)`. Consequencia
pratica: mover ou renomear a pasta de musicas **nao** apaga a analise nem
obriga a re-decodificar; apenas atualiza `path`. O `file_mtime_ms` +
`file_size` continuam registrados para detectar *alteracao de conteudo* (o
arquivo foi editado, nao movido), caso em que o hash muda e a analise e
refeita.

- [ ] **Step 5: Testar persistência e upsert**

Usar `INSERT ... ON CONFLICT(path) DO UPDATE`; testar que reprocessar não duplica `tracks` nem `beat_grids` e que a transação rollback remove todos os blobs se um statement falhar.

**Teste adicional (identidade estável):** inserir a faixa em `A/track.mp3`,
remover a linha, reinserir em `B/renamed.mp3` com o **mesmo** `content_hash` e
`analyzer_version` — a analise deve ser **reaproveitada** (nenhum job de
decodificacao novo) e apenas `path` atualizado. Para isso, a consulta de
"ja foi analisada?" e `WHERE content_hash = ? AND analyzer_version = ?`, e nao
por `path`.

- [ ] **Step 6: Commit**

```bash
git add Source/BeatGrid.h Source/BeatGrid.cpp Source/LibraryDatabase.h Source/LibraryDatabase.cpp tests/test_library_database.cpp
git commit -m "feat(db): add track analysis schema and beat grid codec"
```

### Task 3: Migrar a biblioteca XML própria do djdeck para SQLite sem perder a coleção existente

**Files:**
- Modify: `Source/LibraryStore.h/.cpp`, `Source/LibraryDatabase.h/.cpp`, `Source/PlaylistComponent.cpp`
- Test: `tests/test_library_database.cpp`

**Interfaces:**
- Consumes: `juce::Array<Song> LibraryStore::load()`.
- Produces: `int LibraryDatabase::migrateFromXml (const juce::Array<Song>&)`.

- [ ] **Step 1: Escrever teste RED de migração idempotente**

Gerar XML sintético com três faixas, migrar duas vezes e verificar três tracks, nenhum duplicado e status `not_analyzed`.

- [ ] **Step 2: Implementar migração transacional**

Importar path, tamanho, mtime e metadados; marcar `analysis_status='not_analyzed'`. Após commit bem-sucedido, renomear `library.xml` para `library.xml.migrated` sem apagá-lo.

- [ ] **Step 3: Migrar a listagem para o banco**

`PlaylistComponent::loadLibrary()` deve ler `tracks` do banco e usar o cache de metadados, sem iniciar análise. Na importação, ler apenas os metadados leves do TagLib e gravá-los no SQLite. A análise heavy só será submetida depois, pelo comando manual **Verificar / Verificar novamente**.

- [ ] **Step 4: Testar idempotência e fallback**

Se o XML estiver corrompido, abrir o banco vazio sem crash. Se o banco já contiver tracks, não importar novamente o XML.

- [ ] **Step 5: Commit**

```bash
git add Source/LibraryStore.h Source/LibraryStore.cpp Source/LibraryDatabase.h Source/LibraryDatabase.cpp Source/PlaylistComponent.cpp tests/test_library_database.cpp
git commit -m "feat(library): migrate xml collection into sqlite"
```

### Task 4: Definir frontend Log-Mel idêntico ao Beat This!

**Files:**
- Create: `Source/BeatThisFeatureExtractor.h/.cpp`
- Create: `tools/verify_beat_this_onnx.py`
- Create: `tests/data/beat_this_frontend_golden.json`
- Modify: `CMakeLists.txt`
- Test: `tests/test_beat_this_feature.cpp`

**Interfaces:**
- Produces:

```cpp
class BeatThisFeatureExtractor
{
public:
    static constexpr int fftSize = 1024;
    static constexpr int hopSize = 441;
    static constexpr int melBands = 128;
    static constexpr double sampleRate = 22050.0;
    static constexpr int framesPerSecond = 50;

    bool initialise (double inputSampleRate);
    void reset();
    bool pushSamples (const float* mono, int numSamples);
    bool finish();
    using Frame = std::array<float, melBands>;
    const juce::Array<Frame>& getFrames() const;
};
```

- [ ] **Step 1: Escrever testes RED de contrato dimensional**

Validar: 22.050 Hz; uma frame a cada 441 samples; 128 floats por frame; reflection padding de 512 samples; Hann; `log1p(1000*melEnergy)`.

- [ ] **Step 2: Implementar resampler determinístico**

Usar `juce::Interpolators::Lagrange` do JUCE 9 para 44.100→22.050 e 48.000→22.050; manter phase state e `reset()` entre tracks. O Lagrange é portátil, mas não é um filtro anti-alias: o gate cobre determinismo, comprimento, valores finitos, tom abaixo de Nyquist e reset — não uma promessa de rejeição de banda ou equivalência com `soxr` HQ.

- [ ] **Step 3: Implementar STFT e Slaney Mel**

Usar `juce::dsp::FFT` order 10; espectro de magnitude; filtro triangular Slaney; normalização por comprimento da frame; `log1p(1000*x)`.

- [ ] **Step 4: Validar contra vetores Python golden**

`tools/verify_beat_this_onnx.py` deve exportar JSON com frames calculados pelo PyTorch oficial; o teste C++ deve comparar com `max_abs_error < 1e-3` em frames fixos. O script usa `torch==2.8.0`, `torchaudio==2.8.0` e `numpy==2.1.3`, grava `tests/data/beat_this_frontend_golden.json` e inclui no JSON os samples de entrada float32 e os 128 valores das frames primeira, central e final. O teste C++ consome exatamente esses samples, evitando divergência entre dois geradores de fixture.

- [ ] **Step 5: Commit**

```bash
git add Source/BeatThisFeatureExtractor.h Source/BeatThisFeatureExtractor.cpp tests/test_beat_this_feature.cpp tests/data/beat_this_frontend_golden.json tools/verify_beat_this_onnx.py CMakeLists.txt
git commit -m "feat(analysis): add beat this log mel frontend"
```

### Task 5: Integrar ONNX Runtime e pós-processamento Beat This!

**Files:**
- Create: `Source/BeatThisDetector.h/.cpp`, `tools/export_beat_this_onnx.py`, `models/manifest.json`
- Modify: `CMakeLists.txt`
- Test: `tests/test_beat_this_feature.cpp`

**Interfaces:**
- Produces:

```cpp
struct BeatDetection
{
    juce::Array<double> beatTimes;
    juce::Array<double> downbeatTimes;
    double bpm = 0.0;
    double confidence = 0.0;
    bool valid = false;
};

class BeatThisDetector
{
public:
    explicit BeatThisDetector (const juce::File& modelFile);
    bool isReady() const;
    BeatDetection detect (const juce::Array<juce::FloatVectorElement::Ptr>& frames);
};
```

- [ ] **Step 1: Exportar modelo versionado**

Fixar checkpoint `small0`, URL e SHA-256 em `models/manifest.json`; exportar opset compatível com ONNX Runtime 1.32.0; registrar hashes do `.onnx` final.

- [ ] **Step 2: Integrar ONNX Runtime no CMake**

Usar release oficial `v1.32.0` com URL e hash fixados; configurar `SetIntraOpNumThreads(1)`, `SetInterOpNumThreads(1)`, `ORT_ENABLE_ALL`; copiar a DLL para a pasta do artefacto e do teste.

**`SetIntraOpNumThreads(1)` e obrigatorio para o requisito de determinismo**
que a Task 9 testa ("duas execucoes do mesmo arquivo devem produzir os mesmos
campos numericos"): com mais de uma thread intra-op, o particionamento das
tensors pode variar entre execucoes e os logits podem divergir na ultima
bit, o que muda o resultado do threshold e, portanto, a grade. Uma thread
intra-op deixa a inferencia deterministica; o custo e irrelevante porque a
analise e offline (na importacao da biblioteca), nao em tempo real.

- [ ] **Step 3: Escrever teste RED de assinatura do modelo**

Consultar `Session::GetInputCount`, nomes e shapes; falhar se não houver exatamente uma entrada `[1,T,128]` e saídas beat/downbeat `[1,T]`.

- [ ] **Step 4: Implementar inferência em chunks**

Dividir em 1500 frames, borda 6, agregação `keep_first`; não alocar o tensor de entrada maior que o chunk + bordas.

- [ ] **Step 5: Implementar pós-processamento exato**

Pico local em janela ±3 frames, logit > 0, deduplicação de picos adjacentes, converter frame→segundo a 50 fps e mover downbeat ao beat mais próximo.

- [ ] **Step 6: Calcular BPM global e confiança**

Gerar candidatos `60/(Δt)`, testar aliases ×2 e ÷2, escolher pico de histograma logarítmico e penalizar ambiguidade de oitava. Salvar candidatos para diagnóstico.

- [ ] **Step 7: Validar paridade com Python**

Beat/downbeat de referência devem coincidir dentro de 20 ms (frame do modelo) em todos os arquivos golden; validar o resultado offline em CPU.

- [ ] **Step 8: Commit**

```bash
git add CMakeLists.txt Source/BeatThisDetector.h Source/BeatThisDetector.cpp tools/export_beat_this_onnx.py models/manifest.json tests/test_beat_this_feature.cpp
git commit -m "feat(analysis): add beat this onnx detector"
```

### Task 6: Implementar Linear/Dynamic e edição persistente

**Files:**
- Modify: `Source/BeatGrid.h/.cpp`, `Source/LibraryDatabase.h/.cpp`
- Test: `tests/test_beat_grid.cpp`, `tests/test_library_database.cpp`

**Interfaces:**
- Consumes: `BeatGrid detected_grid`, `BeatGrid active_grid`.
- Produces:

```cpp
BeatGrid makeLinearGrid (const BeatGrid& detected, double bpm);
BeatGrid makeDynamicGrid (const BeatGrid& detected);
void nudgeGrid (BeatGrid&, int64 deltaMs);
void shiftDownbeat (BeatGrid&, int beats);
void doubleBpm (BeatGrid&);
void halfBpm (BeatGrid&);
```

- [ ] **Step 1: Escrever testes RED das operações DJUCED**

Set downbeat, nudge global, shift downbeat sem mover grid, ×2/÷2, alternância Linear/Dynamic e preservação da edição após recarregar do banco.

- [ ] **Step 2: Implementar sem mutar o resultado detectado**

`detected_grid` é imutável. `active_grid` é a revisão efetiva. Ao reanalisar, atualizar `detected_grid`; manter `active_grid` se `source=userEdited`, caso contrário regenerar a revisão ativa.

- [ ] **Step 3: Definir semântica Linear**

Usar BPM global e primeiro downbeat detectado como âncora; não presumir que o primeiro beat do arquivo é downbeat.

- [ ] **Step 4: Definir semântica Dynamic**

Usar timestamps ML de beat/downbeat; nudge soma offset a todos; downbeat shift rotaciona flags sem alterar timestamps de beat.

- [ ] **Step 5: Persistir edição atômica**

Gravar `detected_grid` e `active_grid` na mesma transação `beat_grids`.

- [ ] **Step 6: Commit**

```bash
git add Source/BeatGrid.h Source/BeatGrid.cpp Source/LibraryDatabase.h Source/LibraryDatabase.cpp tests/test_beat_grid.cpp tests/test_library_database.cpp
git commit -m "feat(beatgrid): add linear dynamic and editable grids"
```

### Task 7: Criar pipeline de uma decodificação com fallback DSP

> **Correções vinculantes do controller (2026-11-24):**
> - A Task 7 **não cria** `KeyAnalyzer`, `KeyModelSession` nem
>   `tests/test_key_analyzer.cpp`; esses artefatos pertencem à Task 7b. A
>   Task 7 fornece uma seam de observadores para a Task 7b consumir o mesmo
>   stream mono, sem segunda decodificação.
> - “Uma decodificação” significa **uma única travessia sequencial do
>   `AudioFormatReader`**. A leitura separada dos bytes para SHA-256 é uma
>   varredura de hash, não uma segunda decodificação.
> - O frontend Beat This! deve ser convertido para streaming antes de ser
>   conectado à pipeline; ele não pode conservar o PCM integral da faixa.
> - O fallback DSP deve reutilizar um buffer mono limitado (30 s) já
>   decodificado, sem reabrir/reler o arquivo.
> - A waveform persistida usa o formato nativo JUCE `jatm`; o gate universal
>   é `AudioThumbnail::loadFrom()` + render equivalente, com igualdade
>   exata min/max apenas para fixtures WAV PCM. Igualdade byte a byte contra
>   `FileInputSource` não é exigida para readers comprimidos, que podem usar
>   max levels aproximados por frame.
>
> O brief operacional completo está em
> `.superpowers/sdd/2026-11-21_143343-offline-ml-beat-grid-sqlite/task-7-brief.md`.

**Files:**
- Create: `Source/AnalysisResult.h`, `Source/FileHash.h/.cpp`, `Source/TrackAnalysisPipeline.h/.cpp`, `Source/WaveformPeakBuilder.h/.cpp`
- Modify: `Source/BeatThisFeatureExtractor.h/.cpp`, `Source/BeatThisDetector.cpp`, `Source/BpmDetector.h/.cpp`
- Test: `tests/test_analysis_pipeline.cpp`, `tests/test_beat_this_feature.cpp`

**Interfaces:**
- Produces:

```cpp
struct AnalysisResult
{
    int trackId = 0;
    juce::String filePath;
    // Identidade estavel do audio (ver regra de cache na Task 2).
    juce::String contentHash;
    double bpm = 0.0;
    double bpmConfidence = 0.0;
    juce::String bpmSource;
    BeatGrid beatGrid;
    juce::String keyClassical;
    juce::String keyCamelot;
    double keyConfidence = 0.0;
    // Picos de waveform ja no formato nativo do JUCE ("jatm"), prontos para
    // o AudioThumbnail::loadFrom() no ao vivo. Ver "Waveform: duas formas,
    // uma fonte".
    juce::MemoryBlock waveformPeaks;
    int waveformSamplesPerPoint = 1024;
    juce::String error;
};
```

- [ ] **Step 1: Escrever teste RED com reader contador**

Criar reader fake que conta `read()`; pipeline deve abrir e decodificar uma vez. O waveform builder e o feature extractor recebem o mesmo bloco mono.

- [ ] **Step 2: Implementar fan-out por bloco**

Ler 8192 frames stereo; calcular picos originais; fazer downmix; resampling para 22.050; alimentar feature extractor e chroma. Nunca armazenar o PCM completo.

**Calcular o `content_hash` — ATENCAO: o JUCE 9 nao tem classe de hash.**
Verificado em 2026-11-21 no `Builds/_deps/juce-src`: **nao existe**
`juce::SHA256`, `juce::MD5` nem `juce::SHA1` em nenhum modulo (grep por
`SHA256|SHA1|MD5|Hash` em `modules/` = 0 hits, fora do plutovg). Nao escrever
`juce::SHA256` — nao compila.

Duas opcoes reais:

**Opcao A — SHA-256 real (recomendada).** Adicionar uma implementacao
header-only e de dominio publico como `third_party/picosha2/picosha2.h`
(picosha2, OKG Software, dominio publico / Unlicense — ~250 linhas, sem
dependencias) via `FetchContent` ou copia vendorizada. API: `picosha2::hash256_hex_string (bytes, size)`.
Custo: uma varredura extra do arquivo (stream separado de 64 KB em paralelo
a decodificacao), **sem** segunda decodificacao. O hash e do **arquivo**, nao
do PCM decodificado — assim independe do decoder e do formato.

**Opcao B — hash "de identidade" sem crypto (mais simples, aceitavel).**
Compor o hash de `file_size + file_mtime_ms + SHA/CRC dos primeiros 64 KB e
dos ultimos 64 KB`, usando o CRC-32 que ja vem com o zlib vendorizado no
JUCE (`juce_core/zip/zlib/crc32.h`, ja compilado no build). Nao e um hash
criptografico, mas serve como **chave de cache**: a chance de colisao entre
faixas distintas e desprezivel para este uso.

Decisao sugerida: **Opcao A** (picosha2), porque e uma dependencia pequena,
sem licenca copyleft, e dá a garantia de "mesmo conteudo = mesma faixa" sem
excecoes. A Opcao B fica documentada como fallback se a dependencia for
considerada pesada demais.

Em ambos os casos: gravar o hex em `AnalysisResult::contentHash` e registrar o
aviso de dominio publico da picosha2 em um `LICENSES.md` na raiz do projeto
(o mesmo arquivo que recebera o aviso MIT do Signalsmith, na Etapa 1 do plano
de Key Lock).

- [ ] **Step 3: Implementar waveform mipmaps**

Níveis: 256, 1024 e 4096 pontos totais; cada ponto contém min/max `float16` ou `int16` escalado, com schema documentado e teste de erro de quantização.

**Produzir o blob no formato nativo do JUCE ("jatm").** O pico bruto e
util, mas o que o ao vivo consome e o `AudioThumbnail`. O caminho escolhido
e **calcular os picos no fan-out do pipeline e serializar no layout "jatm"**
(ver a subsecao seguinte para o por que):

```cpp
// Source/WaveformPeakBuilder.h
class WaveformPeakBuilder
{
public:
    // Acumula min/max por janela e emite o blob no layout "jatm",
    // pronto para AudioThumbnail::loadFrom() no ao vivo.
    void reset (int samplesPerPoint, int numChannels, double sampleRate,
                int64 totalSamples);

    void addBlock (const juce::AudioBuffer<float>& block, int64 startSample);

    juce::MemoryBlock buildJatmBlock() const;

private:
    struct Peak { int8 minValue, maxValue; };
    std::vector<std::array<Peak, 2>> points;   // por canal
    ...
};
```

O `buildJatmBlock()` escreve o cabecalho e os pares min/max exatamente na
ordem do `saveTo()` do JUCE (ver o layout em "Como o AudioThumbnail calcula
os picos", abaixo).

**Cuidado com `setReader`:** o segundo argumento e o `hashCode` usado pelo
`AudioThumbnailCache` para indexar. Como o cache aqui e descartavel, o
valor nao importa para a corretude do blob — mas **nao** passe `0` num
cache real: dois arquivos com hash 0 colidiria. Use o `content_hash`.

**Como o `AudioThumbnail` calcula os picos (verificado no vendor tree):**
`LevelDataSource::getLevels()` chama
`reader->readMaxLevels (startSample, numSamples, levels, numChannels)`
(`juce_AudioThumbnail.cpp:217`). Ou seja, o thumbnail **nao decodifica por
conta propria** — ele delega os picos ao `AudioFormatReader`, que expoe
`readMaxLevels()` nativamente.

**Consequencia para o pipeline:** se o `AudioFormatReader` que o pipeline ja
usa for **passado ao `AudioThumbnail`**, os picos sao calculados pelo mesmo
reader, **sem uma segunda decodificacao**. O `LevelDataSource` mantem o
reader vivo (`createReader()` so e chamado se `reader == nullptr`).

**CUIDADO — o reader e compartilhado, e o pipeline tambem o le:** o
`LevelDataSource` chama `reader->readMaxLevels()` numa thread de background
(o `TimeSliceThread` do cache), enquanto o pipeline le o mesmo reader na
thread de analise. **`AudioFormatReader` nao e thread-safe** para leitura
concorrente. Duas opcoes:

- **(A) Separar o reader.** O pipeline decodifica uma vez para BPM/grade/key;
  para a waveform, abrir um **segundo reader** do mesmo arquivo e deixá-lo
  exclusivo do `AudioThumbnail`. Isso custa uma segunda decodificacao — o
  que o pipeline de "uma decodificacao" tenta evitar.
- **(B) Calcular os picos no pipeline, sem `AudioThumbnail`.** O pipeline ja
  le os blocos; calcular min/max por janela de 1024 samples durante esse
  fan-out e trivial e **nao custa nada**. Depois, so falta **serializar no
  layout "jatm"** — que e um cabecalho fixo + pares min/max int8.

**A opcao (B) e a recomendada**, porque o pipeline ja tem os samples na
mao e o custo real do `AudioThumbnail` e justamente a decodificacao extra.
O layout "jatm" (verificado em `juce_AudioThumbnail.cpp:662-716`) e:

```
"jatm"            4 bytes
samplesPerThumbSample   int32
totalSamples             int64
numSamplesFinished       int64
numThumbnailSamples      int32
numChannels              int32
sampleRate               int32
reservado                2 x int64  (16 bytes)
[min int8, max int8] x numChannels, por ponto thumbnail
```

**O `numSamplesFinished` deve ser igual a `totalSamples`** (audio inteiro
processado) — e o que faz `isFullyLoaded()` returning verdadeiro e evita
que o thumbnail tente continuar lendo.

**Teste que fecha o formato:** gerar o blob a mao (opcao B) e comparar
**byte a byte** com o `saveTo()` de um `AudioThumbnail` alimentado pelo
mesmo audio. Se os bytes baterem, o formato esta certo. Esse teste e o
**portao**: sem ele, um erro de layout so apareceria como waveform
corrompida no ao vivo.

**Nivel a persistir:** apenas **1024** (`waveformSamplesPerPoint` no
`AnalysisResult`). O nivel 2048 da bigwaveform e derivado por agregacao
(min de min, max de max — exato). Persistir os dois dobraria o blob sem
beneficio.

**Teste RED (`tests/test_analysis_pipeline.cpp`):**
- Gerar o blob de um audio de 3 s com 1 kHz e verificar que
  `AudioThumbnail::loadFrom()` restaura `getTotalLength()` (3,0 s +/− 1
  sample), `getNumChannels()` e `getNumSamplesFinished() == totalSamples`.
- O numero de picos deve ser `ceil(totalSamples / 1024) + 1`.

#### Waveform: duas formas, uma fonte (VERIFICADO no código do app)

Escopo: **duas** formas de waveform ao vivo — a `bigwaveform` (janela
rolante) e a `miniwaveform` (faixa inteira). A previa na biblioteca fica
**fora** deste escopo.

O app tem **dois** lugares que precisam de onda, e hoje **cada um decodifica
o arquivo por conta propria**:

| consumidor | componente | geometria | `samplesPerThumbSample` | fonte hoje |
|---|---|---|---|---|
| deck (onda rolante, 30 s) | `BigWaveformComponent` | 1452 x 71 px | **2048** | `juce::AudioThumbnail` + `FileInputSource` |
| deck (faixa inteira) | `MiniWaveformComponent` | 670 x 34 px | **1024** | `juce::AudioThumbnail` + `FileInputSource` |

**O problema que este passo resolve (verificado no codigo):** hoje o grafico
e **calculado no ao vivo**. Cada `AudioThumbnail` com `FileInputSource` abre
o arquivo e **decodifica o audio inteiro** numa background thread so para
extrair os picos. Trocar de faixa dispara **duas decodificacoes completas**
(uma por componente). O `AudioThumbnailCache` so evita o trabalho na
**segunda** execucao do mesmo arquivo, e e indexado pelo `hashCode` do
arquivo — nao pela resolucao.

Resultado no app: enquanto o thumbnail "enche", a onda **nao aparece** (ou
aparece em parte), o disco e a CPU ficam ocupados, e trocar de faixa
repetidamente produz grafico atrasado e travamento.

**Achado que habilita a solucao:** `juce::AudioThumbnail` tem `saveTo()` e
`loadFrom()` **publicos** (`juce_AudioThumbnail.h:142,149`), e o formato
serializado (`"jatm"`) grava exatamente os pares min/max dos niveis, mais
`totalSamples`, `numChannels`, `sampleRate` e `numSamplesFinished`. O
`loadFrom()` restaura `totalSamples`/`sampleRate`, entao
`getTotalLength()` volta a funcionar **sem decodificar o audio**.

Consequencia: os picos sao **persistidos no SQLite** na importacao e
recarregados no `AudioThumbnail` via `loadFrom()`. No ao vivo, trocar de
faixa vira **uma leitura de blob** — o grafico ja nasce pronto, sem
decodificacao, sem espera e sem trabalho de disco.

**Resolucoes a persistir** (uma por consumidor; `samples_per_point` e fixo,
independente da duracao):

| `samples_per_point` | ms/ponto @44.1k | quem usa |
|---|---|---|
| 1024 | 23,2 ms | `MiniWaveformComponent` (deck, faixa inteira) |
| 2048 | 46,4 ms | `BigWaveformComponent` (janela rolante de 30 s) |

**Por que 2048 serve para a bigwaveform:** a janela e de 30 s em 1452 px, ou
seja, **911 amostras por pixel** — e o thumbnail usa 2048, ou seja, ~2,2
pontos por pixel. Ha folga; nao ha aliasing visivel.

**Por que 1024 serve para a miniwaveform:** faixa inteira (6 min) em 670 px
= 23.696 amostras/px; o nivel de 1024 da 15.504 pontos para 670 px, ~23
pontos/px. Sobra.

**Como o dado do banco vira as duas formas:** nao e preciso guardar dois
formatos. O nivel **mais fino** (1024) contem os pares min/max de 1024
amostras; o nivel 2048 e a **agregacao** desse nivel (min de min, max de max
— a agregacao de min/max e exata, nao perde picos). Ou seja: **guardar so o
nivel de 1024 e derivar o 2048** em memoria, no carregamento.

Isso simplifica o schema: a tabela `waveform_levels` com
`samples_per_point = 1024` por faixa basta, e o 2048 e derivado. A tabela
`waveform_mipmaps` foi **removida** do schema: com apenas duas formas no
deck, ela nao tinha uso — e um schema com tabela morta e prescription de
trabalho que ninguem vai fazer.

**Cuidado com `int8`:** o `MinMaxValue` do JUCE guarda min/max em **int8**
(valores -127..127), nao int16. Se o schema guarda int16, a conversao
precisa ser explicita (escalar por 127 e arredondar), e o erro de
quantizacao testado no Step 3 deve ser medido contra esse limite de 8 bits
— nao contra int16.

- [ ] **Step 4: Preparar a seam para KeyNet (implementação na Task 7b)**

A `TrackAnalysisPipeline` expõe um observador de bloco que recebe o mesmo
mono decodificado. A Task 7b conecta o `KeyAnalyzer` nesse observador; a
Task 7 **não implementa** o detector de tom e **não** exige que o KeyNet
receba a faixa inteira em memória.

O contrato definitivo do `KeyAnalyzer` está na Task 7b: janelas de no máximo
60 s a 44.100 Hz, 50% de sobreposição, cauda final curta e agregação
ponderada pelo número de samples válidos.

- [ ] **Step 5: Integrar fallback DSP**

Se ONNX não estiver instalado, o modelo falhar ou produzir menos de dois beats, usar `BpmDetector::estimate` e marcar `bpmSource="fallback_dsp"`; nunca falhar a verificação manual por causa do ML.

- [ ] **Step 6: Testar cancelamento e determinismo**

Cancelar no meio deve persistir status `cancelled`/nova tentativa, sem blobs parciais; duas execuções do mesmo arquivo devem produzir os mesmos campos numéricos.

- [ ] **Step 7: Commit**

```bash
git add Source/AnalysisResult.h Source/TrackAnalysisPipeline.h Source/TrackAnalysisPipeline.cpp Source/WaveformPeakBuilder.h Source/WaveformPeakBuilder.cpp Source/KeyAnalyzer.h Source/KeyAnalyzer.cpp Source/BpmDetector.h Source/BpmDetector.cpp tests/test_analysis_pipeline.cpp tests/test_key_analyzer.cpp
git commit -m "feat(analysis): add one decode offline analysis pipeline"
```

### Task 7b: Implementar deteccao de tom offline (KeyNet via ONNX Runtime)

> **Correção vinculante do controller (2026-11-24):** o KeyNet é executado
> por janelas de no máximo 60 s a 44.100 Hz, com 50% de sobreposição e uma
> janela final curta. As probabilidades das janelas são agregadas por média
> ponderada pelo número de samples válidos. O detector **não** recebe nem
> retém a faixa inteira; isso violaria o limite de memória da pipeline de uma
> única decodificação. O brief operacional completo está em
> `.superpowers/sdd/2026-11-21_143343-offline-ml-beat-grid-sqlite/task-7b-brief.md`.

**Por que esta task existe:** o app **nao tem detector de tom hoje**.
Verificado em 2026-11-22 no `Source/`: grep por
`chroma|Chroma|Krumhansl|keyDetection|detectKey|tonal` = **0 hits** (o
unico hit e um comentario). O `CamelotKeyComponent` existente **apenas
converte uma tag em badge** — ele nunca detecta nada. A Task 11 corrige a
tabela Camelot, mas **corrigir o conversor nao cria o detector**.

O Step 4 da Task 7 (duas linhas: "Chroma 12 bins, templates 24,
correlacao de cosseno") e um resumo, nao uma especificacao executavel.
Esta task e a especificacao.

**Files:**
- Create: `Source/KeyAnalyzer.h/.cpp`, `Source/KeyModelSession.h/.cpp`
- Modify: `CMakeLists.txt` (vendorizar o modelo + registro do aviso de licenca)
- Test: `tests/test_key_analyzer.cpp`

**Interfaces:**
- Produces:

```cpp
// Source/KeyModelSession.h
// Sessao ONNX do KeyNet, carregada UMA vez e compartilhada.
//
// Nao usar juce::AudioFormatManager nem qualquer coisa do JUCE aqui: a
// sessao e um objeto ONNX Runtime (Ort::Session), que e thread-safe para
// inferencia concorrente, mas o preprocessamento NAO e — cada job precisa
// do seu proprio buffer.
class KeyModelSession
{
public:
    // Carrega o modelo embutido nos recursos do binario. Chamar uma vez.
    static KeyModelSession& get();

    bool isReady() const;
    juce::String getLastError() const;

    // Roda a inferencia sobre o audio mono ja na taxa do modelo.
    // `mono` deve estar a 44.100 Hz (ver o contrato do modelo).
    bool detect (const juce::AudioBuffer<float>& mono44100,
                 juce::Array<float>& probabilitiesOut);
};

// Source/KeyAnalyzer.h
struct KeyAnalysisResult
{
    juce::String classical;    // "C major", "A minor"
    juce::String camelot;      // "8B", "8A"
    float confidence = 0.0f;   // softmax do argmax
    float margin = 0.0f;       // top1 - top2
    bool ambiguous = false;    // margem pequena -> "tom incerto"
};

class KeyAnalyzer
{
public:
    // Analisa a faixa inteira a partir do sinal mono a 44.100 Hz.
    static KeyAnalysisResult analyse (const juce::AudioBuffer<float>& mono44100);

    // Converte o indice 0..23 da rede na notacao classica e no Camelot.
    // O mapa de 24 entradas vem do config.json do export ONNX — NAO
    // inventar: a ordem das classes e definida pelo treino.
    static juce::String classIndexToCamelot (int index);
    static juce::String classIndexToClassical (int index);
};
```

**Algoritmo ESCOLHIDO: KeyNet (OpenKeyScan) via ONNX Runtime.**

A deteccao de tom por ML **nao e apenas uma alternativa** ao chroma+templates:
e a opcao escolhida, porque (a) o modelo e treinado no **GiantSteps**, que
e justamente um dataset de **musica de DJ**, e (b) a licencia permite uso
comercial. Ver "Licenca: o que foi descartado e por que" abaixo.

**Contrato do modelo (VERIFICADO no codigo do upstream, 2026-11-22):**

Fonte: `rekordcloud/openkeyscan-analyzer` (MIT), arquivos
`preprocess_data.py` e `openkeyscan_analyzer_server.py`.

```
audio mono 44.100 Hz
  -> CQT: n_bins=105, bins_per_octave=24, fmin=65 Hz, hop_length=8820
  -> spec = abs(cqt)                    # so magnitude
  -> spec = log1p(spec)                 # compressao de faixa dinamica
  -> KeyNet (9 convolucoes + GlobalAvgPool)
  -> [24] logitos  -> softmax -> 24 probabilidades
  -> argmax = indice da classe (0..23)
```

**Parametros derivados do upstream (nao inventar):**

| parametro | valor | origem |
|---|---|---|
| taxa de amostragem | 44.100 Hz | `preprocess_data.py:113` |
| `n_bins` | 105 | `preprocess_data.py:114` |
| `hop_length` | 8820 (~0,2 s, ~5 frames/s) | `preprocess_data.py:115` |
| `bins_per_octave` | 24 | `preprocess_data.py:186` |
| `fmin` | 65 Hz | `preprocess_data.py:187` |
| compressao | `log1p(abs(cqt))` | `preprocess_data.py:189-190` |
| classes | 24 (12 maiores + 12 menores) | `model.py:62` |
| checkpoint | `checkpoints/openkeyscan3.pt` | `openkeyscan_analyzer_server.py:311` |

**O CQT e o ponto caro.** O JUCE 9 **nao tem CQT** — so FFT
(`juce::dsp::FFT`, que em JUCE 9 e construida por **ordem**, nao por
tamanho: `FFT (int order)`, com `2^order` pontos). CQT por FFT direto exige
o kernel do filtro em cada frequencia.

**Duas opcoes para o CQT (decisao na Task 7b Step 1):**

- **(A) Exportar o modelo inteiro em ONNX, com o CQT dentro do grafo.**
  E o que o export do `musetric/skey-onnx` faz (VQT harmonica embutida).
  Se o mesmo valer para o OpenKeyScan, o C++ so precisa **decodificar o
  audio e alimentar o tensor** — nenhuma implementacao de CQT em C++.
  **Preferir esta opcao.**
- **(B) Implementar o CQT em C++** sobre `juce::dsp::FFT`. Custo: ~200
  linhas e um **teste de paridade** contra `librosa.cqt` (vetores golden).
  So usar se (A) for imposible.

**Se o modelo for exportado em ONNX com o CQT embutido, o tensor de entrada
e o audio cru**, e o passo 2 (feature extraction) acontece dentro do grafo.
O `config.json` do export define: taxa, mono/peak-normalize, e o
`keyMap` de 24 entradas — **copiar esse `keyMap` para o codigo C++** (o
indice do argmax so significa alguma coisa com ele).

**Saida do detector (contrato com o resto do app):**

```cpp
struct KeyAnalysisResult
{
    juce::String classical;    // "C major", "A minor"
    juce::String camelot;      // "8B", "8A"
    float confidence = 0.0f;   // softmax do argmax
    float margin = 0.0f;       // top1 - top2
    bool ambiguous = false;    // margem pequena -> "tom incerto"
};
```

**Agregacao temporal:** o KeyNet faz **GlobalAvgPool** — a entrada e a
faixa INTEIRA e a saida e **um** tom para a faixa. Nao hamajuste de tempo.
Se a deteccao for feita por **janelas** (recomendado para faixas longas),
agregar as saidas com **voto ponderado pela confianca** de cada janela, e
nao com a moda simples — a moda ignora a confianca.

**Analise parcial (otimizacao):** para faixas longas, analisar o "miolo"
e pular a intro. O upstream usa `hop_length=8820` e o pooling global, entao
a faixa inteira ja e barata em tempo de modelo; o custo dominante e o
**CQT**. Se o tempo for problema, analisar janelas de 60 s a partir de
~15% da faixa.

**Licenca: o que foi descartado e por que (VERIFICADO no fonte, 2026-11-22):**

| modelo / biblioteca | licenca (verificada no fonte, 2026-11-22) | veredito |
|---|---|---|
| **OpenKeyScan / KeyNet** (`rekordcloud/openkeyscan-analyzer`) | **MIT** — `LICENSE` (Copyright (c) 2025 Alexander Sommer), com os checkpoints (`keynet.pt`, `openkeyscan2.pt`, `openkeyscan3.pt`) **dentro do repo** sob a mesma licenca | **ADOTADO** |
| **S-KEY** (`deezer/skey`) | codigo MIT, mas os **pesos** tem restricao explicita (ver abaixo) | **DESCARTADO** |
| **KeyFinder 3.0** (`ifeelvoid/keyfinder`) | codigo **MIT**, mas os **pesos** sao **CC BY-SA 4.0** (ver abaixo) | **DESCARTADO** |
| libkeyfinder | GPLv3 | descartado (produto comercial) |
| **Essentia** (`MTG/essentia`) | **AGPL-3.0** (verificado em `COPYING.txt`: "GNU AFFERO GENERAL PUBLIC LICENSE") | descartado |
| **QM Vamp Plugins** (`c4dm/qm-vamp-plugins`) — tem `KeyDetect.cpp`, um key estimator | **GPL-2.0** (verificado via API do GitHub) | descartado |
| madmom / md_beat_this | CC BY-NC-SA / CC BY-NC 4.0 | descartado (nao-comercial) |

**KeyFinder 3.0 (`ifeelvoid/keyfinder`) — descartado, por doez motivos
verificados no fonte (2026-11-22).** Vale registrar porque e o repositorio
de deteccao de tom mais "parecido com o djdeck" que existe hoje (app DJ +
plugin VST3 em JUCE + deteccao de key **e** BPM):

1. **LICENCA DOS PESOS: CC BY-SA 4.0.** O `LICENSE` do repo e MIT, mas o
   `packaging/CREDITS.txt` e o cabecalho de `KeyFinderVST/Source/KeyModelWeights.h`
   dizem, sem ambiguidade:
   *"The derived weights are offered under the same CC BY-SA 4.0 terms"*,
   derivados das anotacoes **GiantSteps+ v2** (Zenodo 4153506) e
   **GiantSteps-MTG** (Zenodo 1101082). CC BY-SA 4.0 e **copyleft**: embutir
   esses pesos num produto comercial fechado obriga a licenciar o produto
   sob CC BY-SA 4.0. **Descartado.** (E o mesmo dataset GiantSteps, o que
   torna a comparacao de precisao legitima — ver abaixo.)
2. **PRECISAO MENOR que o KeyNet.** O proprio repo do KeyFinder mediu 4
   detectores no **mesmo corpus** (GiantSteps+ v2, 600 gravacoes, 378
   labels elegiveis — `docs/briefs/0004-public-key-challenge/handoff.md`):

   | detector | correct (holdout 63) | correct (validation 85) | weighted MIREX |
   |---|---|---|---|
   | KeyFinder anterior (templates) | 26/63 (41,3%) | 29/85 (34,1%) | — |
   | **KeyFinder 3.0 (modelo novo)** | **32/63 (50,8%)** | 38/85 (44,7%) | — |
   | Librosa CQT + Krumhansl-Schmuckler | 35/63 (55,6%) | 52/85 (61,2%) | — |
   | Essentia `bgate` | **50/63 (79,4%)** | 64/85 (75,3%) | — |
   | **KeyNet / openkeyscan3 (nosso)** | — | — | **79,00%** (correct **73,46%**) |

   O `CLAUDE.md` do OpenKeyScan reporta, com o **mesmo** dataset de avaliacao
   (GiantSteps Key) e o **mesmo** protocolo MIREX:
   `keynet.pt` -> weighted **73,51%**, correct **66,72%**;
   `openkeyscan3.pt` -> weighted **79,00%**, correct **73,46%**.
   **O KeyNet supera o KeyFinder 3.0 por ~23 pontos percentuais de tom exato**
   (73,46% vs 50,79%) no mesmo corpus. Alem disso o Essentia — que e AGPL —
   bate o KeyFinder, o que mostra que o modelo do KeyFinder **nao** e o
   melhor em software livre: e o *template* Krumhansl puro que ja o supera.
3. **Nao ha como compilar no Windows.** O engine principal e **Swift**
   (`Sources/KeyFinderEngine`, `Package.swift`, `swift test`), e o app
   desktop e **macOS-only** (`macOS 12+`, Xcode, `build-app.sh`). A porta C++
   existe (`KeyFinderVST/Source/KeyDetector.cpp`, `BPMDetector.cpp`), mas e
   **JUCE 8** com `#include <JuceHeader.h>` (removido no JUCE 9) e o
   `AnalysisAudio.mm` (Objective-C++) depende de `AVAudioConverter` — **sem
   equivalente no Windows** sem reescrever o resampler. Exige tambem
   `AnalysisAudio::analysisRate = 22050 Hz` e um mono a 22.05 kHz.
4. **O `ACCURACY.md` deles e honesto e aproveitavel.** Retiram as antigas
   alegacoes de "90–95%" por falta de corpus reproduzivel — e exatamente a
   disciplina de "medir, nao afirmar" que este plano segue.

**O que FOI aproveitado do KeyFinder:**
- **A arquitetura de referencia**: `KeyDetector` (C++ puro, sem ONNX, sem
  runtime de ML) + `BPMDetector` + `AnalysisAudio` separados, com
  `AnalysisCancellation` para cancelar em thread de fundo.
- **O `tools/free-key-benchmark/benchmark.py`**: um CLI de benchmark de key
  detection com **hash SHA-256 de cada gravacao**, `sourceUnchanged`,
  cobertura de 100% e separacao `development`/`train`/`validation`/`test`.
  E a referencia de como um benchmark honesto deve ser escrito — e o modelo
  para o **gate de precisao** da Task 7b (ver abaixo).
- **A idea de `learned50`**: perfis de tonalidade aprendidos do GiantSteps
  (50% mediana empirica + 50% Krumhansl normalizado) em vez dos perfis
  classicos. **E o plano B** da Task 7b, se o ONNX nao funcionar.

**Nota sobre documentacao generica que recomenda Essentia/VAMP/Krumhansl:**
a maioria dos guias "serios" de deteccao de tom em JUCE recomenda Essentia,
VAMP ou Krumhansl-Schmuckler. **Todas as tres sao inviaveis aqui**: as duas
primeiras por licenca copyleft (AGPL-3.0 e GPL-2.0, verificadas acima), e a
terceira por ser o metodo de template (~72% de acerto), inferior a rede
neural ja adotada. **O Krumhansl-Schmuckler e o plano B**, nao o plano A —
util se o ONNX nao funcionar, e e implementado em ~200 linhas com
`juce::dsp::FFT` (mas exige escolher um perfil: `shaath`, `bgate`,
`krumhansl`...).

**O caso do S-KEY vale ser registrado, porque e uma armadilha silenciosa:**
o `LICENSE` do repo e MIT **puro**, e o card do HuggingFace
(`musetric/skey-onnx`) afirma "MIT, inherited from the upstream weights" e
"MIT License" — **mas** o `README.md` do upstream diz, literalmente:

> "The MIT license **does not apply** to the model weights in skey.pt. You
> may use the model weights only for non-commercial research purposes."

O card do HuggingFace esta **errado** quanto aos pesos. Um produto comercial
que embeddedesse esses pesos violaria a licenca — e a leitura ingenua do
card nao revelaria isso. **Regra: sempre ler o README do upstream, nunca o
card do redistribuidor.**

**Por que o OpenKeyScan e a escolha certa aqui:**
1. **Licenca limpa** — MIT cobre codigo **e** pesos, verificado no fonte.
2. **Treinado para o caso de uso** — GiantSteps (dataset de musica de DJ),
   e o `README` documenta que o output ja vem em **Camelot**, Open Key e
   notacao classica — exatamente o que o badge precisa.
3. **Sem dependencia de Python em producao** — ONNX Runtime em C++.

**Perfil de tonalidade — NAO SE APLICA a esta opcao.** O plano anterior
(que resolvia por chroma+templates) exigia escolher um perfil
(`shaath`, `bgate`, `krumhansl`...). Com KeyNet, o perfil **esta no modelo
treinado** — nao ha parametro a escolher. Isso elimina uma decisao e uma
fonte de variacao entre execucoes.

**Medicao de acerto (portao da task):** o detector so esta pronto quando
houver um numero **reproduzivel**. Metodo: usar um manifesto neutro e
versionado do proprio djdeck (CSV ou JSON), com `path`, `content_hash` e
ground truth rotulado por humano. O benchmark **nao** depende de exportar ou
importar biblioteca de software de DJ. Medir e reportar:
- **acerto exato** (nota + modo + Camelot);
- separado: **mode-flip** (C maior vs A menor), **relativo**, **quinta
  justa** — sao erros diferentes, com correcoes diferentes;
- o caso **"sem key"** (ruido branco) precisa ter teste proprio: sem ele,
  o detector sempre devolve alguma coisa e a confianca e meaningless.

**Regra de honestidade do benchmark (licao do KeyFinder):** um numero de
precisao so vale se o **corpus, os labels e os outputs** forem
reproduziveis. O `ACCURACY.md` do KeyFinder retirou publicamente as antigas
alegacoes de "90–95%" exatamente por isso ("lacked a reproducible corpus,
labels or saved outputs") e o `tools/free-key-benchmark/benchmark.py` deles
e o modelo. Para esta task:

1. Cada faixa de teste e identificada por **`content_hash` + `path`** (nao
   so pelo path — ver regra 78 da skill), e o hash e reconferido **depois**
   da analise: se mudou, o resultado e descartado.
2. **Cobertura de 100%**: todas as faixas do corpus sao tentadas. Falha de
   decodificacao e **contada** (nao e silently excluida) — senão o numero
   fica otimista.
3. **Corpus separado do treino**: as faixas de teste nao podem ter
   participate do ajuste. Registrar a separacao.
4. **Numero de referencia publicavel:** para a primeira medicao, comparar
   com o **baseline ja publicado** do OpenKeyScan no mesmo protocolo MIREX
   (`openkeyscan3.pt`: weighted **79,00%**, correct **73,46%** no GiantSteps
   Key). Se o port C++/ONNX ficar **claramente abaixo** (ex.: < 65% correct),
   o port esta com erro de entrada (CQT, normalizacao ou slicing) — **nao**
   e o modelo que esta ruim, e o port que esta errado. Esse numero e o
   **controle negativo** da task: um port que da 50% quando o upstream da
   73% tem bug no contrato de entrada.

   Cuidado: o GiantSteps Key (604 excerpts de 2 min, MIREX) e o
   **GiantSteps+ v2** (faixas inteiras) sao **corpos diferentes**, com
   protocolos diferentes. Nao comparar os dois numeros diretamente — o
   `openkeyscan3.pt` foi medido no GiantSteps Key; o corpus do djdeck deve
   ser **rotulado por um humano** em um manifesto neutro do proprio djdeck, e o
   **numero do modelo vem do upstream** como referencia de ordem de
   grandeza, nao como alvo identico.

**Testes RED (minimo):**
1. **Ground truth sintetico**: C maior (notas C E G) e A menor (A C E)
   -> o detector deve devolver a tonica correta.
2. **Ruido branco** -> `confidence` baixa; o detector pode devolver algo,
   mas **nao** pode ter confianca alta.
3. **Round-trip da tabela Camelot**: `nota/modo -> Camelot -> nota/modo`
   nas **24** entradas. Ver a armadilha da Task 11: a tabela atual do app
   tem so **12** entradas (6 numeros x A/B) e resolve a tonica para o
   codigo **errado** (C maior vira "6A" em vez de "8B").
4. **Aliases**: `C#`/`Db`, `F#`/`Gb`, com e sem sufixo `m`/`maj`.
5. **Determinismo**: dois runs sobre o mesmo audio produzem o mesmo
   resultado.

**Onde o resultado vai:**
`AnalysisResult::keyClassical/keyCamelot/keyConfidence` -> colunas
`analysis_results.key_classical/key_camelot/key_confidence` (ja no
schema da Task 2). O badge do deck recebe via a Task 9 (propagacao).

**ESCOPO: so KEY (tom), NAO CHORDS (acordes).** Verificado em 2026-11-22:
grep por `chord|acorde` em `Source/` = **0 hits**, e o mesmo grep em
`docs/` = **0 hits**. Nem o app, nem o roadmap, nem os planos pedem acordes.

A distincao importa porque a literatura as mistura:

| | **key (tom)** | **chord (acorde)** |
|---|---|---|
| o que e | a tonalidade da faixa (1 valor) | a progressao ao longo do tempo (muitos valores) |
| saida | 1 de 24 classes | sequencia com marca de tempo |
| para que serve no djdeck | **Camelot / Harmonic Mixing** (badge) | timeline de acordes (DJUCED-style) |
| modelo | KeyNet (GlobalAvgPool) | precisa de modelo **por frame** |

O **KeyNet resolve so o key** — e e isso que o app precisa. A deteccao de
acordes e um **projeto separado**, muito maior (precisa de separacao de
stems ou de um modelo chord-per-frame, alem de uma timeline editavel).
**Nao tentar encaixar acordes nesta task.** Se o necessidade surgir, e uma
`Task 13` nova, com o mesmo padrao: offline, persistido, e um modelo
**por frame** — nao o KeyNet.

**Nao confundir com o que ja existe:**
- `CamelotKeyComponent` = **badge + conversor**. Corrige-lo e a Task 11.
- `Source/KeyAnalyzer` = **detector**. Nao existe ainda.
- A **tag** do arquivo (`tagged_key`) tem prioridade sobre a deteccao:
  se o arquivo ja tem `INITIALKEY`, use a tag e marque a origem
  (`key_source = "tag"`); so detete quando nao houver tag
  (`key_source = "detected"`). Sem isso, o app reescreve tags corretas com
  deteccao pior.

**Ordem de implementacao dentro da task:**
1. **Exportar o KeyNet para ONNX com o CQT embutido** (Step 1) — ou
   implementar o CQT em C++ (opcao B). Decisao que define o resto.
2. `KeyModelSession` — carregar o modelo e rodar a inferencia (Step 2).
3. `KeyAnalyzer` — mapear as 24 saidas para classico + Camelot (Step 3).
4. **Medicao de acerto com ground truth** (Step 4) — **portao**.
5. Corrigir a tabela Camelot (Task 11) e ligar no pipeline (Step 5).
6. Commit (Step 6).

---

### Task 8: Criar AnalysisService e persistência transacional

> **Pre-requisito herdado da Task 2:** a persistencia usa
> `(content_hash, analyzer_version)` como chave de cache, e nao
> `(path, mtime)`. O `content_hash` e calculado na Task 7 e chega aqui em
> `AnalysisResult::contentHash`.

**Files:**
- Create: `Source/AnalysisService.h/.cpp`
- Modify: `Source/LibraryDatabase.h/.cpp`, `Source/PlaylistComponent.h/.cpp`, `Source/LibraryComponent.h/.cpp`, `Source/MainComponent.h/.cpp`
- Test: `tests/test_analysis_pipeline.cpp`, `tests/test_library_database.cpp`, `tests/test_playlist_component.cpp`

**Interfaces:**
- Produces:

```cpp
class AnalysisService : private juce::ThreadPool
{
public:
    // Conexao SQLite propria no worker, apontando para o mesmo arquivo da GUI.
    explicit AnalysisService (const juce::File& databaseFile);
    ~AnalysisService();
    void submit (int64 trackId, const juce::File&, const juce::String& absolutePath);
    void cancel (int64 trackId);
    void setCompletionCallback (std::function<void (const AnalysisResult&)>);
};
```

- [ ] **Step 1: Escrever teste RED de fila e callback**

Submeter duas faixas; a primeira deve iniciar, a segunda esperar; callback deve chegar na message thread.

- [ ] **Step 2: Implementar pool de uma worker**

Uma worker evita oversubscription do ONNX Runtime e mantém previsibilidade; jobs podem ser cancelados por `std::atomic<bool>`.

- [ ] **Step 3: Persistir tudo em uma transação**

Gravar `analysis_results`, `beat_grids` e `waveform_levels` juntos; se qualquer blob falhar, rollback completo e `analysis_status='failed'`. Na mesma transação, substituir no registro da faixa o BPM/key efetivos antes gravados pelos valores detectados válidos. As tags do arquivo não são reescritas; se uma detecção for inválida, o valor anterior é preservado.

- [ ] **Step 4: Atualizar cache key**

Reutilizar quando `file_size`, `file_mtime_ms`, `analyzer_version` e `model_version` coincidirem; reanálise manual limpa apenas `detected_grid`, preservando `active_grid` manual.

- [ ] **Step 5: Integrar comando manual de verificação**

`PlaylistComponent` deve inserir/atualizar o track e salvar imediatamente, mas **nunca submeter análise na importação ou reabertura**. Remover `BpmDetectionJob` e `bpmPool` duplicados. No menu de contexto da faixa, adicionar **Verificar** para faixa `not_analyzed`/`failed`/`cancelled` e **Verificar novamente** para faixa já `done`; somente esse comando explícito atualiza o status para `queued` e submete o job ao `AnalysisService`. A ação deve operar na faixa clicada com o botão direito.

`MainComponent` possui a conexão GUI do `LibraryDatabase`; `PlaylistComponent` a recebe por referência. `AnalysisService` abre uma conexão separada para o mesmo arquivo e usa-a na worker, de modo que uma transação do worker só fique visível para a GUI após COMMIT.

- [ ] **Step 6: Aplicar as colunas exatas da playlist**

A tabela visível deve ter exatamente `# | Título | Artista | Álbum | BPM | Tempo | Tonalidade`. `Tempo` é a duração (`m:ss`); `Tonalidade` prefere o Camelot detectado e cai para a key clássica efetiva. `Gênero` e `Rating` continuam persistidos, mas saem da visualização.

Display: BPM com duas casas (`128.00`, desconhecido `--.--`); Tempo `m:ss` (desconhecido `--:--`); Tonalidade Camelot (`8A`) ou `--`; `#` inteiro começando em 1.

- [ ] **Step 7: Commit**

```bash
git add Source/AnalysisService.h Source/AnalysisService.cpp Source/LibraryDatabase.h Source/LibraryDatabase.cpp Source/PlaylistComponent.h Source/PlaylistComponent.cpp Source/LibraryComponent.h Source/LibraryComponent.cpp Source/MainComponent.h Source/MainComponent.cpp Source/Song.h Source/Song.cpp tests/test_analysis_pipeline.cpp tests/test_library_database.cpp tests/test_playlist_component.cpp
git commit -m "feat(analysis): queue and persist library analysis jobs"
```

### Task 9: Carregar grid e BPM persistidos nos decks

**Files:**
- Modify: `Source/PlaylistDragPayload.h`, `Source/MainComponent.h/.cpp`, `Source/DeckComponent.h/.cpp`, `Source/BigWaveformComponent.h/.cpp`, `Source/MiniWaveformComponent.h/.cpp`, `Source/DeckPlayer.h/.cpp`
- Test: `tests/test_beat_grid.cpp`, `tests/test_waveform.cpp`

**Interfaces:**
- Produces: `PlaylistDragPayload` com `int64 trackId`, `double bpm`, `BeatGrid grid` e metadados.
- Produces: `DeckComponent::loadFile(..., const BeatGrid&)` e `BigWaveformsComponent::loadTrack(int deckId, const juce::URL&, const BeatGrid&)`.

- [ ] **Step 1: Escrever testes RED de propagação**

Verificar que o grid chega a mini e big waveform e que Beat Jump usa `60/bpm` do resultado persistido.

- [ ] **Step 2: Remover detecção no caminho de carga do deck**

O deck não deve iniciar `DeckPlayer::detectBpm`; ele apenas usa o resultado do banco. Arquivo solto fora da biblioteca entra na biblioteca e fica `not_analyzed`; a análise heavy só é submetida quando o usuário escolhe **Verificar / Verificar novamente**.

- [ ] **Step 3: Adaptar desenho da grade**

`BigWaveformComponent` e `MiniWaveformComponent` recebem `BeatGrid`; renderizam Dynamic pelos timestamps e Linear por BPM/âncora.

- [ ] **Step 4: Carregar a waveform do banco em vez de decodificar no ao vivo**

**Este e o passo que tira o peso do ao vivo.** Hoje cada componente
decodifica o arquivo inteiro em background thread so para extrair picos.
Com a waveform persistida, o `AudioThumbnail` e recarregado por `loadFrom()`.

Adicionar aos dois componentes uma API de carga por dado persistido:

```cpp
// BigWaveformComponent.h / MiniWaveformComponent.h
// Carrega os picos ja calculados. `blob` e o conteudo de
// AudioThumbnail::saveTo() (formato "jatm"), lido do banco.
void loadPeaks (const juce::MemoryBlock& blob);
```

Implementacao (identica nos dois componentes, so muda a resolucao):

```cpp
void MiniWaveformComponent::loadPeaks (const juce::MemoryBlock& blob)
{
    fileLoaded = false;
    audioThumb.setSource (nullptr);          // solta a fonte atual
    audioThumb.reset();

    juce::MemoryInputStream mis (blob, false);   // nao copia o bloco
    if (! audioThumb.loadFrom (mis))
    {
        // Formato invalido ou versao diferente: cai para a decodificacao.
        // Nao e um erro fatal — a waveform aparece, porem devagar.
        return;
    }

    fileLoaded = true;
    repaint();
}
```

**Por que `reset()` antes:** `loadFrom()` chama `clearChannelData()` por
dentro, mas o `source` (`LevelDataSource`) continua apontando para o
arquivo; sem `setSource(nullptr)` anterior, o `AudioThumbnail` continua
tentando processar o arquivo em background **além** dos dados carregados.
Como `loadFrom()` restaura `numSamplesFinished`, `isFullyLoaded()` passa a
ser verdadeiro e o `LevelDataSource` nao avanca.

**Ordem de carga no deck:**
1. `DeckComponent::loadFile(...)` carrega o audio no `DeckPlayer`
   (isso e unavoidable — o audio precisa ser decodificado para tocar).
2. Em paralelo, `MainComponent` le o blob de `waveform_levels` no banco.
3. Se o blob estiver disponivel, `BigWaveformsComponent::loadTrack(...)`
   chama `loadPeaks()` nos dois componentes **em vez de** `loadURL()`.
4. Se nao houver blob (faixa recem-importada, analise ainda rodando),
   cai no caminho antigo (`loadURL` + `FileInputSource`) e, quando a
   analise terminar, substitui por `loadPeaks()`.

**A resolucao decide quem carrega o que:** `BigWaveformComponent` usa o
nivel de **2048** e `MiniWaveformComponent` o de **1024** — exatamente os
`sourceSamplesPerThumbnailSample` que os dois ja usam hoje, entao a
aparencia nao muda. Se so o nivel de 1024 existir no banco, o bigwaveform
**agrega** para 2048 (min de min, max de max — exato).

**Teste RED (`tests/test_waveform.cpp`):**
- Persistir um blob de 1024 e recarrega-lo num `AudioThumbnail`:
  `getTotalLength()` deve bater com a duracao da faixa; `getNumChannels()`
  igual ao original; `getNumSamplesFinished() == totalSamples`.
- O binario de `loadPeaks()` deve ser **identico** ao gerado por
  `saveTo()` de um thumbnail construido a partir do mesmo audio — o blob
  persistido e o mesmo formato, so muda a origem.
- `drawChannel()` sobre o thumbnail recarregado deve produzir a mesma
  imagem (amostrar 10 colunas de pixels) que o thumbnail decodificado.

- [ ] **Step 5: Propagar resultado tardio**

Se a análise terminar enquanto a faixa está no deck, atualizar BPM/header/jog/grid **e trocar a waveform para a persistida** (via `loadPeaks()`) sem recarregar o áudio.

- [ ] **Step 6: Commit**

```bash
git add Source/PlaylistDragPayload.h Source/MainComponent.h Source/MainComponent.cpp Source/DeckComponent.h Source/DeckComponent.cpp Source/BigWaveformComponent.h Source/BigWaveformComponent.cpp Source/MiniWaveformComponent.h Source/MiniWaveformComponent.cpp Source/DeckPlayer.h Source/DeckPlayer.cpp tests/test_beat_grid.cpp tests/test_waveform.cpp
git commit -m "feat(deck): load persisted bpm, beat grids and waveform peaks"
```

### Task 9b: Alinhar waveform, VU e audio no mesmo instante

**Por que esta task existe:** o requisito e que, apos o PLAY, **as duas
formas de waveform, o VU e o audio Audivel** acompanhem **no tempo certo**.
Hoje eles **nao** andam juntos — e o desvio nao e de um frame, e de dezenas
de milissegundos. Verificado no codigo em 2026-11-22:

| indicador | de onde vem a posicao | como e atualizado |
|---|---|---|
| **VU** | nivel calculado **na thread de audio** (`DeckPlayer::getNextAudioBlock` -> `levelDb[ch]`, publicado por `juce::Atomic`) | lido direto pela GUI, **sem atraso** |
| **bigwaveform** | `player->getPositionInSeconds()` — o **read head** do transporte | timer de GUI a **30 fps** (`BigWaveformsComponent.cpp:18`, `startTimer (33)`) |
| **miniwaveform** | `player->getPositionRelative()` — mesma origem | timer de GUI (`DeckComponent::timerCallback`) |

**O problema, quantificado:**

1. **O waveform usa a posicao do transporte, nao a audivel.**
   `transportSource.getCurrentPosition()` e o *read head* — adianta em
   relacao ao audio que sai da caixa. Lead **MEDIDO** na cadeia real do
   djdeck: **11,178 ms a 1,00x** e **13,032 ms a 1,16x** (device 44100 Hz).
2. **A posicao e quantizada pelo timer de 30 fps** — ate **33 ms** de
   erro, variando com o fase do timer.

**Desalinhamento total waveform-vs-VU:**

| taxa | pior caso |
|---|---|
| 1,00x | **11,2 ms .. 44,2 ms** |
| 1,16x | **13,0 ms .. 46,0 ms** |

A tolerancia perceptual de fase em musica pop e de **~10–20 ms**. O
desalinhamento atual e, portanto, **audivel** — e cresce com a velocidade.

**A solucao — uma unica fonte de tempo para todos os indicadores:**

O `DeckPlayer` deve expor **uma** posicao de referencia, e **todos** os
indicadores derivam dela. Nao cada um consultar o transporte por conta
propria.

```cpp
// Source/DeckPlayer.h
// Posicao AUDIVEL (o que se ouve AGORA), em segundos de arquivo.
// Unica fonte de tempo para waveform, VU, jog e header.
//
// getPositionInSeconds() devolve o READ HEAD do transporte, que adianta
// ~11-13 ms (medido). Usar isso para desenhar o waveform faz a onda
// "adiantar" em relacao ao som.
double getAudiblePositionInSeconds() const;
```

Implementacao (a API ja foi desenhada no plano de Key Lock, Etapa 3 —
`getEngineLatencySeconds()` + `getTransportLeadSeconds()`):

```cpp
double DeckPlayer::getAudiblePositionInSeconds() const
{
    return transportSource.getCurrentPosition() - getEngineLatencySeconds();
}
```

**Regras de implementacao desta task:**

1. **Um unico timer, uma unica leitura.** O `DeckComponent::timerCallback()`
   ja existe e ja atualiza miniwaveform, jog e header. O
   `BigWaveformsComponent::timerCallback()` e um **segundo** timer, com
  fase independente. **Unificar**: um timer que le a posicao audivel **uma
   vez** e distribui para bigwaveform, miniwaveform, jog e header. Isso
   elimina a diferenca de fase entre os dois timers.
2. **O VU nao muda de caminho.** Ele ja esta correto (calculado na thread
   de audio, lido por `juce::Atomic`). Nao "sincronizar" o VU com o timer —
   isso so adicionaria atraso. O objetivo e que o **waveform** se aproxime
   do **instante que o VU representa**, nao o contrario.
3. **Compensar o lead, nao a latencia inteira.** O waveform deve mostrar a
   posicao **audivel**; o VU ja e audivel por definicao.
4. **A posicao relativa (miniwaveform) usa a mesma base.** Converter a
   posicao audivel para proportionally:
   `posRel = getAudiblePositionInSeconds() / getLengthInSeconds()`.

**Por que o numero de frames importa:** a 120 BPM, 11,2 ms sao **22
milesimos de batida** — o suficiente para a onda e o kick nao coincidirem
visualmente. Com a compensacao, o residuo e o jitter do timer (0..33 ms),
que e um problema **de suavidade**, nao de **fase**. Para reduzi-lo, o timer
pode rodar mais rapido (60 fps = 16,7 ms) — mas isso custa repaint. A
medicao do tradeoff e parte da verificacao.

**Testes RED (`tests/test_waveform.cpp` + novo `tests/test_deck_sync.cpp`):**

1. **`getAudiblePositionInSeconds()`** deve ser
   `getCurrentPosition() - getEngineLatencySeconds()`. Teste unitario com
   latencia injetada.
2. **Coerencia entre os dois waveforms:** com o deck parado em uma posicao
   conhecida, `bigWaveform.getPositionSeconds()` e
   `miniWaveform.getPositionRelative() * length` devem diferir por menos
   que **1 sample**. Hoje a diferenca e a soma das latencias.
3. **Coerencia com o VU (teste de integracao):** tocar um sinal de
   referencia (impulso em tempo conhecido) e verificar que o instante em
   que o VU sobe corresponde ao instante em que a agulha do waveform
   cruza o impulso, dentro de **1 sample**. Este e o teste que prova o
   requisito do usuario: waveform, VU e audio no mesmo instante.
4. **Estabilidade com velocidade != 1,0:** repetir o teste 3 a 1,16x e
   0,86x — o lead cresce com a taxa, entao a compensacao tem de ser por
   taxa corrente.

**Medicao de campo (verificacao visual):** com a faixa tocando, gravar a
tela em video e comparar o instante do kick (no audio, via forma de onda
externa) com o instante em que o kick aparece no waveform do deck. Alvo:
desvio **< 20 ms**.

**DEPENDENCIA CRUZADA COM O PLANO DE KEY LOCK:** esta task usa
`getEngineLatencySeconds()` e `getTransportLeadSeconds()`, que sao
**definidos na Etapa 3 do plano de Key Lock**
(`.hermes/plans/2026-11-21_201500-key-lock-and-deck-sync.md`).

**Opcoes de execucao (escolha na implementacao):**

- **(A) Executar a Etapa 3 do plano de Key Lock antes desta task.** O
  `DeckPlayer` ganha a API completa de latencia, e esta task fica
  exatamente como especificada. **Preferida** — e a ordem natural: a
  Etapa 3 tambem entrega o `getAudiblePositionInSeconds()` que o sync usa.
- **(B) Executar esta task antes, com uma versao reduzida da API.** Se o
  Key Lock ainda nao tiver comecado, implementar aqui apenas o **lead do
  transporte** (que nao depende do motor de time-stretch):
  ```cpp
  double DeckPlayer::getAudiblePositionInSeconds() const
  {
      // Sem Key Lock: so o lead do transporte (11,178 ms a 1,00x).
      return transportSource.getCurrentPosition() - getTransportLeadSeconds();
  }
  ```
  Quando a Etapa 3 do Key Lock entrar, `getEngineLatencySeconds()` passa a
  somar a latencia do motor, e esta chamada **muda uma linha** — de
  `getTransportLeadSeconds()` para `getEngineLatencySeconds()`.

**Em ambos os casos o principio e o mesmo: uma unica fonte de tempo
audivel para todos os indicadores.**

**Ordem:**
1. `getAudiblePositionInSeconds()` no `DeckPlayer` (Step 1).
2. Unificar os dois timers em um so (Step 2).
3. Migrar bigwaveform, miniwaveform, jog e header para a posicao audivel
   (Step 3).
4. Testes de coerencia (Step 4) — **portao**.
5. Medicao de campo (Step 5).
6. Commit (Step 6).

---

### Task 10: Adicionar editor de grade no estilo DJUCED

**Files:**
- Create: `Source/BeatGridEditor.h/.cpp`
- Modify: `Source/DeckComponent.h/.cpp`, `Source/BigWaveformComponent.h/.cpp`, `Source/MainComponent.h/.cpp`, `Source/layout.json`
- Test: `tests/test_beat_grid.cpp`

**Interfaces:**
- Produces: `BeatGridEditor` com `setGrid`, `onGridChanged`, `onBpmChanged`, `onModeChanged`, `onDownbeatSet`.

- [ ] **Step 1: Escrever testes RED das ações**

Testar nudge em passos de 1 ms/10 ms, BPM ×2/÷2, set downbeat no clique, shift de downbeat e alternância de modo.

- [ ] **Step 2: Implementar editor**

O editor deve aplicar a ação sobre `active_grid`, persistir no SQLite e publicar a revisão para mini/big waveform.

- [ ] **Step 3: Integrar clique na waveform para definir downbeat**

O clique deve escolher o beat Dynamic mais próximo; em Linear, realinhar a âncora ao beat do modelo detectado mais próximo.

- [ ] **Step 4: Verificar duração e layout**

Build Debug e Release; capturar janela; confirmar que controles não sobrepõem waveform/deck e que o editor abre somente no deck alvo.

- [ ] **Step 5: Commit**

```bash
git add Source/BeatGridEditor.h Source/BeatGridEditor.cpp Source/DeckComponent.h Source/DeckComponent.cpp Source/BigWaveformComponent.h Source/BigWaveformComponent.cpp Source/MainComponent.h Source/MainComponent.cpp Source/layout.json tests/test_beat_grid.cpp
git commit -m "feat(ui): add editable linear and dynamic beat grids"
```

### Task 11: Corrigir e reutilizar a tabela Camelot canônica

**Files:**
- Create: `Source/MusicalKey.h/.cpp`
- Modify: `Source/CamelotKeyComponent.h/.cpp`, `tests/test_key_analyzer.cpp`
- Test: `tests/test_key_analyzer.cpp`

**Interfaces:**
- Produces: `bool musicalKeyToCamelot (const juce::String&, int&, char&)`, `juce::String camelotToMusicalKey (int, char)`, `juce::String canonicalCamelotCode (const juce::String&)`.

- [ ] **Step 1: Escrever round-trip RED das 24 entradas**

Usar a tabela Harmonia canônica: 1A G#m/Abm, 1B B; 2A D#m/Ebm, 2B F#/Gb; 3A A#m/Bbm, 3B C#/Db; 4A Fm, 4B G#/Ab; 5A Cm, 5B D#/Eb; 6A Gm, 6B A#/Bb; 7A Dm, 7B F; 8A Am, 8B C; 9A Em, 9B G; 10A Bm, 10B D; 11A F#/Gbm, 11B A; 12A C#/Dbm, 12B E.

- [ ] **Step 2: Implementar utilitário compartilhado**

A tabela deve ser usada tanto pelo badge quanto pelo key analyzer; remover a tabela local incorreta.

- [ ] **Step 3: Testar aliases e entradas inválidas**

`C#`, `Db`, `C#m`, `Dbm`, `maj`, `min`, vazio e garbage.

- [ ] **Step 4: Commit**

```bash
git add Source/MusicalKey.h Source/MusicalKey.cpp Source/CamelotKeyComponent.h Source/CamelotKeyComponent.cpp tests/test_key_analyzer.cpp
git commit -m "fix(key): use canonical camelot wheel"
```

### Task 12: Verificação final, documentação e artefato Release

**Files:**
- Modify: `docs/ROADMAP.md`, `docs/DOCUMENTACAO_LAYOUT_UI.md`, `README.md`
- Test: all `tests/*.cpp`

- [x] **Step 1: Build Debug**

```bash
cmake -S . -B Builds -G "Visual Studio 17 2022" -A x64
cmake --build Builds --config Debug --target djdeck_tests djdeck
```

Expected: exit 0.

- [x] **Step 2: Executar todos os testes**

```bash
Builds/djdeck_artefacts/Debug/djdeck_tests.exe
```

Expected: exit 0; nenhum caso marcado SKIP por erro; reportar explicitamente qualquer SKIP ambiental.

- [x] **Step 3: Validar gate negativo**

Alterar temporariamente uma asserção para valor errado, executar e confirmar exit != 0; restaurar a asserção.

- [x] **Step 4: Build Release e smoke test**

```bash
cmake --build Builds --config Release --target djdeck
```

Executar o exe, confirmar janela renderizada, adicionar uma faixa, aguardar `analysis_status=done`, reabrir o app e confirmar persistência sem nova inferência.

- [x] **Step 5: Inspecionar banco real**

Usar a API C/sqlite CLI somente para leitura e confirmar:

```sql
SELECT COUNT(*) FROM tracks;
SELECT COUNT(*) FROM analysis_results;
SELECT COUNT(*) FROM beat_grids;
SELECT COUNT(*) FROM waveform_mipmaps;
```

O número de `beat_grids` deve igualar o número de faixas analisadas com sucesso.

- [x] **Step 6: Atualizar documentação**

Registrar decisões: SQLite local, schema próprio, Beat This! `small0`, fallback DSP, Linear/Dynamic, cache key e limitações de sync dinâmico.

- [x] **Step 7: Commit**

```bash
git add docs/ROADMAP.md docs/DOCUMENTACAO_LAYOUT_UI.md README.md
git commit -m "docs: describe offline analysis and beat grid editor"
```

---

## Acceptance Criteria

- Adicionar uma faixa lê e grava apenas os metadados leves automaticamente; a análise heavy só ocorre após **Verificar / Verificar novamente**, e importar a mesma faixa modificada invalida o cache.
- O arquivo é decodificado uma vez por job e nunca carregado integralmente em memória.
- Beat This! entrega beat/downbeat com o contrato de pré-processamento validado contra Python.
- Falha/ausência do ONNX degrada para `BpmDetector` DSP sem impedir a importação.
- O SQLite persiste tracks, resultados, grids detectado/ativo e mipmaps em transações atômicas.
- Reabrir o app não repete análise válida.
- Grid Linear e Dynamic renderizam corretamente em mini e big waveform.
- Set downbeat, nudge, ×2/÷2 e troca de modo persistem e não corrompem o grid detectado.
- Beat Jump usa BPM persistido, com fallback explícito quando desconhecido.
- A tabela Camelot passa round-trip nas 24 entradas.
- Debug e Release compilam; testes terminam exit 0; smoke test confirma persistência após reinício.

## Risks and Tradeoffs

- **ONNX Runtime aumenta o artefacto**: usar CPU release e empacotar modelo/DLL com hashes; avaliar static build para eliminar DLL.
- **Beat This! não é um classificador de BPM**: o BPM global é derivado dos beats e pode ainda ter ambiguidade de oitava; guardar candidatos e fallback.
- **Licença dos dados de treino**: o repositório anuncia código/pesos MIT, mas exige avaliação dos dados de treinamento antes de distribuição comercial.
- **Madmom foi descartado**: código BSD, mas pesos pré-treinados CC BY-NC-SA e implementação Python/Cython não atendem ao artefacto C++ offline.
- **Spleeter foi descartado**: adiciona custo, stems intermediarios e uma
  dependencia de separacao; o Beat This! ja entrega beats/downbeats diretamente.
- **Sincronização dinâmica entre decks fica adiada**: esta fase entrega dados e visualização; o motor deve consumir a grade em uma fase separada para evitar saltos audíveis.
- **SQLite e UI**: leituras grandes de BLOBs devem ser assíncronas; o cache em memória guarda apenas tracks abertas e grids carregados.

## Sources

- Beat This! official repository and model details: https://github.com/CPJKU/beat_this
- Beat This! preprocessing contract: https://raw.githubusercontent.com/CPJKU/beat_this/main/beat_this/preprocessing.py
- Beat This! postprocessing: https://raw.githubusercontent.com/CPJKU/beat_this/main/beat_this/model/postprocessor.py
- Beat This! paper and metrics: https://arxiv.org/abs/2407.21658
- ONNX Runtime C++ deployment: https://onnxruntime.ai/docs/get-started/with-cpp.html
- ONNX Runtime 1.32.0 release: https://github.com/microsoft/onnxruntime/releases/tag/v1.32.0
- SQLite C/C++ interface: https://sqlite.org/cintro.html
- SQLite UPSERT: https://sqlite.org/lang_upsert.html
- madmom code/model licenses: https://github.com/CPJKU/madmom/blob/main/LICENSE
- DJUCED Linear/Dynamic grids: https://www.djuced.com/kb/how-to-use-linear-and-dynamic-beat-grids/

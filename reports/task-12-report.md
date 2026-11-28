# Task 12 — Verificação final, documentação e artefato Release

Data: 2026-11-28

## O que os 6 SKIPs realmente eram

Os 6 testes de waveform marcados como "SKIP ambiental" **não** faltavam
arquivo de áudio. O helper de descoberta em `tests/test_waveform.cpp`
comparava `File::getFileExtension()` com `"mp3"`, mas no JUCE 9 esse método
devolve a extensão **com ponto** (`.mp3`). O arquivo real
`D:/Músicas/Dance 90/1. Freed From Desire (full vocals mixx).mp3` estava
presente e legível o tempo todo.

Correção: `hasFileExtension (".mp3")` no helper e no caso novo de Task 12.
Diagnóstico impresso antes do fix: 27 subpastas em `D:/`, pasta `Músicas`,
álbum `Dance 90` com 77 arquivos e **zero** candidatos por causa do ponto.

Resultado: os 6 testes deixaram de pular. Suíte final: **158 casos, 158
passed, 0 skipped, 130124 asserções, exit 0**.

## Bug de produção encontrado pelo teste novo

Caso `[Task12]` em `tests/test_analysis_pipeline.cpp` analisa o MP3 real pelo
`TrackAnalysisPipeline`. RED medido:

```
[Task12] erro="erro na leitura do audio" hash=418a23...
         bpm=0 beats=0 downbeats=0 picos=0
```

Instrumentação no pipeline localizou a falha em `offset=11.386.880` de
`total=11.414.016` — **27.136 samples (≈0,62 s) além do áudio decodificável**.
`lengthInSamples` do MP3 é estimativa; `MP3Reader::readSamples()` devolve
`false` no fim natural do stream.

Correções em `Source/TrackAnalysisPipeline.cpp`:

1. `false` após progresso é tratado como EOF (não erro); se nada foi lido,
   continua sendo erro. O último bloco é descartado e
   `waveformTotalSamples` passa a ser o total **realmente decodificado**.
2. `downmixToMono` e `WaveformPeakBuilder::addBlock` recebem a contagem
   válida do bloco: o `AudioBuffer` de 8192 samples é reutilizado e o bloco
   parcial final arrastava samples velhos para os picos.

GREEN medido: `bpm=128.999`, hash confere com SHA-256 independente, 44.532
bytes de picos, um único reader aberto, `readMaxLevels=0`.

Controle negativo: trocar `REQUIRE (result.bpm > 0.0)` por `< 0.0` gerou
1 caso / 1 falha / exit 1; restaurado → exit 0.

## Verificação

| Item | Resultado |
|---|---|
| Build Debug `djdeck_tests` e `djdeck` (separados) | exit 0 |
| Suíte completa | 158 / 158 / 0 skip / 130124 asserts / exit 0 |
| `[Task12]` | 1 caso / 4 asserções / exit 0 |
| Build Release `djdeck` | exit 0; exe 2026-11-28 16:31, 11.168.256 bytes |
| `git diff --check` | limpo |

## Smoke test (banco real, somente leitura)

Banco: `%APPDATA%/djdeck/library.sqlite`, aberto com `mode=ro` em Python.

Durante a execução do app Release, 3 faixas passaram a `analysis_status=done`
com `analysis_error=''`, `bpm_source=beat_this_ml` e
`model_id=beat_this_small0`; `analysis_results=3`, `beat_grids=3`,
`waveform_levels=3`. Cada grid tem `detected_grid` e `active_grid` (modos
Dynamic e Linear). Camelot persistido: `12B`, `1A`, `1A`.

Teste de reabertura **sem interação de GUI**: após reiniciar o app e aguardar
45 s, mtime do banco e os três `completed_at` permaneceram idênticos — não
houve re-inferência. (Numa tentativa anterior, interações de GUI via UIA —
clique direito + `ShowMenu` — acionaram "Verificar novamente" e provocaram
re-análise; isso era automação do teste, não comportamento do app.)

A tabela do brief se chama `waveform_mipmaps`, mas o schema real do projeto é
`waveform_levels`; a contagem de `beat_grids` (3) iguala a de faixas
analisadas com sucesso (3).

## Documentação

Decisões registradas em `docs/ROADMAP.md`, `README.md` e
`docs/DOCUMENTACAO_LAYOUT_UI.md`: SQLite local padrão **sem criptografia do
banco** (sem SQLCipher, sem `PRAGMA key`, sem credenciais), schema próprio,
Beat This! `small0`, fallback DSP, grades Linear/Dynamic, cache por
`content_hash` e limitações de sync dinâmico. Também documentadas as duas
armadilhas do JUCE 9 (extensão com ponto e EOF do MP3).

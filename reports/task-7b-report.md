# Task 7b — Relatório de implementacao (offline key detection)

Status: implementado e commitado (commit `d802a79`).
Escopo: deteccao offline de tom/tonalidade (KeyNet via ONNX Runtime) + CQT em C++ + testes.

## O que foi feito

1. **Export ONNX do KeyNet** — `tools/export_keynet_onnx.py`
   - Reconstroi o KeyNet do upstream (`num_classes=24, in_channels=1, Nf=64, p=0.3`)
     e carrega `openkeyscan3.pt` (18.830.452 bytes, SHA-256
     `5610691be2b3aa21764c5978ca0c2524fcdbf600f09dcbda6c2da937745db600`)
     estritamente.
   - Exporta opset 18: entrada `cqt [1,1,105,T]`, saida `logits [1,24]`.
   - `onnx.checker.check_model` aprovado.
   - Paridade PyTorch vs ONNX Runtime (1 thread): max abs logit error
     `1.67e-06` (< 1e-4). `models/openkeyscan3.onnx` commitado.
   - `models/openkeyscan3_manifest.json` segue o formato da Task 5
     (sha256 + size_bytes do checkpoint, classes 24, aviso de licenca MIT).

2. **C++: KeyModelSession** (`Source/KeyModelSession.h/.cpp`)
   - Sessao ONNX Runtime singleton, lazy load, validacao SHA-256 + tamanho
     do modelo e assinatura tensor (1 entrada `cqt` / 1 saida `logits`).
   - Reusa `ort_bridge` + `FileHash` (padrao da Task 5).

3. **C++: KeyAnalyzer** (`Source/KeyAnalyzer.h/.cpp`)
   - CQT log-magnitude em C++ sobre `juce::dsp::FFT`
     (fmin=65 Hz, n_bins=105, bins_per_octave=24, hop=8820, log1p).
   - Streaming: janelas de no maximo 60 s a 44.1 kHz, 50% de sobreposicao,
     janela final curta para a cauda; nunca retem o PCM integral.
   - Agregacao por media ponderada pelos samples validos de cada janela.
   - Mapeamento argmax -> classica/Camelot a partir de
     `dataset.py::CAMELOT_MAPPING` (24 entradas: minor 0-11, major 12-23;
     C major = 19 -> 8B; A minor = 7 -> 8A).
   - `ort_bridge_run_key` + `ort_bridge_validate_key_signature`.

4. **Testes TDD** (`tests/test_key_analyzer.cpp`)
   - Mapeamento indice->classica/Camelot; round-trip 24 entradas; aliases.
   - `KeyAnalysisResult` default + campo ambiguo.
   - Sem modelo ONNX -> resultado vazio, sem travar.
   - Streaming `pushSamples`/`finish` deterministico por bloco.
   - Inferencia real (quando o modelo esta presente): acordes + ruido branco
     com confianca finita.
   - RED #7: agregacao e media ponderada (nao so a ultima janela); janela
     maior vence.

5. **Build/empacotamento**
   - `CMakeLists.txt`: novas fontes/teste; copia ONNX + manifesto aos exes.
   - `.gitignore`: `openkeyscan3.onnx` commitado; `openkeyscan3.pt` e
     `__pycache__` ignorados.
   - `LICENSES.md`: avisos MIT (OpenKeyScan Alexander Sommer; Beat This!
     JKU Linz; ONNX Runtime Microsoft).

## Paridade (validada em Python, ambiente sem compilador C++)

- torch 2.15.0+cpu, onnx 1.23.2, onnxruntime 1.32.0, librosa 1.0.1.
- `tools/verify_keynet_parity.py`: C major e A minor -> PyTorch == ONNX
  (match True); ruido branco -> confianca baixa.
- `tests/data/keynet_parity_golden.json` gravado.

## Bloqueio conhecido

Nao ha toolchain C/C++ (MSVC/cl.exe, GCC ou MinGW) neste ambiente, portanto
nao foi possivel compilar `djdeck_tests` nem executar os testes de C++. O
codigo C++ segue os padroes existentes do repositorio (`ort_bridge`,
`BeatThisDetector`, `FileHash`) mas nao foi compilado aqui. Recomenda-se
build e execucao dos testes `[KeyAnalyzer]` num ambiente com MSVC x64.

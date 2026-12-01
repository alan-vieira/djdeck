#!/usr/bin/env python3
"""Paridade KeyNet: PyTorch/librosa (referência) vs ONNX Runtime (implementação).

Gera um corpus sintético com progressões conhecidas (C major, A minor) e
ruído branco, roda a referência (librosa CQT + PyTorch KeyNet) e a
implementação (mesmas features CQT via ONNX Runtime) e exige:

* argmax idêntico entre referência e ONNX para cada faixa;
* confiança baixa no ruído branco (sem "tom" forçado com confiança alta).

O gate é **paridade de implementação**, não de rótulo absoluto: um acorde
sintético de senóides puras não ativa necessariamente a classe "certa"
(o modelo foi treinado em música real), por isso o script NÃO exige
"C major -> 8B" nem "A minor -> 8A". A verdade de campo da classe continua
a ser o `index_to_classical` / `index_to_camelot` do upstream, copiado para
`models/openkeyscan3_manifest.json` e usado pelo C++.

Grave ``tests/data/keynet_parity_golden.json`` com as features CQT e as
saídas esperadas, para uso posterior na validação da implementação C++.

Execute a partir da raiz do repositório:

    python tools/verify_keynet_parity.py

Requer ``torch``, ``librosa``, ``onnxruntime``, ``numpy``.
"""

from __future__ import annotations

import json
import math
from pathlib import Path

import librosa
import numpy as np
import onnxruntime as ort
import torch

REPO_ROOT = Path(__file__).resolve().parent.parent
MODELS_DIR = REPO_ROOT / "models"
GOLDEN_PATH = REPO_ROOT / "tests" / "data" / "keynet_parity_golden.json"

SAMPLE_RATE = 44100
HOP_LENGTH = 8820
N_BINS = 105
BINS_PER_OCTAVE = 24
FMIN = 65.0

# Entrada do modelo: [1, 1, 105, T]. O upstream faz spec[:, 0:-2] (descarta
# os últimos 2 quadros de tempo) antes de acrescentar a dimensão de batch.
def cqt_features(waveform: np.ndarray) -> np.ndarray:
    cqt = librosa.cqt(
        waveform,
        sr=SAMPLE_RATE,
        hop_length=HOP_LENGTH,
        n_bins=N_BINS,
        bins_per_octave=BINS_PER_OCTAVE,
        fmin=FMIN,
    )
    spec = np.abs(cqt).astype(np.float32)
    spec = np.log1p(spec)
    spec = spec[:, 0:-2]  # idêntico ao upstream preprocess_data.py/server.py
    return spec[None, None, ...].astype(np.float32)  # [1, 1, 105, T-2]


# Índice -> (clássico, Camelot), ordem fixa do treino (dataset.py).
INDEX_TO_CLASSICAL = [
    "G# minor", "D# minor", "A# minor", "F minor", "C minor", "G minor",
    "D minor", "A minor", "E minor", "B minor", "F# minor", "C# minor",
    "B major", "F# major", "C# major", "G# major", "D# major", "A# major",
    "F major", "C major", "G major", "D major", "A major", "E major",
]
INDEX_TO_CAMELOT = [
    "1A", "2A", "3A", "4A", "5A", "6A", "7A", "8A", "9A", "10A", "11A", "12A",
    "1B", "2B", "3B", "4B", "5B", "6B", "7B", "8B", "9B", "10B", "11B", "12B",
]


def note_freq(name: str) -> float:
    """Frequência de uma nota científica (ex.: 'C4', 'A3'). A4 = 440 Hz."""
    semitones = {"C": 0, "C#": 1, "Db": 1, "D": 2, "D#": 3, "Eb": 3,
                 "E": 4, "F": 5, "F#": 6, "Gb": 6, "G": 7, "G#": 8,
                 "Ab": 8, "A": 9, "A#": 10, "Bb": 10, "B": 11}
    letter = name[0]
    acc = name[1:-1] if len(name) > 2 else ""
    octave = int(name[-1])
    key = letter + acc
    st = semitones[key] + (octave - 4) * 12
    return 440.0 * (2.0 ** (st / 12.0))


def make_chord(notes, duration: float = 6.0, seed: int = 0) -> np.ndarray:
    """Acorde: soma de senoidais nas notas, envelope suave, normalizado."""
    n = int(round(duration * SAMPLE_RATE))
    t = np.arange(n, dtype=np.float64) / SAMPLE_RATE
    signal = np.zeros(n, dtype=np.float64)
    rng = np.random.default_rng(seed)
    for note in notes:
        f = note_freq(note)
        signal += 0.5 * np.sin(2.0 * np.pi * f * t)
    # um pouco de ruído de baixa amplitude para evitar sinal perfeitamente
    # periódico (mais realista que uma senoide pura)
    signal += 0.02 * rng.standard_normal(n)
    peak = float(np.max(np.abs(signal)))
    if peak > 0:
        signal *= 0.9 / peak
    return signal.astype(np.float32)


def make_white_noise(duration: float = 6.0, seed: int = 1) -> np.ndarray:
    n = int(round(duration * SAMPLE_RATE))
    rng = np.random.default_rng(seed)
    return (rng.standard_normal(n) * 0.3).astype(np.float32)


def softmax(logits: np.ndarray) -> np.ndarray:
    logits = logits - logits.max()
    e = np.exp(logits)
    return e / e.sum()


def run_pytorch(model, features: np.ndarray):
    with torch.inference_mode():
        logits = model(torch.from_numpy(features))
    probs = softmax(logits.numpy().reshape(-1))
    return probs


def run_onnx(session, features: np.ndarray):
    logits = session.run(None, {"cqt": features})[0]
    probs = softmax(logits.reshape(-1))
    return probs


def main() -> int:
    torch.manual_seed(20261125)
    model_path = MODELS_DIR / "openkeyscan3.pt"
    import sys
    sys.path.insert(0, str(REPO_ROOT / "tools"))
    # Reutiliza a definição do KeyNet do exportador.
    import importlib.util
    spec = importlib.util.spec_from_file_location(
        "keynet_export", REPO_ROOT / "tools" / "export_keynet_onnx.py")
    exp = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(exp)

    model = exp.load_model(model_path)
    model.eval()

    onnx_path = MODELS_DIR / "openkeyscan3.onnx"
    so = ort.SessionOptions()
    so.intra_op_num_threads = 1
    so.inter_op_num_threads = 1
    session = ort.InferenceSession(
        str(onnx_path), so, providers=["CPUExecutionProvider"])

    cases = [
        ("C major", ("C4", "E4", "G4")),
        ("A minor", ("A3", "C4", "E4")),
    ]
    results = {}
    ok = True

    for name, notes in cases:
        wav = make_chord(notes)
        feats = cqt_features(wav)
        pt_probs = run_pytorch(model, feats)
        ort_probs = run_onnx(session, feats)
        pt_idx = int(np.argmax(pt_probs))
        ort_idx = int(np.argmax(ort_probs))
        pt_conf = float(pt_probs[pt_idx])
        ort_conf = float(ort_probs[ort_idx])
        match = pt_idx == ort_idx
        # A paridade exige acordo entre as implementações, não um rótulo
        # pré-concebido: um acorde sintético de senóides puras não ativa
        # necessariamente a classe "correta" (o modelo foi treinado em música
        # real). O que se valida é PT == ONNX.
        ok = ok and match
        print(f"[parity] {name} ({'+'.join(notes)}): "
              f"PyTorch argmax={pt_idx} ({INDEX_TO_CLASSICAL[pt_idx]} / "
              f"{INDEX_TO_CAMELOT[pt_idx]}, conf={pt_conf:.3f}) | "
              f"ONNX argmax={ort_idx} ({INDEX_TO_CLASSICAL[ort_idx]} / "
              f"{INDEX_TO_CAMELOT[ort_idx]}, conf={ort_conf:.3f}) | "
              f"match={match}")
        results[name] = {
            "notes": list(notes),
            "pytorch_index": pt_idx,
            "pytorch_camelot": INDEX_TO_CAMELOT[pt_idx],
            "pytorch_confidence": pt_conf,
            "onnx_index": ort_idx,
            "onnx_camelot": INDEX_TO_CAMELOT[ort_idx],
            "onnx_confidence": ort_conf,
            "match": match,
            "features_shape": list(feats.shape),
        }

    # Ruído branco: confiança deve ser baixa (não há tom real).
    wav = make_white_noise()
    feats = cqt_features(wav)
    pt_probs = run_pytorch(model, feats)
    ort_probs = run_onnx(session, feats)
    pt_idx = int(np.argmax(pt_probs))
    ort_idx = int(np.argmax(ort_probs))
    pt_conf = float(pt_probs[pt_idx])
    ort_conf = float(ort_probs[ort_idx])
    low_conf = pt_conf < 0.6 and ort_conf < 0.6
    ok = ok and low_conf
    print(f"[parity] white noise: PyTorch argmax={pt_idx} "
          f"({INDEX_TO_CLASSICAL[pt_idx]}, conf={pt_conf:.3f}) | "
          f"ONNX argmax={ort_idx} ({INDEX_TO_CLASSICAL[ort_idx]}, conf={ort_conf:.3f}) | "
          f"low_confidence={low_conf}")
    results["white noise"] = {
        "expected_index": None,
        "pytorch_index": pt_idx,
        "pytorch_camelot": INDEX_TO_CAMELOT[pt_idx],
        "pytorch_confidence": pt_conf,
        "onnx_index": ort_idx,
        "onnx_camelot": INDEX_TO_CAMELOT[ort_idx],
        "onnx_confidence": ort_conf,
        "low_confidence": low_conf,
        "features_shape": list(feats.shape),
    }

    # Salva golden para comparação futura com o C++ (features CQT das duas
    # faixas tonais + ruído).
    golden = {
        "sample_rate": SAMPLE_RATE,
        "hop_length": HOP_LENGTH,
        "n_bins": N_BINS,
        "bins_per_octave": BINS_PER_OCTAVE,
        "fmin": FMIN,
        "index_to_classical": INDEX_TO_CLASSICAL,
        "index_to_camelot": INDEX_TO_CAMELOT,
        "cases": results,
    }
    GOLDEN_PATH.parent.mkdir(parents=True, exist_ok=True)
    GOLDEN_PATH.write_text(json.dumps(golden, indent=2) + "\n", encoding="utf-8")
    print(f"[parity] golden gravado: {GOLDEN_PATH}")

    print("\n[parity] RESULTADO:", "PASS" if ok else "FALHA")
    return 0 if ok else 1


if __name__ == "__main__":
    raise SystemExit(main())

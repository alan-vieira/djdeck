#!/usr/bin/env python3
"""Referencia do CQT e do rotulo do detector de tom.

Este script e' a ORACLE do detector de tom do djdeck. Ele reconstrui, em Python,
exactamente o CQT que o upstream do modelo usou no treino:

    cqt  = librosa.cqt (y, sr=44100, hop_length=8820, n_bins=105,
                       bins_per_octave=24, fmin=65)
    spec = np.log1p(np.abs(cqt))

e mede o rotulo que o modelo (`openkeyscan3.onnx`) da' para um sinal dado.
O C++ tem de dar o MESMO rotulo: e' isso que o teste
"KeyAnalyzer: inferencia real — o rotulo concorda com a referencia" fixa.

Por que um script e' necessario: o `librosa.cqt` e' o que o modelo foi treinado
para receber, e o C++ agora faz a mesma transformada (a base de wavelets de
comprimento variavel do `filters.wavelet` + `__vqt_filter_fft` + `vqt` do
librosa 1.0.1). Antes, o C++ fazia uma FFT de 131072 pontos com a magnitude
INTERPOLADA: a correlacao com o librosa era 0,278 e a escala 37x maior — o
modelo recebia uma entrada fora da distribuicao.

A reconstrucao foi verificada contra o `librosa.cqt` 1.0.1: correlacao
0,99997 dos espectros log, e no modelo `max |logits|` 0,057 com o top-5 igual.

Uso (deve correr com o Python que tem librosa + onnxruntime):

    python reports/rekordbox-reverse/cqt_reference.py [ficheiro_de_audio]

Requer: librosa, numpy, onnxruntime, e `models/openkeyscan3.onnx` +
`models/openkeyscan3_manifest.json` no repositorio.
"""
from __future__ import annotations

import json
import os
import sys

import numpy as np

REPO_ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)),
                                         "..", ".."))
MODELS = os.path.join(REPO_ROOT, "models")

SR = 44100
HOP = 8820
N_BINS = 105
BPO = 24
FMIN = 65.0


# --------------------------------------------------------------------------
# O CQT do upstream, reconstruido do codigo do librosa 1.0.1
# (filters.wavelet + __vqt_filter_fft + a resposta em vqt/__cqt_response).
# --------------------------------------------------------------------------
def wavelet_basis(sr=SR, n_bins=N_BINS, bpo=BPO, fmin=FMIN, filter_scale=1.0):
    freqs = fmin * 2.0 ** (np.arange(n_bins) / bpo)

    logf = np.log2(freqs)
    bpo_local = np.empty_like(freqs)
    bpo_local[0] = 1.0 / (logf[1] - logf[0])
    bpo_local[-1] = 1.0 / (logf[-1] - logf[-2])
    bpo_local[1:-1] = 2.0 / (logf[2:] - logf[:-2])
    alpha = float((2.0 ** (2.0 / bpo_local[0]) - 1.0)
                  / (2.0 ** (2.0 / bpo_local[0]) + 1.0))

    Q = filter_scale / alpha
    lengths = Q * sr / freqs

    max_len = int(2.0 ** np.ceil(np.log2(lengths.max())))
    n_fft = max(max_len, int(2.0 ** (1 + np.ceil(np.log2(HOP)))))

    basis = np.zeros((n_bins, n_fft), dtype=np.complex128)
    for k in range(n_bins):
        ilen = lengths[k]
        n = np.arange(-ilen // 2, ilen // 2, dtype=float)
        sig = np.exp(1j * 2 * np.pi * freqs[k] * n / sr)
        sig = sig * np.hanning(len(sig))          # Hann simetrico (diferenca
        s = np.abs(sig).sum()                     # irrelevante face ao
        if s > 0:                                 # periodico neste comprimento)
            sig = sig / s
        d = n_fft - len(sig)
        basis[k] = np.pad(sig, (d // 2, d - d // 2), mode="constant")
    basis = basis * lengths[:, None] / float(n_fft)

    basis_f = np.fft.fft(basis, n=n_fft, axis=1)[:, : n_fft // 2 + 1]
    return freqs, lengths, basis_f, n_fft


def reference_cqt(y, sr=SR, hop=HOP):
    """O CQT do upstream: janelas rectangulares (o Hann ja' esta' nos wavelets)."""
    freqs, lengths, basis_f, n_fft = wavelet_basis(sr)
    pad = n_fft // 2
    ys = np.concatenate([np.zeros(pad), y, np.zeros(pad)])
    n_frames = 1 + len(y) // hop
    out = np.empty((N_BINS, n_frames), dtype=np.complex128)
    for f in range(n_frames):
        seg = ys[f * hop: f * hop + n_fft]
        if len(seg) < n_fft:
            seg = np.concatenate([seg, np.zeros(n_fft - len(seg))])
        out[:, f] = np.fft.rfft(seg) @ basis_f.T
    return np.log1p(np.abs(out / np.sqrt(lengths)[:, None]))


# --------------------------------------------------------------------------
# O modelo
# --------------------------------------------------------------------------
def load_model():
    import onnxruntime as ort
    so = ort.SessionOptions()
    so.intra_op_num_threads = 1
    sess = ort.InferenceSession(os.path.join(MODELS, "openkeyscan3.onnx"),
                                so, providers=["CPUExecutionProvider"])
    manifest = json.load(open(os.path.join(MODELS, "openkeyscan3_manifest.json"),
                               encoding="utf-8"))
    return sess, manifest["classes"]["index_to_camelot"], \
        manifest["classes"]["index_to_classical"]


def rotulo(sess, index_to_camelot, index_to_classical, spec):
    logits = sess.run(None, {"cqt": spec[None, None, :, :].astype(np.float32)})[0][0]
    k = int(np.argmax(logits))
    ordered = np.sort(logits)[::-1]
    return index_to_camelot[k], index_to_classical[k], float(logits.max()), \
        float(ordered[0] - ordered[1])


# --------------------------------------------------------------------------
# O sinal do teste C++ (tests/test_key_analyzer.cpp::makeChord), replicado
# linha a linha para que a referencia seja do MESMO sinal.
# --------------------------------------------------------------------------
SEMITONES = {"C": 0, "C#": 1, "Db": 1, "D": 2, "D#": 3, "Eb": 3, "E": 4,
             "F": 5, "F#": 6, "Gb": 6, "G": 7, "G#": 8, "Ab": 8, "A": 9,
             "A#": 10, "Bb": 10, "B": 11}


def note_frequency(note: str) -> float:
    n = note.strip()
    octave = 4
    if len(n) >= 2 and n[-1].isdigit():
        octave = int(n[-1])
        n = n[:-1]
    st = SEMITONES.get(n)
    if st is None:
        return 0.0
    return 440.0 * 2.0 ** ((st + (octave - 4) * 12) / 12.0)


def make_chord(notes: str, duration: float = 3.0, sample_rate: float = SR,
               seed: int = 0) -> np.ndarray:
    num = int(round(duration * sample_rate))
    data = np.zeros(num, dtype=np.float64)
    ns = notes.split(",")
    amp = 0.4 / len(ns)
    t = np.arange(num) / sample_rate
    for n in ns:
        f = note_frequency(n)
        if f > 0:
            data += amp * np.sin(2 * np.pi * f * t)

    state = seed & 0xFFFFFFFF
    for i in range(num):                       # o LCG do teste C++
        state = (state * 1664525 + 1013904223) & 0xFFFFFFFF
        data[i] += 0.01 * ((state / 4294967296.0) * 2.0 - 1.0)

    peak = np.max(np.abs(data))
    if peak > 0:
        data /= peak
    return data.astype(np.float32)


# --------------------------------------------------------------------------
def main() -> None:
    sess, index_to_camelot, index_to_classical = load_model()

    print("=== os dois sinais do teste C++ ===")
    for tag, notes, esperado in (("C major", "C4,E4,G4", "8A"),
                                  ("A minor", "A3,C4,E4", "12A")):
        y = make_chord(notes)
        spec = reference_cqt(y)
        camelot, classical, conf, margin = rotulo(sess, index_to_camelot,
                                                  index_to_classical, spec)
        marca = "OK " if camelot == esperado else "!! "
        print(f"{marca}{tag:9s} frames={spec.shape[1]:3d} -> {camelot:>3s} / "
              f"{classical:<12s} (logit {conf:.3f}, margem {margin:.3f})"
              f"   [esperado no teste C++: {esperado}]")

    if len(sys.argv) > 1:
        import librosa
        path = sys.argv[1]
        y, _ = librosa.load(path, sr=SR, mono=True, duration=12.0)
        y = y.astype(np.float32)
        spec = reference_cqt(y)
        camelot, classical, conf, margin = rotulo(sess, index_to_camelot,
                                                  index_to_classical, spec)
        print(f"\n=== {os.path.basename(path)} ===")
        print(f"    frames={spec.shape[1]} -> {camelot} / {classical} "
              f"(logit {conf:.3f}, margem {margin:.3f})")


if __name__ == "__main__":
    main()

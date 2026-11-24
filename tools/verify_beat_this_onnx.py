#!/usr/bin/env python3
"""Regenera os vetores golden do frontend Log-Mel igual ao Beat This! (Task 4).

Contrato numerico (verificado contra CPJKU/beat_this commit b95c8ab0c58c2d9fcfd40508ae8dffbc05ac4f5c
e torchaudio 2.8.0, entrada ja a 22 050 Hz):

  n_fft = 1024, win_length = 1024, hop_length = 441, center = True
  reflect padding de 512 amostras em cada lado
  janela de Hann periodica (torch.hann_window padrao, periodic=True)
  FFT unilateral de magnitude (power = 1), nao potencia ao quadrado
  normalizacao do STFT por comprimento da frame: divisao por sqrt(1024) = 32
  128 filtros mel triangulares Slaney, f_min = 30 Hz, f_max = 11000 Hz, norm = None
  saida por banda/frame: log1p(1000 * energia mel)

O fixture e deterministico (forma de onda gerada com gerador semeado; nunca
aleatorio nao semeado) e gravado em tests/data/beat_this_frontend_golden.json
com ordenacao de chaves fixa e representacao de ponto flutuante padrao do
Python (reversivel), de modo a ser byte-estavel entre execucoes.

Pacotes fixos (documentados e exigidos abaixo):
  torch == 2.8.0+cpu
  torchaudio == 2.8.0+cpu
  numpy == 2.1.3
"""

from __future__ import annotations

import json
import sys
from pathlib import Path

import numpy as np
import torch
import torchaudio
from torchaudio.transforms import Spectrogram
from torchaudio.functional import melscale_fbanks

REQUIRED_VERSIONS = {
    "torch": "2.8.0+cpu",
    "torchaudio": "2.8.0+cpu",
    "numpy": "2.1.3",
}

SAMPLE_RATE = 22050
N_FFT = 1024
WIN_LENGTH = 1024
HOP_LENGTH = 441
MEL_BANDS = 128
F_MIN = 30.0
F_MAX = 11000.0
DURATION_SECONDS = 1.0
SEED = 42

REPO_ROOT = Path(__file__).resolve().parent.parent
GOLDEN_PATH = REPO_ROOT / "tests" / "data" / "beat_this_frontend_golden.json"


def check_versions() -> None:
    """Impoe e documenta as versoes fixas do ambiente de geracao golden."""
    actual = {
        "torch": torch.__version__,
        "torchaudio": torchaudio.__version__,
        "numpy": np.__version__,
    }
    print("[verify_beat_this_onnx] versoes do ambiente:")
    for name, required in REQUIRED_VERSIONS.items():
        got = actual[name]
        status = "OK" if got == required else "NAO ESPERADO"
        print(f"[verify_beat_this_onnx]   {name}: {got} (requerido {required}) [{status}]")
        if got != required:
            raise SystemExit(
                f"[verify_beat_this_onnx] {name} == {got}, esperado {required}; "
                "use o ambiente isolado beat_this_golden_env"
            )


def make_waveform() -> np.ndarray:
    """Forma de onda deterministica a 22 050 Hz (tom + ruido semeado)."""
    num_samples = int(SAMPLE_RATE * DURATION_SECONDS)
    t = np.arange(num_samples, dtype=np.float64) / SAMPLE_RATE

    rng = np.random.default_rng(SEED)
    signal = (
        0.20 * np.sin(2.0 * np.pi * 110.0 * t)
        + 0.20 * np.sin(2.0 * np.pi * 1000.0 * t)
        + 0.20 * np.sin(2.0 * np.pi * 6500.0 * t)
        + 0.05 * rng.standard_normal(num_samples).astype(np.float64)
    )

    peak = float(np.max(np.abs(signal)))
    if peak > 0.0:
        signal *= 0.5 / peak

    return signal.astype(np.float32)


def compute_golden(samples: np.ndarray) -> dict:
    """Executa o frontend Log-Mel com o PyTorch oficial e extrai os frames."""
    waveform = torch.from_numpy(samples).unsqueeze(0)  # (1, N), float32

    spectrogram = Spectrogram(
        n_fft=N_FFT,
        win_length=WIN_LENGTH,
        hop_length=HOP_LENGTH,
        pad=0,
        power=1.0,  # magnitude, nao potencia
        normalized="frame_length",  # divisao por sqrt(frame_length) = sqrt(1024) = 32
        window_fn=torch.hann_window,  # periodica por padrao (periodic=True)
        center=True,
        pad_mode="reflect",
        onesided=True,
    )
    spec = spectrogram(waveform)  # (1, 513, T), float32

    mel_fb = melscale_fbanks(
        N_FFT // 2 + 1, F_MIN, F_MAX, MEL_BANDS, SAMPLE_RATE,
        norm=None, mel_scale="slaney",
    )  # (513, 128), float32

    mel = torch.matmul(spec.transpose(-1, -2), mel_fb)  # (1, T, 128)
    out = torch.log1p(1000.0 * mel)  # (1, T, 128)

    out = out.squeeze(0)
    num_frames = out.shape[0]

    def frame_values(index: int):
        return [float(v) for v in out[index].tolist()]

    return {
        "sample_rate": SAMPLE_RATE,
        "n_fft": N_FFT,
        "win_length": WIN_LENGTH,
        "hop_length": HOP_LENGTH,
        "mel_bands": MEL_BANDS,
        "f_min": F_MIN,
        "f_max": F_MAX,
        "frames_per_second": SAMPLE_RATE / HOP_LENGTH,
        "num_frames": num_frames,
        "frame_indices": {"first": 0, "middle": num_frames // 2, "final": num_frames - 1},
        "num_samples": int(samples.shape[0]),
        "samples": [float(v) for v in samples.tolist()],
        "frames": {
            "first": frame_values(0),
            "middle": frame_values(num_frames // 2),
            "final": frame_values(num_frames - 1),
        },
    }


def main() -> int:
    check_versions()

    samples = make_waveform()
    golden = compute_golden(samples)

    # Determinismo: gerar de novo deve produzir bytes identicos.
    golden_again = compute_golden(samples)
    if json.dumps(golden, sort_keys=True) != json.dumps(golden_again, sort_keys=True):
        raise SystemExit("[verify_beat_this_onnx] geracao nao e determinista")

    GOLDEN_PATH.parent.mkdir(parents=True, exist_ok=True)
    text = json.dumps(golden, sort_keys=True, indent=2) + "\n"
    GOLDEN_PATH.write_text(text, encoding="utf-8")

    print(f"[verify_beat_this_onnx] amostras: {golden['num_samples']}")
    print(f"[verify_beat_this_onnx] frames:   {golden['num_frames']} (primeiro/meio/final = "
          f"{golden['frame_indices']})")
    print(f"[verify_beat_this_onnx] gravado:  {GOLDEN_PATH}")
    return 0


if __name__ == "__main__":
    sys.exit(main())

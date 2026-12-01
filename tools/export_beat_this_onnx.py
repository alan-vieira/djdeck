#!/usr/bin/env python3
"""Export the Beat This! ``small0`` checkpoint to ONNX and write ``models/`` artifacts.

Reproducible, pinned pipeline for Task 5 (see ``task-5-brief.md`` and its
controller rulings):

1. download and SHA-256/size-verify the ``small0`` checkpoint and the upstream
   source tarball (commit ``b95c8ab``);
2. instantiate ``BeatThis`` from the checkpoint ``hyper_parameters`` (small0 uses
   ``transformer_dim=128``, not the class default 512);
3. remove only the ``model.`` prefix from the state dict and load it strictly;
4. disable ``RotaryEmbedding.cache_if_possible`` on every rotary module and never
   run a warm-up inference on the instance used for export (legacy TorchScript
   exporter would otherwise freeze a cached dummy length into the graph);
5. export opset 18 with a single input named ``input_spectrogram``
   ``[1,-1,128]`` and outputs ``beat`` / ``downbeat`` with a dynamic time axis;
6. run ``onnx.checker.check_model``;
7. parity-check PyTorch vs single-threaded ONNX Runtime at 137/300/701/1500
   frames, requiring maximum absolute logit error < 1e-4;
8. write/refresh ``models/beat_this_small0.onnx`` and ``models/manifest.json``;
9. generate the deterministic model-level golden fixture
   ``tests/data/beat_this_model_golden.json`` (frames + expected beats).

Run from the repository root:

    python tools/export_beat_this_onnx.py

The script is self-contained: it downloads the pinned upstream sources and the
pinned checkpoint, verifies their hashes, and needs only
``torch==2.8.0``, ``torchaudio==2.8.0``, ``onnx==1.23.2``,
``onnxruntime==1.32.0``, ``numpy==2.1.3``, ``einops`` and
``rotary_embedding_torch``.
"""

from __future__ import annotations

import hashlib
import importlib.metadata
import inspect
import io
import json
import math
import os
import sys
import tarfile
import tempfile
import urllib.request
from pathlib import Path

import numpy as np
import onnx
import onnxruntime as ort
import torch

# ---------------------------------------------------------------------------
# Pinned contract (task-5-brief.md, Rulings 2-4)
# ---------------------------------------------------------------------------
REPO_ROOT = Path(__file__).resolve().parent.parent
MODELS_DIR = REPO_ROOT / "models"
GOLDEN_PATH = REPO_ROOT / "tests" / "data" / "beat_this_model_golden.json"
ONNX_FILENAME = "beat_this_small0.onnx"
MANIFEST_PATH = MODELS_DIR / "manifest.json"

CHECKPOINT_URL = (
    "https://cloud.cp.jku.at/public.php/dav/files/7ik4RrBKTS273gp/small0.ckpt"
)
CHECKPOINT_SHA256 = (
    "6074be2c4d490c5f6101fcc374a1ec72ae93456e23bb6019783b849f5dc7d47b"
)
CHECKPOINT_SIZE_BYTES = 8451101

UPSTREAM_TARBALL_URL = (
    "https://codeload.github.com/CPJKU/beat_this/"
    "tar.gz/b95c8ab0c58c2d9fcfd40508ae8dffbc05ac4f5c"
)
UPSTREAM_TARBALL_SHA256 = (
    "6c40ca7149ccfe5afba1e650eabb7c73fca5b5ac1e40b9ca60bf259d7c2048b8"
)
UPSTREAM_TARBALL_SIZE_BYTES = 4938005

OPSET = 18
CHUNK_SIZE = 1500
BORDER_SIZE = 6
SAMPLE_RATE = 22050
FPS = 50
PARITY_FRAME_COUNTS = [137, 300, 701, 1500]
PARITY_THRESHOLD = 1e-4

REQUIRED_VERSIONS = {
    "torch": "2.8.0+cpu",
    "torchaudio": "2.8.0+cpu",
    "numpy": "2.1.3",
    "onnx": "1.23.2",
    "onnxruntime": "1.32.0",
}


# ---------------------------------------------------------------------------
# helpers
# ---------------------------------------------------------------------------
def base_version(version: str) -> str:
    """Versao sem a tag local PEP 440 (`2.8.0+cpu` -> `2.8.0`).

    O `torch.onnx.export` grava a versao SEM a tag local no campo
    `producer_version` do ONNX; o pip instala o build CPU como `2.8.0+cpu`.
    Para comparar as duas coisas (e o que esta no manifesto) usa-se sempre
    esta forma sem a tag local.
    """
    return version.split("+", 1)[0].strip()


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for block in iter(lambda: f.read(1 << 20), b""):
            h.update(block)
    return h.hexdigest()


def download(url: str, dest: Path) -> None:
    dest.parent.mkdir(parents=True, exist_ok=True)
    with urllib.request.urlopen(url) as r, open(dest, "wb") as f:
        while True:
            block = r.read(1 << 20)
            if not block:
                break
            f.write(block)


def fetch_verified(url: str, expected_sha256: str, expected_size: int,
                   dest: Path, label: str) -> Path:
    """Download ``url`` to ``dest`` (reusing a valid cached copy) and verify."""
    if dest.exists():
        actual = sha256_file(dest)
        if actual == expected_sha256 and dest.stat().st_size == expected_size:
            print(f"[export] {label}: cached copy already verified ({dest})")
            return dest
    print(f"[export] {label}: downloading {url}")
    download(url, dest)
    actual = sha256_file(dest)
    if actual != expected_sha256:
        raise SystemExit(
            f"[export] {label}: SHA-256 mismatch: got {actual}, "
            f"expected {expected_sha256}"
        )
    if dest.stat().st_size != expected_size:
        raise SystemExit(
            f"[export] {label}: size mismatch: got {dest.stat().st_size}, "
            f"expected {expected_size}"
        )
    print(f"[export] {label}: verified {dest} ({dest.stat().st_size} bytes)")
    return dest


def check_versions() -> None:
    import importlib.metadata as md

    actual = {}
    for name in REQUIRED_VERSIONS:
        try:
            actual[name] = md.version(name)
        except md.PackageNotFoundError:
            actual[name] = "<not installed>"
    ok = True
    for name, required in REQUIRED_VERSIONS.items():
        got = actual[name]
        # A comparacao ignora a tag local PEP 440 (`2.8.0+cpu` vs `2.8.0`):
        # o pip instala o build CPU do PyTorch com a tag, e o
        # `producer_version` do ONNX grava a versao sem ela. Exigir a
        # igualdade literal rejeitaria o ambiente correto.
        status = "OK" if base_version (got) == base_version (required) else "NAO ESPERADO"
        if base_version (got) != base_version (required):
            ok = False
        print(f"[export]   {name}: {got} (requerido {required}) [{status}]")
    if not ok:
        raise SystemExit(
            "[export] pinned Python versions not met; install them from "
            "tools/requirements-beat_this.txt into the beat_this_golden_env "
            "before re-running"
        )


def load_upstream(src_dir: Path) -> None:
    """Add the extracted upstream ``beat_this`` package to sys.path."""
    # The tarball unpacks to beat_this-<commit>/beat_this/...
    candidates = [src_dir / "beat_this"]
    for entry in src_dir.iterdir():
        if entry.is_dir() and (entry / "beat_this").is_dir():
            candidates.append(entry / "beat_this")
    for pkg in candidates:
        if pkg.is_dir():
            sys.path.insert(0, str(pkg.parent))
            return
    raise SystemExit("[export] could not locate the beat_this package in the tarball")


def load_model(checkpoint_path: Path, src_dir: Path):
    load_upstream(src_dir)
    import torch  # noqa: F401  (ensured importable after sys.path insert)
    from beat_this.model.beat_tracker import BeatThis
    from beat_this.utils import replace_state_dict_key

    checkpoint = torch.load(str(checkpoint_path), map_location="cpu", weights_only=True)
    hparams = checkpoint["hyper_parameters"]
    model_hp = {
        k: v
        for k, v in hparams.items()
        if k in set(inspect.signature(BeatThis).parameters)
    }
    print(f"[export] model hyper_parameters: {model_hp}")
    model = BeatThis(**model_hp)
    model.load_state_dict(
        replace_state_dict_key(dict(checkpoint["state_dict"]), "model.", ""),
        strict=True,
    )
    model.eval()
    # Critical: disable the rotary cache so no cached dummy length is frozen
    # into the graph and no warm-up inference mutates state.
    for module in model.modules():
        if hasattr(module, "cache_if_possible"):
            module.cache_if_possible = False
    return model


class _BeatThisOnnxWrapper(torch.nn.Module):
    """Wraps BeatThis so ONNX gets named tensor outputs instead of a dict."""

    def __init__(self, model: torch.nn.Module):
        super().__init__()
        self.model = model

    def forward(self, x):  # noqa: D401
        out = self.model(x)
        return out["beat"], out["downbeat"]


def export_onnx(model: torch.nn.Module, onnx_path: Path) -> None:
    wrapper = _BeatThisOnnxWrapper(model)
    wrapper.eval()
    dummy = torch.randn(1, CHUNK_SIZE, 128)
    with torch.inference_mode():
        torch.onnx.export(
            wrapper,
            dummy,
            str(onnx_path),
            input_names=["input_spectrogram"],
            output_names=["beat", "downbeat"],
            opset_version=OPSET,
            dynamic_axes={
                "input_spectrogram": {1: "T"},
                "beat": {1: "T"},
                "downbeat": {1: "T"},
            },
        )
    onnx_model = onnx.load(str(onnx_path))
    onnx.checker.check_model(onnx_model)
    print(f"[export] ONNX exported + checked: {onnx_path}")


def parity_check(model: torch.nn.Module, onnx_path: Path) -> float:
    """PyTorch vs single-threaded ONNX Runtime parity at the pinned frame counts."""
    wrapper = _BeatThisOnnxWrapper(model)
    wrapper.eval()

    so = ort.SessionOptions()
    so.intra_op_num_threads = 1
    so.inter_op_num_threads = 1
    session = ort.InferenceSession(
        str(onnx_path), so, providers=["CPUExecutionProvider"]
    )

    max_error = 0.0
    torch.manual_seed(0)
    for n in PARITY_FRAME_COUNTS:
        x = torch.randn(1, n, 128)
        with torch.inference_mode():
            pt_beat, pt_db = wrapper(x)
        ort_out = session.run(
            None, {"input_spectrogram": x.numpy()}
        )
        e_beat = float(np.max(np.abs(pt_beat.numpy() - ort_out[0])))
        e_db = float(np.max(np.abs(pt_db.numpy() - ort_out[1])))
        max_error = max(max_error, e_beat, e_db)
        print(
            f"[export] parity n={n}: beat_err={e_beat:.3e} "
            f"db_err={e_db:.3e}"
        )
    if max_error >= PARITY_THRESHOLD:
        raise SystemExit(
            f"[export] parity failed: max abs logit error {max_error:.3e} "
            f">= {PARITY_THRESHOLD}"
        )
    print(f"[export] parity OK: max abs logit error {max_error:.3e}")
    return max_error


# ---------------------------------------------------------------------------
# deterministic golden waveform + frames (Ruling 6)
# ---------------------------------------------------------------------------
def make_waveform(duration: float = 16.0, sample_rate: int = SAMPLE_RATE,
                  seed: int = 20261124, bpm: float = 120.0) -> np.ndarray:
    """Deterministic 120 BPM grid with accents every fourth beat.

    Mono ``sample_rate`` Hz, ``duration`` seconds, seeded ``seed``. Each grid
    beat is a short burst; accents (beat % 4 == 0) carry low-frequency content
    at 55/1100 Hz, weak beats at 90/1700 Hz, over a quiet 220 Hz bed plus
    seeded low-level noise.
    """
    n = int(round(duration * sample_rate))
    t = np.arange(n, dtype=np.float64) / sample_rate
    rng = np.random.default_rng(seed)

    signal = 0.03 * np.sin(2.0 * np.pi * 220.0 * t)
    signal += 0.005 * rng.standard_normal(n)

    beat_interval = 60.0 / bpm
    num_beats = int(round(duration / beat_interval))
    burst_dur = 0.12
    for i in range(num_beats):
        t0 = i * beat_interval
        if t0 >= duration:
            break
        start = int(round(t0 * sample_rate))
        end = min(n, start + int(round(burst_dur * sample_rate)))
        if end <= start:
            continue
        tt = (np.arange(start, end, dtype=np.float64) / sample_rate) - t0
        env = np.sin(np.pi * tt / burst_dur) ** 2
        if i % 4 == 0:
            f1, f2, amp = 55.0, 1100.0, 0.5
        else:
            f1, f2, amp = 90.0, 1700.0, 0.15
        burst = env * (
            np.sin(2.0 * np.pi * f1 * tt) + np.sin(2.0 * np.pi * f2 * tt)
        ) / 2.0
        signal[start:end] += amp * burst

    peak = float(np.max(np.abs(signal)))
    if peak > 0.0:
        signal *= 0.9 / peak
    return signal.astype(np.float32)


def frames_from_waveform(samples: np.ndarray) -> np.ndarray:
    """Upstream LogMelSpect on a 1-D waveform -> [T, 128]."""
    import torchaudio
    from torchaudio.transforms import MelSpectrogram

    mel = MelSpectrogram(
        sample_rate=SAMPLE_RATE,
        n_fft=1024,
        hop_length=441,
        f_min=30.0,
        f_max=11000.0,
        n_mels=128,
        mel_scale="slaney",
        normalized="frame_length",
        power=1.0,
    )
    waveform = torch.from_numpy(samples)  # 1-D, as upstream signal2spect
    spec = mel(waveform)  # [1, 128, T] or [128, T]
    spec = torch.log1p(1000.0 * spec)
    spec = spec.T  # [T, 128]
    return spec.detach().numpy().astype(np.float32)


# ---------------------------------------------------------------------------
# upstream minimal postprocessing, replicated exactly
# ---------------------------------------------------------------------------
def deduplicate_peaks(peaks, width: int = 1) -> np.ndarray:
    result = []
    peaks = [int(p) for p in peaks]
    if not peaks:
        return np.array(result, dtype=float)
    p = peaks[0]
    count = 1
    for p2 in peaks[1:]:
        if p2 - p <= width:
            count += 1
            p += (p2 - p) / count  # running mean
        else:
            result.append(p)
            p = p2
            count = 1
    result.append(p)
    return np.array(result, dtype=float)


def local_maxima_peak_frames(logits: np.ndarray) -> np.ndarray:
    """Frame i is kept if it equals the max in a 7-frame (+/-3) window and
    logit > 0, matching F.max_pool1d(logits, 7, 1, 3) with -inf edge padding."""
    n = logits.shape[0]
    peaks = []
    neg_inf = float("-inf")
    for i in range(n):
        lo = max(0, i - 3)
        hi = min(n, i + 4)  # exclusive
        window_max = neg_inf
        for j in range(lo, hi):
            if logits[j] > window_max:
                window_max = logits[j]
        if logits[i] == window_max and logits[i] > 0.0:
            peaks.append(i)
    return np.array(peaks, dtype=int)


def postprocess_minimal(beat_logits: np.ndarray,
                        downbeat_logits: np.ndarray) -> tuple[np.ndarray, np.ndarray]:
    beat_peaks = local_maxima_peak_frames(beat_logits)
    downbeat_peaks = local_maxima_peak_frames(downbeat_logits)

    beat_frames = deduplicate_peaks(beat_peaks, width=1)
    downbeat_frames = deduplicate_peaks(downbeat_peaks, width=1)

    beat_times = beat_frames / FPS
    downbeat_times = downbeat_frames / FPS

    if len(beat_times) > 0:
        for i, d_time in enumerate(downbeat_times):
            beat_idx = int(np.argmin(np.abs(beat_times - d_time)))
            downbeat_times[i] = beat_times[beat_idx]
    downbeat_times = np.unique(downbeat_times)
    return beat_times, downbeat_times


def compute_bpm_confidence(beat_times: np.ndarray) -> tuple[float, float]:
    """Project-specific BPM/confidence from detected beat intervals.

    Candidates 60/dt with x2 and /2 aliases, log2 histogram peak, octave
    ambiguity penalises confidence; canonical band [70, 180] is preferred.
    """
    if len(beat_times) < 2:
        return 0.0, 0.0
    intervals = np.diff(beat_times)
    intervals = intervals[intervals > 0]
    if intervals.size == 0:
        return 0.0, 0.0

    base = 60.0 / intervals
    candidates = np.concatenate([base / 2.0, base, base * 2.0])
    logb = np.log2(candidates)

    lo, hi = math.log2(30.0), math.log2(300.0)
    bin_width = 0.05
    bins = np.arange(lo, hi + bin_width, bin_width)
    counts, edges = np.histogram(logb, bins=bins)
    total = int(counts.sum())
    if total == 0:
        return 0.0, 0.0
    peak_idx = int(np.argmax(counts))
    peak_log = 0.5 * (edges[peak_idx] + edges[peak_idx + 1])
    bpm = float(2.0 ** peak_log)

    peak_count = int(counts[peak_idx])
    confidence = peak_count / total

    # octave ambiguity: how much mass sits one octave above/below the peak
    oct_hi = math.log2(2.0)
    def mass_near(center: float) -> int:
        return int(np.count_nonzero(np.abs(logb - center) <= bin_width))

    ambiguity = max(mass_near(peak_log + oct_hi), mass_near(peak_log - oct_hi))
    ambiguity = ambiguity / max(peak_count, 1)
    confidence = confidence * (1.0 - 0.5 * min(ambiguity, 1.0))
    confidence = float(min(max(confidence, 0.0), 1.0))

    # prefer the canonical 70-180 BPM band via aliases
    if not (70.0 <= bpm <= 180.0):
        for alias in (bpm / 4.0, bpm / 2.0, bpm * 2.0, bpm * 4.0):
            if 70.0 <= alias <= 180.0:
                bpm = float(alias)
                break
    return bpm, confidence


# ---------------------------------------------------------------------------
# upstream chunking / aggregation replicas (numpy)
#
# beat_this.inference cannot be imported here: it imports soxr, whose pinned
# 0.3.7 wheel is built against NumPy 1.x and fails to import under NumPy 2.1.3
# (ABI break). split_piece / aggregate_prediction are therefore replicated
# exactly (same start indices, zero-padding, border discard, keep_first
# semantics) so the ONNX input chunks match the pinned upstream pipeline.
# Postprocessor(type="minimal", fps=50) IS imported from the pinned upstream
# package (beat_this.model.postprocessor pulls in no soxr).
def split_piece_np(spect, chunk_size, border_size=6, avoid_short_end=True):
    """Replica of beat_this.inference.split_piece over a numpy [T,128] spect."""
    t = spect.shape[0]
    step = chunk_size - 2 * border_size
    starts = np.arange(-border_size, t - border_size, step)
    if avoid_short_end and t > step:
        starts[-1] = t - (chunk_size - border_size)
    chunks = []
    for start in starts:
        chunk = spect[max(start, 0):min(start + chunk_size, t)]
        left = max(0, -start)
        right = max(0, min(border_size, start + chunk_size - t))
        if left > 0 or right > 0:
            chunk = np.pad(chunk, ((left, right), (0, 0)), mode="constant")
        chunks.append(chunk)
    return chunks, [int(s) for s in starts]


def aggregate_prediction_np(pred_chunks, starts, full_size, chunk_size,
                            border_size, overlap_mode="keep_first"):
    """Replica of beat_this.inference.aggregate_prediction over numpy logits."""
    if border_size > 0:
        pred_chunks = [
            {"beat": p["beat"][border_size:-border_size],
             "downbeat": p["downbeat"][border_size:-border_size]}
            for p in pred_chunks
        ]
    beat = np.full(full_size, -1000.0, dtype=np.float64)
    downbeat = np.full(full_size, -1000.0, dtype=np.float64)
    if overlap_mode == "keep_first":
        pred_chunks = list(reversed(list(pred_chunks)))
        starts = list(reversed(list(starts)))
    for start, pchunk in zip(starts, pred_chunks):
        beat[start + border_size:start + chunk_size - border_size] = pchunk["beat"]
        downbeat[start + border_size:start + chunk_size - border_size] = pchunk["downbeat"]
    return beat, downbeat


# ---------------------------------------------------------------------------
# golden generation
# ---------------------------------------------------------------------------
def generate_golden(onnx_path: Path, model_sha256: str, model_size: int) -> dict:
    """Deterministic model-level golden (Ruling 6 + finding 1/5).

    Uses the pinned upstream chunking/aggregation semantics
    (split_piece: chunk 1500, border 6, zero padding, avoid_short_end=True;
    aggregate_prediction: discard 6 each side, keep_first) so ONNX sees the
    same padded chunk inputs as the C++ detector / upstream, then applies the
    pinned upstream ``Postprocessor(type="minimal", fps=50)`` to produce the
    expected beat/downbeat arrays. The upstream commit and the official
    postprocessor identity are recorded in the golden metadata.

    ``load_model()``/``load_upstream()`` must have run first (main() guarantees
    this; a standalone driver should call load_upstream before generate_golden)
    so that ``beat_this.model.postprocessor`` is importable.
    """
    import torch

    # Pinned upstream Postprocessor (minimal, fps=50). Imported here (not at
    # module top) so the script only depends on it when generating the golden.
    from beat_this.model.postprocessor import Postprocessor

    samples = make_waveform()
    frames = frames_from_waveform(samples)  # [T, 128]
    num_frames = int(frames.shape[0])

    # Upstream chunking: split_piece (chunk 1500, border 6, zero padding,
    # avoid_short_end=True). Each input tensor is bounded by one chunk + its
    # borders — never the whole spectrogram (Ruling 5).
    chunks, starts = split_piece_np(frames, CHUNK_SIZE, BORDER_SIZE,
                                    avoid_short_end=True)

    so = ort.SessionOptions()
    so.intra_op_num_threads = 1
    so.inter_op_num_threads = 1
    session = ort.InferenceSession(
        str(onnx_path), so, providers=["CPUExecutionProvider"]
    )

    # Run ORT on each chunk (bounded input).
    pred_chunks = []
    for chunk in chunks:
        bt, bdb = session.run(
            None, {"input_spectrogram": chunk[None, ...].astype(np.float32)}
        )
        pred_chunks.append({
            "beat": np.asarray(bt).reshape(-1).astype(np.float64),
            "downbeat": np.asarray(bdb).reshape(-1).astype(np.float64),
        })

    # aggregate_prediction: discard 6 each side, keep_first semantics.
    beat_logits, downbeat_logits = aggregate_prediction_np(
        pred_chunks, starts, num_frames, CHUNK_SIZE, BORDER_SIZE,
        overlap_mode="keep_first")

    # Pinned upstream Postprocessor(type="minimal", fps=50).
    pp = Postprocessor(type="minimal", fps=FPS)
    beat_times, downbeat_times = pp(
        torch.from_numpy(beat_logits), torch.from_numpy(downbeat_logits)
    )
    beat_times = np.asarray(beat_times, dtype=np.float64)
    downbeat_times = np.asarray(downbeat_times, dtype=np.float64)

    bpm, confidence = compute_bpm_confidence(beat_times)

    golden = {
        "model_id": "beat_this_small0",
        "model_filename": ONNX_FILENAME,
        "model_sha256": model_sha256,
        "model_size_bytes": model_size,
        "opset": OPSET,
        "sample_rate": SAMPLE_RATE,
        "duration_seconds": 16.0,
        "seed": 20261124,
        "grid_bpm": 120.0,
        "fps": FPS,
        "n_fft": 1024,
        "hop_length": 441,
        "mel_bands": 128,
        "f_min": 30.0,
        "f_max": 11000.0,
        "num_frames": num_frames,
        "num_samples": int(samples.shape[0]),
        "frames": [[float(v) for v in row] for row in frames.tolist()],
        "expected_beats": [float(v) for v in beat_times.tolist()],
        "expected_downbeats": [float(v) for v in downbeat_times.tolist()],
        "expected_bpm": bpm,
        "expected_confidence": confidence,
        # Pinned upstream provenance — makes the golden a genuine upstream
        # oracle rather than an oracle generated by the C++ port (finding 1).
        "upstream": {
            "repository": "https://github.com/CPJKU/beat_this",
            "commit": "b95c8ab0c58c2d9fcfd40508ae8dffbc05ac4f5c",
            "postprocessor": "beat_this.model.postprocessor.Postprocessor(type='minimal', fps=50)",
            "chunking": {
                "split_piece": {
                    "chunk_size": CHUNK_SIZE,
                    "border_size": BORDER_SIZE,
                    "avoid_short_end": True,
                },
                "aggregate_prediction": {
                    "border_discard": BORDER_SIZE,
                    "overlap_mode": "keep_first",
                },
            },
        },
        "versions": {
            "torch": torch.__version__,
            "torchaudio": importlib.metadata.version("torchaudio"),
            "onnx": onnx.__version__,
            "onnxruntime": ort.__version__,
            "numpy": np.__version__,
        },
    }
    return golden


# ---------------------------------------------------------------------------
# manifest
# ---------------------------------------------------------------------------
def write_manifest(onnx_path: Path, max_parity_error: float) -> dict:
    sha = sha256_file(onnx_path)
    size = onnx_path.stat().st_size
    manifest = {
        "model_id": "beat_this_small0",
        "model_version": "1",
        "filename": ONNX_FILENAME,
        "sha256": sha,
        "size_bytes": size,
        "opset": OPSET,
        "inputs": [{"name": "input_spectrogram", "shape": [1, -1, 128]}],
        "outputs": [
            {"name": "beat", "shape": [-1, -1]},
            {"name": "downbeat", "shape": [-1, -1]},
        ],
        "checkpoint": {
            "url": CHECKPOINT_URL,
            "sha256": CHECKPOINT_SHA256,
            "size_bytes": CHECKPOINT_SIZE_BYTES,
        },
        "upstream": {
            "repository": "https://github.com/CPJKU/beat_this",
            "commit": "b95c8ab0c58c2d9fcfd40508ae8dffbc05ac4f5c",
            "license": "MIT",
            "license_notice": "Copyright (c) 2024 Institute of Computational Perception, JKU Linz, Austria",
        },
        "exporter": {
            # Versoes do AMBIENTE que exportou este artefacto — nao valores
            # escritos a mao. H2: um literal hardcoded pode divergir do que
            # foi mesmo usado; o `producer_version` do proprio ONNX e a
            # verdade de campo. `tools/verify_toolchain_contract.py` compara
            # estes valores com `REQUIRED_VERSIONS` e com os pins.
            "torch": base_version (torch.__version__),
            "torchaudio": base_version (importlib.metadata.version ("torchaudio")),
            "onnx": base_version (onnx.__version__),
            "onnxruntime": base_version (ort.__version__),
            "numpy": base_version (np.__version__),
            "exporter_kind": "torch.onnx.export legacy",
            "opset": OPSET,
        },
        "parity": {
            "frame_counts": PARITY_FRAME_COUNTS,
            "max_abs_logit_error": max_parity_error,
            "threshold": PARITY_THRESHOLD,
        },
    }
    MODELS_DIR.mkdir(parents=True, exist_ok=True)
    text = json.dumps(manifest, sort_keys=True, indent=2) + "\n"
    MANIFEST_PATH.write_text(text, encoding="utf-8")
    print(f"[export] manifest written: {MANIFEST_PATH}")
    return manifest


# ---------------------------------------------------------------------------
# main
# ---------------------------------------------------------------------------
def main() -> int:
    check_versions()

    with tempfile.TemporaryDirectory() as td:
        td_path = Path(td)
        ckpt_path = fetch_verified(
            CHECKPOINT_URL, CHECKPOINT_SHA256, CHECKPOINT_SIZE_BYTES,
            td_path / "small0.ckpt", "checkpoint"
        )
        tarball_path = fetch_verified(
            UPSTREAM_TARBALL_URL, UPSTREAM_TARBALL_SHA256,
            UPSTREAM_TARBALL_SIZE_BYTES, td_path / "beat_this_src.tar.gz",
            "upstream tarball"
        )
        src_dir = td_path / "src"
        src_dir.mkdir()
        with tarfile.open(tarball_path, "r:gz") as tar:
            tar.extractall(src_dir)

        model = load_model(ckpt_path, src_dir)

        MODELS_DIR.mkdir(parents=True, exist_ok=True)
        onnx_path = MODELS_DIR / ONNX_FILENAME
        export_onnx(model, onnx_path)
        max_parity_error = parity_check(model, onnx_path)
        manifest = write_manifest(onnx_path, max_parity_error)

        golden = generate_golden(
            onnx_path, manifest["sha256"], manifest["size_bytes"]
        )
        GOLDEN_PATH.parent.mkdir(parents=True, exist_ok=True)
        gtext = json.dumps(golden, sort_keys=True, indent=2) + "\n"
        GOLDEN_PATH.write_text(gtext, encoding="utf-8")
        print(
            f"[export] golden written: {GOLDEN_PATH} "
            f"({golden['num_frames']} frames, "
            f"{len(golden['expected_beats'])} beats, "
            f"{len(golden['expected_downbeats'])} downbeats, "
            f"BPM={golden['expected_bpm']:.3f})"
        )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

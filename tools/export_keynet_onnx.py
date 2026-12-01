#!/usr/bin/env python3
"""Exporta o KeyNet (openkeyscan3.pt, rekordcloud/openkeyscan-analyzer) para ONNX.

Pipeline reprodutível e com hash fixado para a Task 7b (Rulings do Controller):

1. Baixa/verifica o checkpoint ``openkeyscan3.pt`` (SHA-256 + tamanho);
2. Reconstrói o KeyNet a partir de ``model.py`` do upstream
   (``num_classes=24``, ``in_channels=1``, ``Nf=64``, ``p=0.3``) e carrega o
   state-dict estritamente;
3. Exporta opset 18 com uma única entrada ``cqt`` em ``[1, 1, 105, -1]``
   (log-magnitude CQT, já calculada em C++ pelo pipeline) e saída ``logits``
   em ``[1, 24]`` (sem softmax — o softmax e o argmax ficam no C++);
4. Executa ``onnx.checker.check_model``;
5. Paridade PyTorch vs single-threaded ONNX Runtime em frames sintéticos,
   exigindo erro absoluto máximo nos logits < 1e-4;
6. Escreve/atualiza ``models/openkeyscan3.onnx`` e
   ``models/openkeyscan3_manifest.json``.

Execute a partir da raiz do repositorio:

    python tools/export_keynet_onnx.py

Requer ``torch==2.15.0+cpu``, ``onnx==1.23.2``,
``onnxruntime==1.32.0`` e ``numpy==2.5.5`` (todos CPU). Os pins
versionados estao em ``tools/requirements-keynet.txt`` e o gate
``tools/verify_toolchain_contract.py`` verifica que o exportador, o
manifesto e os pins dizem a mesma coisa.
"""

from __future__ import annotations

import hashlib
import json
import math
import os
import sys
import urllib.request
from pathlib import Path

import numpy as np
import onnx
import onnxruntime as ort
import torch

REPO_ROOT = Path(__file__).resolve().parent.parent
MODELS_DIR = REPO_ROOT / "models"
ONNX_FILENAME = "openkeyscan3.onnx"
MANIFEST_PATH = MODELS_DIR / "openkeyscan3_manifest.json"

# ---------------------------------------------------------------------------
# Contrato fixado (task-7b-brief.md + Rulings do Controller)
# ---------------------------------------------------------------------------
CHECKPOINT_URL = (
    "https://raw.githubusercontent.com/rekordcloud/openkeyscan-analyzer/"
    "master/checkpoints/openkeyscan3.pt"
)
# SHA-256 verificada no download de 2026-11-25 (ficheiro em models/openkeyscan3.pt)
CHECKPOINT_SHA256 = (
    "5610691be2b3aa21764c5978ca0c2524fcdbf600f09dcbda6c2da937745db600"
)
CHECKPOINT_SIZE_BYTES = 18830452

UPSTREAM_REPO = "https://github.com/rekordcloud/openkeyscan-analyzer"
UPSTREAM_COMMIT = "master"

OPSET = 18
PARITY_FRAME_COUNTS = [61, 300, 1200]
PARITY_THRESHOLD = 1e-4

REQUIRED_VERSIONS = {
    "torch": "2.15.0+cpu",
    "onnx": "1.23.2",
    "onnxruntime": "1.32.0",
    "numpy": "2.5.5",
}

# Parâmetros do modelo (não inventar — vêm do upstream model.py/eval.py)
NUM_CLASSES = 24
IN_CHANNELS = 1
NF = 64
P = 0.3

# Mapeamento Camelot do upstream (dataset.py::CAMELOT_MAPPING): minor 0..11,
# major 12..23. Copiado para o manifesto para que o C++ use a mesma ordem.
CAMELOT_MAPPING = {
    "G# minor": 0, "Ab minor": 0, "D# minor": 1, "Eb minor": 1,
    "A# minor": 2, "Bb minor": 2, "F minor": 3, "C minor": 4,
    "G minor": 5, "D minor": 6, "A minor": 7, "E minor": 8,
    "B minor": 9, "F# minor": 10, "Gb minor": 10, "C# minor": 11,
    "Db minor": 11, "B major": 12, "F# major": 13, "Gb major": 13,
    "C# major": 14, "Db major": 14, "G# major": 15, "Ab major": 15,
    "D# major": 16, "Eb major": 16, "A# major": 17, "Bb major": 17,
    "F major": 18, "C major": 19, "G major": 20, "D major": 21,
    "A major": 22, "E major": 23,
}

# Índice -> (notação clássica, Camelot) — ordem fixa pelo treino.
# minor: 0=G#m/Abm ... 11=C#m/Dbm ; major: 12=B ... 23=E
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


# ---------------------------------------------------------------------------
# helpers
# ---------------------------------------------------------------------------
def base_version(version: str) -> str:
    """Versao sem a tag local PEP 440 (`2.15.0+cpu` -> `2.15.0`).

    O `torch.onnx.export` grava a versao SEM a tag local no campo
    `producer_version` do ONNX; o pip instala o build CPU como `2.15.0+cpu`.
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
    """Baixa ``url`` para ``dest`` (reutiliza cópia válida em cache) e verifica."""
    if dest.exists():
        actual = sha256_file(dest)
        if actual == expected_sha256 and dest.stat().st_size == expected_size:
            print(f"[export] {label}: cópia em cache já verificada ({dest})")
            return dest
    print(f"[export] {label}: baixando {url}")
    download(url, dest)
    actual = sha256_file(dest)
    if actual != expected_sha256:
        raise SystemExit(
            f"[export] {label}: SHA-256 divergente: obtido {actual}, "
            f"esperado {expected_sha256}"
        )
    if dest.stat().st_size != expected_size:
        raise SystemExit(
            f"[export] {label}: tamanho divergente: obtido {dest.stat().st_size}, "
            f"esperado {expected_size}"
        )
    print(f"[export] {label}: verificado {dest} ({dest.stat().st_size} bytes)")
    return dest


def check_versions() -> None:
    import importlib.metadata as md

    actual = {}
    for name in REQUIRED_VERSIONS:
        try:
            actual[name] = md.version(name)
        except md.PackageNotFoundError:
            actual[name] = "<não instalado>"
    ok = True
    for name, required in REQUIRED_VERSIONS.items():
        got = actual[name]
        # A comparacao ignora a tag local PEP 440 (`2.15.0+cpu` vs
        # `2.15.0`): o pip instala o build CPU do PyTorch com a tag, e o
        # `producer_version` do ONNX grava a versao sem ela. Exigir a
        # igualdade literal rejeitaria o ambiente correto.
        status = "OK" if base_version (got) == base_version (required) else "NAO ESPERADO"
        if base_version (got) != base_version (required):
            ok = False
        print(f"[export]   {name}: {got} (requerido {required}) [{status}]")
    if not ok:
        raise SystemExit(
            "[export] versões Python do ambiente não atendem ao contrato; "
            "instale-as a partir de tools/requirements-keynet.txt antes de "
            "re-executar"
        )


# ---------------------------------------------------------------------------
# Modelo (reconstruído do upstream model.py)
# ---------------------------------------------------------------------------
class BasicConv2d(torch.nn.Module):
    def __init__(self, in_channels, out_channels, kernel_size):
        super().__init__()
        self.conv = torch.nn.Conv2d(
            in_channels=in_channels,
            out_channels=out_channels,
            kernel_size=kernel_size,
            padding="same",
            bias=False,
        )
        self.bn = torch.nn.BatchNorm2d(out_channels)
        self.elu = torch.nn.ELU(inplace=True)

    def forward(self, x):
        x = self.conv(x)
        x = self.bn(x)
        x = self.elu(x)
        return x


class KeyNet(torch.nn.Module):
    def __init__(self, num_classes=24, in_channels=1, Nf=64, p=0.3):
        super().__init__()
        self.conv1 = BasicConv2d(in_channels, Nf, kernel_size=5)
        self.conv2 = BasicConv2d(Nf, Nf, kernel_size=3)
        self.pool1 = torch.nn.MaxPool2d(2)
        self.dropout1 = torch.nn.Dropout2d(p=p)

        self.conv3 = BasicConv2d(Nf, 2 * Nf, kernel_size=3)
        self.conv4 = BasicConv2d(2 * Nf, 2 * Nf, kernel_size=3)
        self.pool2 = torch.nn.MaxPool2d(2)
        self.dropout2 = torch.nn.Dropout2d(p=p)

        self.conv5 = BasicConv2d(2 * Nf, 4 * Nf, kernel_size=3)
        self.conv6 = BasicConv2d(4 * Nf, 4 * Nf, kernel_size=3)
        self.pool3 = torch.nn.MaxPool2d(2)
        self.dropout3 = torch.nn.Dropout2d(p=p)

        self.conv7 = BasicConv2d(4 * Nf, 8 * Nf, kernel_size=3)
        self.dropout4 = torch.nn.Dropout2d(p=p)
        self.conv8 = BasicConv2d(8 * Nf, 8 * Nf, kernel_size=3)
        self.dropout5 = torch.nn.Dropout2d(p=p)

        self.conv9 = BasicConv2d(8 * Nf, num_classes, kernel_size=1)
        self.global_avgpool = torch.nn.AdaptiveAvgPool2d((1, 1))

    def forward(self, x):
        x = self.conv1(x)
        x = self.conv2(x)
        x = self.pool1(x)
        x = self.dropout1(x)

        x = self.conv3(x)
        x = self.conv4(x)
        x = self.pool2(x)
        x = self.dropout2(x)

        x = self.conv5(x)
        x = self.conv6(x)
        x = self.pool3(x)
        x = self.dropout3(x)

        x = self.conv7(x)
        x = self.dropout4(x)
        x = self.conv8(x)
        x = self.dropout5(x)
        x = self.conv9(x)

        x = self.global_avgpool(x)
        x = torch.flatten(x, 1)
        return x


def load_model(checkpoint_path: Path) -> KeyNet:
    model = KeyNet(num_classes=NUM_CLASSES, in_channels=IN_CHANNELS, Nf=NF, p=P)
    state_dict = torch.load(str(checkpoint_path), map_location="cpu", weights_only=True)
    model.load_state_dict(state_dict, strict=True)
    model.eval()
    print(f"[export] KeyNet carregado de {checkpoint_path} "
          f"(Nf={NF}, p={P}, classes={NUM_CLASSES})")
    return model


class _KeyNetOnnxWrapper(torch.nn.Module):
    """Expõe o KeyNet com entradas/saídas nomeadas para o ONNX."""

    def __init__(self, model: KeyNet):
        super().__init__()
        self.model = model

    def forward(self, cqt):  # noqa: D401
        return self.model(cqt)


def export_onnx(model: KeyNet, onnx_path: Path) -> None:
    wrapper = _KeyNetOnnxWrapper(model)
    wrapper.eval()
    # Entrada: [batch=1, canal=1, freq=105, tempo=T dinâmico]
    dummy = torch.randn(1, 1, 105, 300)
    with torch.inference_mode():
        torch.onnx.export(
            wrapper,
            dummy,
            str(onnx_path),
            input_names=["cqt"],
            output_names=["logits"],
            opset_version=OPSET,
            dynamic_axes={
                "cqt": {0: "batch", 3: "T"},
                "logits": {0: "batch"},
            },
            # O exportador legacy (dynamo=False) não exige onnxscript e é o
            # mesmo usado pelo exportador do Beat This! (task-5).
            dynamo=False,
        )
    onnx_model = onnx.load(str(onnx_path))
    onnx.checker.check_model(onnx_model)
    print(f"[export] ONNX exportado + verificado: {onnx_path}")


def parity_check(model: KeyNet, onnx_path: Path) -> float:
    """PyTorch vs ONNX Runtime (single-thread) em espectros sintéticos."""
    wrapper = _KeyNetOnnxWrapper(model)
    wrapper.eval()

    so = ort.SessionOptions()
    so.intra_op_num_threads = 1
    so.inter_op_num_threads = 1
    session = ort.InferenceSession(
        str(onnx_path), so, providers=["CPUExecutionProvider"]
    )

    max_error = 0.0
    torch.manual_seed(20261125)
    for n in PARITY_FRAME_COUNTS:
        x = torch.randn(1, 1, 105, n)
        with torch.inference_mode():
            pt_logits = wrapper(x)
        ort_out = session.run(None, {"cqt": x.numpy()})
        e = float(np.max(np.abs(pt_logits.numpy() - ort_out[0])))
        max_error = max(max_error, e)
        print(f"[export] paridade n={n}: max_abs_logit_err={e:.3e}")
    if max_error >= PARITY_THRESHOLD:
        raise SystemExit(
            f"[export] paridade falhou: erro absoluto máximo {max_error:.3e} "
            f">= {PARITY_THRESHOLD}"
        )
    print(f"[export] paridade OK: erro absoluto máximo {max_error:.3e}")
    return max_error


# ---------------------------------------------------------------------------
# manifesto
# ---------------------------------------------------------------------------
def write_manifest(onnx_path: Path, max_parity_error: float) -> dict:
    sha = sha256_file(onnx_path)
    size = onnx_path.stat().st_size
    manifest = {
        "model_id": "openkeyscan3",
        "model_version": "1",
        "filename": ONNX_FILENAME,
        "sha256": sha,
        "size_bytes": size,
        "opset": OPSET,
        "inputs": [{"name": "cqt", "shape": [1, 1, 105, -1]}],
        "outputs": [{"name": "logits", "shape": [1, 24]}],
        "checkpoint": {
            "url": CHECKPOINT_URL,
            "sha256": CHECKPOINT_SHA256,
            "size_bytes": CHECKPOINT_SIZE_BYTES,
        },
        "upstream": {
            "repository": UPSTREAM_REPO,
            "commit": UPSTREAM_COMMIT,
            "license": "MIT",
            "license_notice": "Copyright (c) 2025 Alexander Sommer",
        },
        "classes": {
            "count": NUM_CLASSES,
            "index_to_classical": INDEX_TO_CLASSICAL,
            "index_to_camelot": INDEX_TO_CAMELOT,
            "camelot_mapping": CAMELOT_MAPPING,
        },
        "exporter": {
            # Versoes do AMBIENTE que exportou este artefacto — nao valores
            # escritos a mao. H2: um literal hardcoded pode divergir do que
            # foi mesmo usado; o `producer_version` do proprio ONNX e a
            # verdade de campo. `tools/verify_toolchain_contract.py` compara
            # estes valores com `REQUIRED_VERSIONS` e com os pins.
            "torch": base_version (torch.__version__),
            "onnx": base_version (onnx.__version__),
            "onnxruntime": base_version (ort.__version__),
            "numpy": base_version (np.__version__),
            "exporter_kind": "torch.onnx.export",
            "opset": OPSET,
            "architecture": "KeyNet(num_classes=24, in_channels=1, Nf=64, p=0.3)",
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
    print(f"[export] manifesto escrito: {MANIFEST_PATH}")
    return manifest


# ---------------------------------------------------------------------------
# main
# ---------------------------------------------------------------------------
def main() -> int:
    check_versions()

    MODELS_DIR.mkdir(parents=True, exist_ok=True)
    ckpt_path = MODELS_DIR / "openkeyscan3.pt"
    fetch_verified(
        CHECKPOINT_URL, CHECKPOINT_SHA256, CHECKPOINT_SIZE_BYTES,
        ckpt_path, "checkpoint openkeyscan3.pt",
    )

    model = load_model(ckpt_path)

    onnx_path = MODELS_DIR / ONNX_FILENAME
    export_onnx(model, onnx_path)
    max_parity_error = parity_check(model, onnx_path)
    write_manifest(onnx_path, max_parity_error)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

#!/usr/bin/env python3
"""Gate do contrato do toolchain Python de exportacao de modelos.

H2 da auditoria 2026-11-30: o toolchain Python nao era reproduzivel. Os
exportadores declaravam versoes exigidas, os manifestos gravavam versoes
HARDCODED (que podiam divergir do artefacto exportado) e nao havia qualquer
ficheiro de pins no repositorio.

Este gate verifica, para cada exportador:

1. as versoes exigidas no exportador (`REQUIRED_VERSIONS`);
2. as versoes gravadas no manifesto do modelo (`exporter`);
3. os pins do ficheiro de requirements do exportador;

e exige que as tres coisas coincidam. As versoes sao comparadas SEM a tag
local (`+cpu`): o exportador pode exigir `2.15.0+cpu` (o que o pip instala a
partir do indice CPU do PyTorch) e o manifesto gravar `2.15.0` (o que o
`torch.onnx.export` escreve no campo `producer_version` do ONNX).

Opcionalmente (se o pacote `onnx` estiver disponivel) compara o manifesto com
o `producer_version` do proprio ONNX — a verdade de campo do artefacto.

So stdlib: corre em qualquer Python, sem as dependencias de ML.

    python tools/verify_toolchain_contract.py

Sai com 0 se o contrato estiver intacto, 1 caso contrario.
"""

from __future__ import annotations

import ast
import json
import sys
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent

# exportador -> (manifesto, ficheiro de pins)
EXPORTERS = {
    "keynet": (
        REPO_ROOT / "tools" / "export_keynet_onnx.py",
        REPO_ROOT / "models" / "openkeyscan3_manifest.json",
        REPO_ROOT / "tools" / "requirements-keynet.txt",
        REPO_ROOT / "models" / "openkeyscan3.onnx",
    ),
    "beat_this": (
        REPO_ROOT / "tools" / "export_beat_this_onnx.py",
        REPO_ROOT / "models" / "manifest.json",
        REPO_ROOT / "tools" / "requirements-beat_this.txt",
        REPO_ROOT / "models" / "beat_this_small0.onnx",
    ),
}


def base_version(version: str) -> str:
    """Versao sem a tag local PEP 440 (`2.15.0+cpu` -> `2.15.0`)."""
    return version.split("+", 1)[0].strip()


def read_required_versions(script: Path) -> dict[str, str]:
    """Le `REQUIRED_VERSIONS` do exportador sem o importar (ast + literal_eval)."""
    tree = ast.parse(script.read_text(encoding="utf-8"), filename=str(script))

    for node in ast.walk(tree):
        if not isinstance(node, ast.Assign):
            continue

        targets = [t.id for t in node.targets if isinstance(t, ast.Name)]
        if "REQUIRED_VERSIONS" not in targets:
            continue

        value = ast.literal_eval(node.value)
        if not isinstance(value, dict):
            break

        return {str(k): str(v) for k, v in value.items()}

    raise SystemExit(f"[contract] {script.name}: REQUIRED_VERSIONS nao encontrado")


def read_requirements(path: Path) -> dict[str, str]:
    """Le os pins `nome==versao` de um ficheiro de requirements."""
    pins: dict[str, str] = {}

    for raw in path.read_text(encoding="utf-8").splitlines():
        line = raw.split("#", 1)[0].strip()
        if not line or line.startswith("-"):
            continue

        if "==" not in line:
            raise SystemExit(f"[contract] {path.name}: pin sem `==`: {raw!r}")

        name, version = line.split("==", 1)
        pins[name.strip().lower()] = version.strip()

    return pins


def read_manifest_versions(manifest: Path) -> dict[str, str]:
    data = json.loads(manifest.read_text(encoding="utf-8"))
    exporter = data.get("exporter", {})

    versions = {
        key: str(value)
        for key, value in exporter.items()
        if key in ("torch", "torchaudio", "onnx", "onnxruntime", "numpy")
    }

    if not versions:
        raise SystemExit(f"[contract] {manifest.name}: bloco `exporter` sem versoes")

    return versions


def read_onnx_producer_version(path: Path) -> str | None:
    """`producer_version` gravado no ONNX, ou None se o pacote `onnx` faltar."""
    try:
        import onnx  # type: ignore
    except Exception:
        return None

    try:
        model = onnx.load(str(path), load_external_data=False)
    except Exception:
        return None

    return str(model.producer_version)


def main() -> int:
    failures: list[str] = []

    for name, (script, manifest, requirements, onnx_path) in EXPORTERS.items():
        print(f"[contract] {name}")

        if not script.exists():
            failures.append(f"{name}: exportador ausente ({script})")
            continue

        required = read_required_versions(script)
        manifest_versions = read_manifest_versions(manifest)

        # 1) pins do requirements vs contrato do exportador
        if not requirements.exists():
            failures.append(
                f"{name}: falta o ficheiro de pins {requirements.name} "
                "(o toolchain nao e reproduzivel sem ele)"
            )
            pins: dict[str, str] = {}
        else:
            pins = read_requirements(requirements)

        for package, required_version in required.items():
            pin = pins.get(package)
            if pin is None:
                failures.append(
                    f"{name}: {package} nao esta pinado em {requirements.name} "
                    f"(o exportador exige {required_version})"
                )
            elif base_version(pin) != base_version(required_version):
                failures.append(
                    f"{name}: pin de {package} divergente: "
                    f"{requirements.name} tem {pin}, o exportador exige {required_version}"
                )

        # 2) manifesto vs contrato do exportador
        for package, required_version in required.items():
            recorded = manifest_versions.get(package)
            if recorded is None:
                failures.append(
                    f"{name}: o manifesto {manifest.name} nao regista a versao de {package}"
                )
            elif base_version(recorded) != base_version(required_version):
                failures.append(
                    f"{name}: manifesto de {package} divergente: "
                    f"{manifest.name} regista {recorded}, o exportador exige {required_version}"
                )

        # 3) manifesto vs o proprio artefacto (verdade de campo, opcional)
        producer = read_onnx_producer_version(onnx_path)
        if producer is None:
            print("   (pacote `onnx` ausente: comparacao com o ONNX ignorada)")
        else:
            recorded_torch = manifest_versions.get("torch")
            if recorded_torch is not None and base_version(recorded_torch) != base_version(producer):
                failures.append(
                    f"{name}: o manifesto regista torch {recorded_torch}, mas o ONNX foi "
                    f"exportado com {producer} (producer_version do proprio artefacto)"
                )
            else:
                print(f"   ONNX producer_version = {producer} (confere com o manifesto)")

    print()

    if failures:
        print("[contract] FALHA:")
        for failure in failures:
            print(f"  - {failure}")
        return 1

    print("[contract] OK: contrato do toolchain intacto")
    return 0


if __name__ == "__main__":
    sys.exit(main())

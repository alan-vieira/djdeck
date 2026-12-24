#!/usr/bin/env python3
"""
Mescla os nós do figma_tree.json no layout.json existente,
atualizando figmaNodes.nodes com todos os nós do Frame 1.
Depois executa o layout_codegen.py.

Uso:
    python tools/merge_figma_nodes.py
"""

import json
import subprocess
import sys
from pathlib import Path

LAYOUT = Path("Source/layout.json")
FIGMA_TREE = Path("figma_tree.json")


def coletar_nos_recursivo(nos, prefixo_nome=""):
    """Retorna lista de nós achatados com id, name, type, x, y, width, height, parent."""
    resultado = []
    for no in nos:
        nome = no.get("name", "sem_nome")
        ident = no.get("id", "")
        tipo = no.get("type", "?")
        x = round(no.get("x", 0), 2)
        y = round(no.get("y", 0), 2)
        w = round(no.get("width", 0), 2)
        h = round(no.get("height", 0), 2)

        # Normalizar nomes para identifiers válidos em C++
        ident_cpp = (
            ident.replace(":", "_")
            .replace("-", "_")
            .replace(" ", "_")
            .replace(".", "_")
            .lower()
        )

        resultado.append(
            {
                "id": ident_cpp or f"node_{len(resultado)}",
                "name": nome,
                "type": tipo.lower(),
                "x": x,
                "y": y,
                "width": w,
                "height": h,
                "parent": prefixo_nome,
            }
        )

        for filho in no.get("children", []):
            resultado.extend(coletar_nos_recursivo([filho], nome))
    return resultado


def encontrar_no(node, nome):
    if node.get("name") == nome:
        return node
    for c in node.get("children", []):
        r = encontrar_no(c, nome)
        if r:
            return r
    return None


def main():
    if not LAYOUT.exists():
        print(f"ERRO: {LAYOUT} não encontrado.")
        sys.exit(1)
    if not FIGMA_TREE.exists():
        print(f"ERRO: {FIGMA_TREE} não encontrado.")
        sys.exit(1)

    with open(LAYOUT, "r", encoding="utf-8") as f:
        layout = json.load(f)

    with open(FIGMA_TREE, "r", encoding="utf-8") as f:
        tree = json.load(f)

    frame1 = encontrar_no(tree, "MainLayout_Full")
    if not frame1:
        print("ERRO: 'MainLayout_Full' não encontrado na árvore do Figma.")
        sys.exit(1)

    # Ajustar coordenadas para origem no canto superior esquerdo do Frame 1
    fx = frame1.get("x", 0)
    fy = frame1.get("y", 0)

    # Coletar todos os nós recursivamente, ajustando coordenadas
    def coletar_ajustado(nos, prefixo_nome=""):
        resultado = []
        for no in nos:
            nome = no.get("name", "sem_nome")
            ident = no.get("id", "")
            tipo = no.get("type", "?")
            x = round(no.get("x", 0) - fx, 2)
            y = round(no.get("y", 0) - fy, 2)
            w = round(no.get("width", 0), 2)
            h = round(no.get("height", 0), 2)

            ident_cpp = (
                ident.replace(":", "_")
                .replace("-", "_")
                .replace(" ", "_")
                .replace(".", "_")
                .lower()
            )

            resultado.append(
                {
                    "id": ident_cpp or f"node_{len(resultado)}",
                    "name": nome,
                    "type": tipo.lower(),
                    "x": x,
                    "y": y,
                    "width": w,
                    "height": h,
                    "parent": prefixo_nome,
                }
            )

            for filho in no.get("children", []):
                resultado.extend(coletar_ajustado([filho], nome))
        return resultado

    nos_flat = coletar_ajustado(frame1.get("children", []))

    # Atualizar figmaNodes
    layout["figmaNodes"]["fileKey"] = "W3Bup5XbRVyM5wH52Ir5Mn"
    layout["figmaNodes"]["canvas"] = {
        "id": "mainLayoutFull",
        "name": "MainLayout_Full",
        "width": round(frame1.get("width", 0), 2),
        "height": round(frame1.get("height", 0), 2),
    }
    layout["figmaNodes"]["nodes"] = nos_flat

    # Atualizar screen
    layout["screen"]["width"] = round(frame1.get("width", 0), 2)
    layout["screen"]["height"] = round(frame1.get("height", 0), 2)

    with open(LAYOUT, "w", encoding="utf-8") as f:
        json.dump(layout, f, indent=2, ensure_ascii=False)

    print(f"figmaNodes.nodes: {len(nos_flat)} nós")
    print(f"screen: {layout['screen']['width']}x{layout['screen']['height']}")
    print(f"Atualizado: {LAYOUT}")

    # Executar o codegen
    resultado = subprocess.run(
        [sys.executable, "tools/layout_codegen.py"],
        capture_output=True, text=True,
    )
    print(resultado.stdout)
    if resultado.returncode != 0:
        print("ERRO no codegen:", resultado.stderr)
        sys.exit(1)

    print("\nPronto.")


if __name__ == "__main__":
    main()

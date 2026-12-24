#!/usr/bin/env python3
"""
Exporta a árvore de nós de um arquivo Figma via REST API para uso no djdeck.

Uso:
    python tools/export_figma_api.py

Requisitos:
    pip install requests
    (ou use o python do projeto que já tenha requests)

Passos antes de rodar:
    1. File key: PMtBwOyK1ojgjNT2vZgu5J  (extraído da URL do proto)
    2. Gere um Personal Access Token no Figma:
       Menu Figma (canto superior esquerdo) → Settings → Personal access tokens
       → Create new token → nome "JUCE Export" → escopo file_read → copie o token.
    3. Rode este script e cole o token quando solicitado.
"""

import json
import os
import sys
from pathlib import Path

try:
    import requests
except ImportError:
    print("ERRO: o módulo 'requests' não está instalado.")
    print("Instale com: pip install requests")
    sys.exit(1)

FILE_KEY = "W3Bup5XbRVyM5wH52Ir5Mn"
API_URL = f"https://api.figma.com/v1/files/{FILE_KEY}"

def extrair_no(node):
    """Extrai campos relevantes de um nó do Figma para o layout do djdeck."""
    out = {
        "id": node.get("id"),
        "name": node.get("name"),
        "type": node.get("type"),
    }

    bbox = node.get("absoluteBoundingBox")
    if bbox:
        out["x"] = bbox.get("x", 0)
        out["y"] = bbox.get("y", 0)
        out["width"] = bbox.get("width", 0)
        out["height"] = bbox.get("height", 0)

    # Preenchimentos (cores)
    fills = node.get("fills")
    if fills:
        out["fills"] = fills

    # Bordas
    strokes = node.get("strokes")
    if strokes:
        out["strokes"] = strokes

    # Peso da borda
    stroke_weight = node.get("strokeWeight")
    if stroke_weight is not None:
        out["strokeWeight"] = stroke_weight

    # Estilo de texto
    style = node.get("style")
    if style:
        out["style"] = style

    # Texto (para labels, botões, etc.)
    characters = node.get("characters")
    if characters is not None:
        out["characters"] = characters

    # Auto layout
    layout_mode = node.get("layoutMode")
    if layout_mode and layout_mode != "NONE":
        out["layoutMode"] = layout_mode
        out["paddingLeft"] = node.get("paddingLeft", 0)
        out["paddingRight"] = node.get("paddingRight", 0)
        out["paddingTop"] = node.get("paddingTop", 0)
        out["paddingBottom"] = node.get("paddingBottom", 0)
        out["itemSpacing"] = node.get("itemSpacing", 0)
        out["primaryAxisAlignItems"] = node.get("primaryAxisAlignItems")
        out["counterAxisAlignItems"] = node.get("counterAxisAlignItems")
        out["layoutWrap"] = node.get("layoutWrap")

    # Filhos
    children = node.get("children")
    if children:
        out["children"] = [extrair_no(c) for c in children]

    return out


def main():
    token = os.environ.get("FIGMA_TOKEN") or input("Cole seu Personal Access Token do Figma: ").strip()
    if not token:
        print("Token não informado. Abortando.")
        sys.exit(1)

    headers = {"X-Figma-Token": token}
    print(f"Consultando a API do Figma (file key: {FILE_KEY})...")

    try:
        resp = requests.get(API_URL, headers=headers, timeout=60)
    except requests.RequestException as e:
        print(f"ERRO de rede: {e}")
        sys.exit(1)

    if resp.status_code != 200:
        print(f"ERRO na API: HTTP {resp.status_code}")
        print(resp.text[:1000])
        sys.exit(1)

    file_data = resp.json()
    document = file_data.get("document", {})
    canvas = file_data.get("canvas", {}) or {}

    # Salva a resposta bruta completa (para referência/depuração)
    raw_path = Path("figma_tree_raw.json")
    with open(raw_path, "w", encoding="utf-8") as f:
        json.dump(file_data, f, indent=2, ensure_ascii=False)
    print(f"Resposta bruta salva em: {raw_path}")

    # Extrai árvore simplificada a partir do nó raiz do canvas
    raiz = {
        "id": document.get("id"),
        "name": document.get("name"),
        "type": document.get("type"),
        "x": 0,
        "y": 0,
        "width": canvas.get("width", 0),
        "height": canvas.get("height", 0),
        "children": [],
    }

    if "children" in document:
        raiz["children"] = [extrair_no(c) for c in document["children"]]

    tree_path = Path("figma_tree.json")
    with open(tree_path, "w", encoding="utf-8") as f:
        json.dump(raiz, f, indent=2, ensure_ascii=False)

    print(f"Árvore de nós salva em: {tree_path}")
    print(f"Nó raiz: {raiz['name']} ({raiz['width']}x{raiz['height']})")
    print(f"Filhos diretos: {len(raiz['children'])}")
    print()
    print("Próximo passo: envie o arquivo figma_tree.json para conversão em layout.json + LayoutConfig.hpp.")


if __name__ == "__main__":
    main()

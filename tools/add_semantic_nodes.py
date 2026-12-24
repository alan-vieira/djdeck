#!/usr/bin/env python3
"""
Adiciona nós semânticos ao Source/layout.json usando o mapeamento em tools/semantic_mapping.json.

Cada nó semântico recebe uma entrada própria no figmaNodes.nodes com o id semântico
(ex: 'cue1') e as mesmas coordenadas do nó raw do Figma correspondente. Isso permite
que o C++ referencie figmaNodecue1, figmaNodejog1, etc. diretamente.

Uso:
    python tools/add_semantic_nodes.py
"""

import json
from pathlib import Path

LAYOUT = Path("Source/layout.json")
MAPPING = Path("tools/semantic_mapping.json")


def main():
    if not LAYOUT.exists():
        print(f"ERRO: {LAYOUT} não encontrado.")
        return 1
    if not MAPPING.exists():
        print(f"ERRO: {MAPPING} não encontrado.")
        return 1

    with open(LAYOUT, "r", encoding="utf-8") as f:
        layout = json.load(f)

    with open(MAPPING, "r", encoding="utf-8") as f:
        mapping = json.load(f)

    # Indexar nós raw por raw_id (ex: '147:993' -> nó)
    raw_by_id = {}
    for n in layout["figmaNodes"]["nodes"]:
        raw_by_id[n["id"]] = n

    semantic = mapping["semantic_nodes"]
    added = 0
    skipped = 0

    for sem_id, info in semantic.items():
        # Se já existe um nó com esse id semântico, pular
        if sem_id in raw_by_id:
            skipped += 1
            continue

        raw_id = info.get("raw_id")
        if raw_id:
            raw_node = raw_by_id.get(raw_id)
            if raw_node is None:
                print(f"AVISO: raw_id '{raw_id}' não encontrado para '{sem_id}', pulando.")
                skipped += 1
                continue

            # Adicionar nó semântico com dados do nó raw (arredondado para int)
            layout["figmaNodes"]["nodes"].append({
                "id": sem_id,
                "name": info["name"],
                "type": info["type"],
                "x": round(raw_node["x"]),
                "y": round(raw_node["y"]),
                "width": round(raw_node["width"]),
                "height": round(raw_node["height"]),
                "parent": raw_node.get("parent"),
                "raw_id": raw_id,
            })
            added += 1
        elif "x" in info and "y" in info:
            # Nó com coordenadas diretas no mapeamento (ex: quantize Q)
            layout["figmaNodes"]["nodes"].append({
                "id": sem_id,
                "name": info["name"],
                "type": info["type"],
                "x": round(info["x"]),
                "y": round(info["y"]),
                "width": round(info["width"]),
                "height": round(info["height"]),
                "parent": info.get("parent"),
                "raw_id": None,
            })
            added += 1
        else:
            # Nó placeholder (não existe no Figma) - usar coordenadas do mapeamento
            layout["figmaNodes"]["nodes"].append({
                "id": sem_id,
                "name": info["name"],
                "type": info["type"],
                "x": info.get("x", 0),
                "y": info.get("y", 0),
                "width": info.get("width", 0),
                "height": info.get("height", 0),
                "parent": info.get("parent"),
                "raw_id": None,
                "placeholder": True,
            })
            added += 1

    with open(LAYOUT, "w", encoding="utf-8") as f:
        json.dump(layout, f, indent=2, ensure_ascii=False)

    print(f"Adicionados {added} nós semânticos, pulados {skipped} (já existiam ou não encontrados).")
    print(f"Total de nós em figmaNodes.nodes: {len(layout['figmaNodes']['nodes'])}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

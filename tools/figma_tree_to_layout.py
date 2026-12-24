#!/usr/bin/env python3
"""
Converte figma_tree.json (exportado da API do Figma) para Source/layout.json
compatível com tools/layout_codegen.py, e depois gera Source/LayoutConfig.hpp.

Uso:
    python tools/figma_tree_to_layout.py
"""

import json
import sys
from pathlib import Path

FIGMA_TREE = Path("figma_tree.json")
LAYOUT_OUT = Path("Source/layout.json")
CODEGEN = Path("tools/layout_codegen.py")

# Cores do tema escuro observadas no figma_tree.json
def rgb_to_hex(fill):
    """Converte um fill do Figma (color r,g,b,a 0-1) para hex #RRGGBB."""
    if not fill or fill.get("type") != "SOLID":
        return None
    c = fill.get("color", {})
    r = int(round(c.get("r", 0) * 255))
    g = int(round(c.get("g", 0) * 255))
    b = int(round(c.get("b", 0) * 255))
    return f"#{r:02x}{g:02x}{b:02x}"


def encontrar_no(node, nome):
    """Busca recursiva por nome de nó."""
    if node.get("name") == nome:
        return node
    for c in node.get("children", []) or []:
        r = encontrar_no(c, nome)
        if r:
            return r
    return None


def filhos_por_nome(node):
    """Retorna dicionário nome -> nó dos filhos diretos."""
    resultado = {}
    for c in node.get("children", []) or []:
        resultado[c.get("name", "sem_nome")] = c
    return resultado


def cor_principal(nos, nome, default="#000000"):
    """Retorna a cor hex do primeiro fill SOLID visível de um nó."""
    no = nos.get(nome)
    if not no:
        return default
    for fill in no.get("fills", []):
        if fill.get("visible", True) and fill.get("type") == "SOLID":
            h = rgb_to_hex(fill)
            if h:
                return h
    return default


def cor_texto(nos, nome):
    """Retorna a cor do fill de um nó de texto (geralmente branco)."""
    return cor_principal(nos, nome)


def peso_fonte(style):
    """Converte fontWeight do Figma (0-1000) para nome JUCE."""
    if not style:
        return "regular"
    w = style.get("fontWeight", 400)
    if w >= 600:
        return "bold"
    return "regular"


def tamanho_fonte(style):
    if not style:
        return 11
    return round(style.get("fontSize", 11), 2)


def main():
    if not FIGMA_TREE.exists():
        print(f"ERRO: {FIGMA_TREE} não encontrado. Rode export_figma_api.py primeiro.")
        sys.exit(1)

    with open(FIGMA_TREE, "r", encoding="utf-8") as f:
        tree = json.load(f)

    with open(FIGMA_TREE, "r", encoding="utf-8") as f:
        tree = json.load(f)

    # --- Encontrar o frame principal MainLayout_Full ---
    main = encontrar_no(tree, "MainLayout_Full")
    if not main:
        print("ERRO: 'MainLayout_Full' não encontrado na árvore do Figma.")
        sys.exit(1)

    mx = main.get("x", 0)
    my = main.get("y", 0)
    mw = round(main.get("width", 0), 2)
    mh = round(main.get("height", 0), 2)

    filhos = filhos_por_nome(main)

    module_bigwaveform = filhos.get("Module_BigWaveform", {})
    top_performance = filhos.get("Top_PerformanceArea", {})
    module_browser = filhos.get("Module_Browser", {})

    # Big waveforms
    bw_children = filhos_por_nome(module_bigwaveform)
    bw1 = bw_children.get("BigWaveform_Deck1", {})
    bw2 = bw_children.get("BigWaveform_Deck2", {})

    # Decks + mixer
    tp_children = filhos_por_nome(top_performance)
    deck1 = tp_children.get("Module_DeckPlayer1", {})
    mixer_node = tp_children.get("Module_MixerStrip", {})
    deck2 = tp_children.get("Module_DeckPlayer2", {})

    # Biblioteca
    lib_children = filhos_por_nome(module_browser)

    # Coordenadas relativas ao canto superior esquerdo do MainLayout_Full
    def rel(node):
        return {
            "x": round(node.get("x", 0) - mx, 2),
            "y": round(node.get("y", 0) - my, 2),
            "width": round(node.get("width", 0), 2),
            "height": round(node.get("height", 0), 2),
        }

    # Containers (os nós pai que definem a altura real de cada seção)
    module_bw_r = rel(module_bigwaveform)   # Module_BigWaveform: altura real da seção de ondas
    module_tp_r = rel(top_performance)      # Top_PerformanceArea: altura real da seção decks+mixer
    module_br_r = rel(module_browser)       # Module_Browser: altura real da biblioteca

    # Filhos (para posicionamento interno dentro de cada seção)
    bw_children = filhos_por_nome(module_bigwaveform)
    bw1 = bw_children.get("BigWaveform_Deck1", {})
    bw2 = bw_children.get("BigWaveform_Deck2", {})

    tp_children = filhos_por_nome(top_performance)
    deck1 = tp_children.get("Module_DeckPlayer1", {})
    mixer_node = tp_children.get("Module_MixerStrip", {})
    deck2 = tp_children.get("Module_DeckPlayer2", {})

    bw1_r = rel(bw1)
    bw2_r = rel(bw2)
    deck1_r = rel(deck1)
    deck2_r = rel(deck2)
    mixer_r = rel(mixer_node)
    browser_r = rel(module_browser)

    # Cores observadas
    bg_cor = cor_principal(filhos, "fundo", "#0a0a0a")
    panel_cor = "#1c1c1c"
    texto_cor = cor_principal(filhos, "display deck 1", "#ffffff")
    accent_cor = "#00fa55"
    cue_cor = "#ff4444"
    bpm_cor = "#00ff00"

    # --- Construir layout.json ---
    layout = {
        "$schema": "layout.schema.json",
        "version": "1.3.0",
        "name": "rekordbox - reajustado (MainLayout_Full)",
        "description": "Layout extraído do Figma via API (figma_tree.json, file key W3Bup5XbRVyM5wH52Ir5Mn) e convertido para JUCE. Frame principal: MainLayout_Full.",
        "screen": {
            "width": int(round(mw)),
            "height": int(round(mh)),
        },
        "figmaNodes": {
            "fileKey": "W3Bup5XbRVyM5wH52Ir5Mn",
            "canvas": {
                "id": "mainLayoutFull",
                "name": "MainLayout_Full",
                "width": int(round(mw)),
                "height": int(round(mh)),
            },
            "nodes": [
                {
                    "id": "mainLayoutFull",
                    "name": "MainLayout_Full",
                    "type": "frame",
                    "x": 0,
                    "y": 0,
                    "width": int(round(mw)),
                    "height": int(round(mh)),
                    "parent": None,
                },
                {
                    "id": "bigwaveform1",
                    "name": "BigWaveform_Deck1",
                    "type": "group",
                    "x": bw1_r["x"],
                    "y": bw1_r["y"],
                    "width": bw1_r["width"],
                    "height": bw1_r["height"],
                    "parent": "mainLayoutFull",
                },
                {
                    "id": "bigwaveform2",
                    "name": "BigWaveform_Deck2",
                    "type": "group",
                    "x": bw2_r["x"],
                    "y": bw2_r["y"],
                    "width": bw2_r["width"],
                    "height": bw2_r["height"],
                    "parent": "mainLayoutFull",
                },
                {
                    "id": "deck1",
                    "name": "Module_DeckPlayer1",
                    "type": "group",
                    "x": deck1_r["x"],
                    "y": deck1_r["y"],
                    "width": deck1_r["width"],
                    "height": deck1_r["height"],
                    "parent": "mainLayoutFull",
                },
                {
                    "id": "deck2",
                    "name": "Module_DeckPlayer2",
                    "type": "group",
                    "x": deck2_r["x"],
                    "y": deck2_r["y"],
                    "width": deck2_r["width"],
                    "height": deck2_r["height"],
                    "parent": "mainLayoutFull",
                },
                {
                    "id": "mixer",
                    "name": "Module_MixerStrip",
                    "type": "group",
                    "x": mixer_r["x"],
                    "y": mixer_r["y"],
                    "width": mixer_r["width"],
                    "height": mixer_r["height"],
                    "parent": "mainLayoutFull",
                },
                {
                    "id": "browser",
                    "name": "Module_Browser",
                    "type": "group",
                    "x": browser_r["x"],
                    "y": browser_r["y"],
                    "width": browser_r["width"],
                    "height": browser_r["height"],
                    "parent": "mainLayoutFull",
                },
            ],
        },
        "sections": {
            "vertical": [
                {
                    "id": "bigWaveforms",
                    "heightPercent": 0,
                    "heightPx": int(round(module_bw_r["height"])),
                    "content": ["bigwaveform1", "bigwaveform2"],
                },
                {
                    "id": "decksAndMixer",
                    "heightPercent": 0,
                    "heightPx": int(round(module_tp_r["height"])),
                    "content": ["deck1", "mixer", "deck2"],
                },
                {
                    "id": "library",
                    "heightPercent": 0,
                    "heightPx": int(round(module_br_r["height"])),
                    "content": ["browser"],
                },
            ],
        },
        "decksAndMixer": {
            "columns": {"deckA": 50, "mixer": 0, "deckB": 50},
            "deckWidths": {
                "deckA": int(round(deck1_r["width"])),
                "mixer": int(round(mixer_r["width"])),
                "deckB": int(round(deck2_r["width"])),
            },
            "deckHeights": {
                "deckA": int(round(module_tp_r["height"])),
                "mixer": int(round(module_tp_r["height"])),
                "deckB": int(round(module_tp_r["height"])),
            },
        },
        "library": {
            "columns": {"libraryTree": 0, "trackList": 100},
        },
        "spacing": {
            "gapTiny": 4,
            "gapSmall": 8,
            "gapMedium": 16,
            "gapLarge": 24,
            "panelInnerMargin": 8,
            "sectionBorder": 1,
        },
        "colors": {
            "surfaces": {
                "background": bg_cor,
                "panel": panel_cor,
                "panelRaised": "#2a2a2a",
                "mixerBackground": panel_cor,
                "canvas": bg_cor,
                "separator": "#3a3a3a",
            },
            "text": {
                "primary": texto_cor,
                "secondary": "#b3b3b3",
                "tertiary": "#808080",
                "disabled": "#4d4d4d",
            },
            "states": {
                "accent": accent_cor,
                "selection": "#3399ff",
                "hover": "#4d4d4d",
                "artwork": "#2a2a2a",
            },
            "djSemantics": {
                "loop": "#00ffff",
                "cue": cue_cor,
                "rating": "#ffcc00",
                "needle": "#ff0000",
                "beatGrid": "#3399ff",
                "downbeat": "#ffffff",
            },
            "waveform": {
                "deck1": "#00ffff",
                "deck2": "#ff00ff",
                "low": "#00ff00",
                "mid": "#ffff00",
                "high": "#ff0000",
                "region": "#4d4d4d",
            },
            "mixer": {
                "knob_body": "#2a2a2a",
                "knob_border": "#4d4d4d",
                "vu_meter": "#00ff00",
                "volume_button": "#b3b3b3",
                "volume_rail": "#3a3a3a",
                "cue_color": cue_cor,
                "text_primary": texto_cor,
            },
            "hotCue": [
                "#ff0000", "#00ff00", "#0000ff", "#ffff00",
                "#ff00ff", "#00ffff", "#ffffff", "#ff8800",
            ],
        },
        "typography": {
            "fontFamily": "Inter",
            "roles": {
                "deckNumber": {"sizePx": 14, "weight": "bold"},
                "title": {"sizePx": 15, "weight": "bold"},
                "artist": {"sizePx": 11, "weight": "regular"},
                "bpm": {"sizePx": 11, "weight": "medium"},
                "time": {"sizePx": 14, "weight": "bold"},
                "jogBpm": {"sizePx": 15, "weight": "bold"},
                "jogPitch": {"sizePx": 9, "weight": "regular"},
                "bigWaveformLabel": {"sizePx": 12, "weight": "regular"},
                "libraryHeader": {"sizePx": 12, "weight": "bold"},
                "libraryRow": {"sizePx": 11, "weight": "regular"},
            },
        },
        "deck": {
            "header": {
                "heightPx": 34,
                "elements": [],
            },
            "transport": {
                "heightPx": 34,
            },
            "miniWaveform": {
                "widthPx": 670,
                "heightPx": 34,
            },
            "cue": {
                "widthPx": 26,
                "heightPx": 26,
            },
            "play": {
                "widthPx": 26,
                "heightPx": 26,
            },
            "stop": {
                "widthPx": 0,
                "heightPx": 0,
            },
            "sync": {
                "widthPx": 0,
                "heightPx": 0,
            },
            "camelotKey": {
                "widthPx": 0,
                "heightPx": 0,
            },
            "jogWheel": {
                "diameterPx": 102,
            },
        },
        "mixer": {
            "widthPx": 108,
            "heightPx": 241,
        },
        "components": {
            "knob": {
                "bodyColor": "#2a2a2a",
                "borderColor": "#4d4d4d",
                "indicatorColor": "#00ff00",
                "indicatorLengthPercent": 80,
                "arcThicknessPx": 3,
                "arcDegrees": 270,
                "labelBelow": True,
                "labelSizePx": 9,
                "labelColor": "#b3b3b3",
                "knobSizePx": 20,
            },
            "slider": {
                "vertical": {
                    "railWidthPx": 2,
                    "handleHeightPx": 10,
                },
                "horizontal": {
                    "railHeightPx": 2,
                    "handleWidthPx": 10,
                },
            },
            "jogWheel": {
                "diameterPx": 102,
                "innerCirclePx": 86,
                "centerCirclePx": 30,
                "bpm": {"widthPx": 100.0, "heightPx": 40.0, "sizePx": 15, "weight": "bold"},
                "pitch": {"widthPx": 100.0, "heightPx": 20.0, "sizePx": 9, "weight": "regular"},
                "modes": [],
            },
            "pads": {
                "grid": [4, 2],
                "rows": 2,
                "cols": 4,
                "total": 8,
                "labels": ["1", "2", "3", "4", "5", "6", "7", "8"],
            },
            "vumeter": {
                "widthPx": 2,
                "heightPx": 118,
                "minDb": -60,
                "maxDb": 0,
                "marksDb": [-60, -40, -20, -10, 0],
                "gradient": ["#00ff00", "#ffff00", "#ff0000"],
                "clipLedHeightPx": 4,
            },
            "eq": {
                "rangeDb": [-24, 12],
                "resolutionDb": 0.5,
                "bands": [
                    {"name": "Low", "type": "low", "frequencyHz": 32, "q": 1.0},
                    {"name": "Mid", "type": "mid", "frequencyHz": 512, "q": 1.0},
                    {"name": "High", "type": "high", "frequencyHz": 4096, "q": 1.0},
                ],
            },
            "crossfader": {
                "orientation": "horizontal",
                "curve": "equal_power",
                "centerGain": 0.707,
                "assignButton": {"widthPx": 12, "heightPx": 10},
                "rail": {"widthPx": 100, "heightPx": 2},
            },
            "volumeFader": {
                "thumb": {"widthPx": 10, "heightPx": 7},
                "rail": {"widthPx": 2, "heightPx": 46},
            },
            "mixerCue": {
                "widthPx": 30,
                "heightPx": 14,
            },
        },
        "mirroring": {
            "enabled": True,
            "elements": {
                "padsGrid": {"label": "Grid de hot cues", "mirrored=false": "left", "mirrored=true": "right"},
                "jogWheel": {"label": "Jog wheel", "mirrored=false": "left", "mirrored=true": "right"},
                "cuePlayButtons": {"label": "CUE/Play", "mirrored=false": "left", "mirrored=true": "right"},
                "eqLabels": {"label": "EQ", "mirrored=false": "left", "mirrored=true": "right"},
            },
        },
        "responsive": {
            "note": "Gerado a partir do figma_tree.json (rekordbox - mini auto layout).",
            "reference": {"width": int(round(mw)), "height": int(round(mh))},
            "scale": {"thresholdWidth": 1280, "thresholdHeight": 768, "minScale": 0.75},
            "full": {
                "waveHeightFraction": 0.17,
                "decksHeightFraction": 0.28,
                "mixerWidthPx": 108,
                "columnGapPx": 1,
                "treeWidthPx": 249,
                "treeWidthPxNarrow": 200,
                "treeWidthThresholdPx": 1200,
                "minWaveHeightPx": 60,
                "minDecksHeightPx": 150,
                "minLibraryHeightPx": 200,
            },
            "compact": {
                "barHeightPx": 44,
                "statusHeightPx": 28,
                "headerHeightPx": 44,
                "browseRows": 9,
                "categoryColumnWidthPx": 190,
                "topbarHeightFraction": 0.053,
                "statusHeightFraction": 0.023,
                "minWavesHeightPx": 120,
                "fxBandHeightFraction": 0.071,
                "footerHeightFraction": 0.25,
                "infoBlockWidthFraction": 0.13,
                "fxColumnWidthFraction": 0.12,
                "modebar": [],
                "viewModes": [],
                "beatFx": [],
                "colorFx": [],
                "xpadDivisions": [],
                "browseCategories": [],
                "browseColumns": [],
                "browseActions": [],
                "fxColumn": [],
                "cueColours": [],
            },
        },
        "responsiveSpec": [],
    }

    # Escrever layout.json
    LAYOUT_OUT.parent.mkdir(parents=True, exist_ok=True)
    with open(LAYOUT_OUT, "w", encoding="utf-8") as f:
        json.dump(layout, f, indent=2, ensure_ascii=False)
    print(f"Gerado: {LAYOUT_OUT}")

    # Executar o codegen
    import subprocess
    resultado = subprocess.run(
        [sys.executable, str(CODEGEN)],
        capture_output=True, text=True,
    )
    print(resultado.stdout)
    if resultado.returncode != 0:
        print("ERRO no codegen:", resultado.stderr)
        sys.exit(1)

    print("\nPronto. Source/layout.json e Source/LayoutConfig.hpp atualizados.")


if __name__ == "__main__":
    main()

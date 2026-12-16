#!/usr/bin/env python3
"""
Gerador de layout do djdeck — frames do Figma + fragmento de layout.json.

Este ficheiro e' a FONTE UNICA da geometria dos dois modos de UI:

    Full     — o layout completo actual (waveforms, decks+mixer, biblioteca),
               tornado responsivo.
    Compact  — o modo XDJ/DDJ-400 (barra de modos, big waveforms empilhadas,
               decks lado a lado em modo leitura, browse em overlay).

Dois consumidores:

    --figma-js       emite codigo JavaScript do Figma Plugin API que cria os
                     frames no Figma (via MCP `use_figma` ou um plugin local).
    --layout-json    emite o fragmento JSON para ser fundido em
                     Source/layout.json (consumido por tools/layout_codegen.py).

Nao ha numeros de geometria duplicados: este ficheiro calcula tudo e ambos os
consumidores recebem o resultado.

Regra de geometria (hibrida, decidida pelo utilizador em 2026-12-16):

  * As regioes FLUIDAS (waveforms, headers, listas) esticam com a janela.
  * Os CONTROLOS (jog, pads, knobs, CUE/Play, faders) mantem o tamanho.
  * A escala global so entra abaixo de 1280x768, com piso 0.75.

Uso:

    python3 tools/figma_layout_generator.py --figma-js      > scratch/layout.js
    python3 tools/figma_layout_generator.py --layout-json   > scratch/responsive.json
    python3 tools/figma_layout_generator.py --print-summary
"""

from __future__ import annotations

import argparse
import json
import math
import os
from dataclasses import dataclass, field, asdict
from typing import Any


# ---------------------------------------------------------------------------
# Constantes de referencia (o canvas canonico ja existente no Figma)
# ---------------------------------------------------------------------------

CANONICAL_W = 1452
CANONICAL_H = 813

# Abaixo deste par, a escala global dos controlos entra.
SCALE_THRESHOLD_W = 1280
SCALE_THRESHOLD_H = 768
MIN_SCALE = 0.75

# Geometria canonica do modo Full, medida no frame "Frame principal" (45:3).
FULL_WAVE_H = 137          # bigwaveform1 (71) + bigwaveform2 (66)
FULL_DECKS_H = 242
FULL_MIXER_W = 109
FULL_GAP = 1               # respiro entre deck1 e mixer
FULL_TREE_W = 249          # arvore da biblioteca
FULL_TREE_W_NARROW = 200   # abaixo de TREE_W_THRESHOLD
FULL_TREE_W_THRESHOLD = 1200

# Geometria canonica do modo Compact (decidida pelo utilizador).
COMPACT_BAR_H = 44
COMPACT_STATUS_H = 28        # sub-barra de estado (REMAIN / MASTER TEMPO)
COMPACT_DECK_REGION_FRAC = 0.40   # a faixa de baixo (decks + browse)
COMPACT_HEADER_H = 44
COMPACT_WAVE_BARS = 26
COMPACT_BROWSE_ROWS = 9
COMPACT_CATEGORY_W = 190          # coluna de categorias do browse

# --- Anatomia Compact v2, medida no screenshot do Nexus DJ (1920x1200) ------
# Fraccoes de altura medidas, aplicadas ao canvas do djdeck.
NEXUS_TOPBAR_FRAC = 64 / 1200        # barra de navegacao
NEXUS_STATUS_FRAC = 61 / 1200        # sub-barra de estado
NEXUS_WAVES_FRAC = 604 / 1200        # as duas big waveforms empilhadas
NEXUS_FXBAND_FRAC = 85 / 1200       # faixa BEAT FX / COLOR FX
NEXUS_INFOBLOCK_W = 234 / 1920       # bloco de info a esquerda de cada waveform
NEXUS_FXCOL_W = 244 / 1920           # coluna de FX a direita

# Categorias do browse no estilo XDJ/CDJ.
BROWSE_CATEGORIES = ["PLAYLIST", "TRACK", "ARTIST", "ALBUM", "GENRE", "KEY",
                     "BPM", "RATING", "COLOR", "HISTORY", "FOLDER"]
LIBRARY_TREE = ["Collection", "Playlists", "Explorer", "Devices", "Histories",
                "Recordings"]
LIBRARY_COLUMNS = ["Title / Artist", "Album", "Genre", "Rating", "Duration"]

# Metadados por deck usados nos cabecalhos. Cada deck tem a SUA faixa —
# o mock do Deck 2 tem de mostrar uma faixa diferente do Deck 1.
DECK_TRACKS = {
    "deck1": {"title": "Too Hot For Drumstep", "artist": "Wondawulf",
              "bpm": "128.00", "key": "8A", "time": "-03:42",
              "source": "USB1", "bars": "147.3 BARS", "trackNo": "21",
              "status": "CONTINUE"},
    "deck2": {"title": "On My Knees (MEDUN Remix)", "artist": "MEDUN, Schwartz",
              "bpm": "126.00", "key": "11A", "time": "-05:08",
              "source": "USB1", "bars": "127.4 BARS", "trackNo": "05",
              "status": "CONTINUE"},
}

# O modo Compact segue a linguagem visual do Nexus DJ (valores medidos na
# captura, nao estimados). O modo Full mantem a paleta do djdeck/Rekordbox.
NEXUS_COLOURS = {
    "background": "#09090B",
    "panel": "#181818",
    "panelRaised": "#1D1D1D",
    "canvas": "#000000",
    "separator": "#242426",
    "divider": "#EFEFEF",
    "textPrimary": "#FFFFFF",
    "textSecondary": "#CCCCCC",
    "textTertiary": "#8E8E92",
    "accent": "#1E6AFF",
    "active": "#E5641E",
    "wave": "#F1E4CD",
    "waveLow": "#D70F0C",
    "playhead": "#E51E1F",
    "cueA": "#E51E1F",
    "cueB": "#3499BF",
    "cueC": "#2E841C",
    "cueD": "#625B34",
    "cueE": "#6A609C",
    "cueF": "#E5641E",
}

# EfeitosMostrados na faixa FX do Compact. A lista segue a ordem do Nexus,
# mas o X-PAD NAO entra: o DDJ-400 nao tem X-Pad (e' peca do RX3/Nexus).
NEXUS_FX_EFFECTS = ["SPACE", "DUB ECHO", "CRUSH", "SWEEP", "NOISE", "FILTER",
                    "SMART"]
NEXUS_MODES = ["DECKS", "MIXER", "PADS"]

# Painel que o DDJ-400 tem de verdade, na ordem da controladora:
# selecao de canal + o knob unico de nivel. Sem X-Pad.
DDJ400_FX_PANEL = {
    "beatFxKnob": "FX LEVEL",      # knob unico de nivel
    "channelFx": ["FILTER", "NOISE"],  # botoes de Color FX do canal
}

# Paleta (mesma do Source/layout.json — ver docs/DOCUMENTACAO_LAYOUT_UI.md §1).
COLOURS = {
    "background": "#191919",
    "panel": "#1A1A1A",
    "panelRaised": "#282828",
    "canvas": "#000000",
    "separator": "#323232",
    "textPrimary": "#FFFFFF",
    "textSecondary": "#CCCCCC",
    "textTertiary": "#AEAEAE",
    "accent": "#007DE1",
    "selection": "#052E64",
    "wave1": "#007DE1",
    "wave2": "#A63031",
    "cue": "#A63031",
    "loop": "#FF8C00",
    "key": "#A63031",
}


# ---------------------------------------------------------------------------
# Modelo
# ---------------------------------------------------------------------------

@dataclass
class Rect:
    x: float
    y: float
    w: float
    h: float

    def as_dict(self) -> dict[str, float]:
        return {"x": round(self.x, 2), "y": round(self.y, 2),
                "w": round(self.w, 2), "h": round(self.h, 2)}


@dataclass
class Section:
    id: str
    rect: Rect
    kind: str                      # "bar" | "wave" | "deckrow" | "library" | "browse"
    children: list[dict[str, Any]] = field(default_factory=list)


@dataclass
class Screen:
    id: str
    name: str
    width: int
    height: int
    scale: float
    mode: str                      # "full" | "compact"
    state: str                     # "performance" | "browse"
    sections: list[Section]

    def as_dict(self) -> dict[str, Any]:
        return {
            "id": self.id,
            "name": self.name,
            "width": self.width,
            "height": self.height,
            "scale": round(self.scale, 4),
            "mode": self.mode,
            "state": self.state,
            "sections": [
                {"id": s.id, "kind": s.kind, "rect": s.rect.as_dict(),
                 "children": s.children}
                for s in self.sections
            ],
        }


# ---------------------------------------------------------------------------
# Nucleo: escala e distribuicao
# ---------------------------------------------------------------------------

def compute_scale(width: int, height: int) -> float:
    """Escala global dos controlos.

    1.0 enquanto a janela for >= 1280x768 (a 'tela cheia' nao encolhe nada).
    Abaixo disso, encolhe proporcionalmente ate MIN_SCALE.
    """
    if width >= SCALE_THRESHOLD_W and height >= SCALE_THRESHOLD_H:
        return 1.0
    factor = min(width / SCALE_THRESHOLD_W, height / SCALE_THRESHOLD_H)
    return max(MIN_SCALE, min(1.0, factor))


def full_layout(width: int, height: int) -> Screen:
    """Layout Full — reparticao proporcional a partir do canvas canonico."""
    scale = compute_scale(width, height)

    # As alturas mantem a proporcao do canvas canonico, com pisos.
    wave_h = max(100, round(FULL_WAVE_H / CANONICAL_H * height))
    decks_h = max(200, round(FULL_DECKS_H / CANONICAL_H * height))
    lib_h = max(180, height - wave_h - decks_h)

    mixer_w = FULL_MIXER_W
    deck_w = (width - mixer_w - FULL_GAP) / 2
    tree_w = FULL_TREE_W if width >= FULL_TREE_W_THRESHOLD else FULL_TREE_W_NARROW
    list_w = width - tree_w

    sections: list[Section] = []

    sections.append(Section(
        id="bigwaveforms",
        rect=Rect(0, 0, width, wave_h),
        kind="wave",
        children=[
            {"id": "bigwaveform1", "rect": Rect(0, 0, width, wave_h / 2).as_dict(),
             "colour": COLOURS["wave1"], "label": "DECK 1 — Too Hot For Drumstep"},
            {"id": "bigwaveform2",
             "rect": Rect(0, wave_h / 2, width, wave_h / 2).as_dict(),
             "colour": COLOURS["wave2"], "label": "DECK 2 — On My Knees (MEDUN Remix)"},
        ],
    ))

    deck_y = wave_h
    sections.append(Section(
        id="decksAndMixer",
        rect=Rect(0, deck_y, width, decks_h),
        kind="deckrow",
        children=[
            {"id": "deck1", "rect": Rect(0, deck_y, deck_w, decks_h).as_dict(),
             "mirrored": False, "meta": DECK_TRACKS["deck1"]},
            {"id": "mixer", "rect": Rect(deck_w + FULL_GAP, deck_y, mixer_w, decks_h).as_dict()},
            {"id": "deck2", "rect": Rect(deck_w + FULL_GAP + mixer_w, deck_y,
                                        width - deck_w - FULL_GAP - mixer_w, decks_h).as_dict(),
             "mirrored": True, "meta": DECK_TRACKS["deck2"]},
        ],
    ))

    lib_y = wave_h + decks_h
    sections.append(Section(
        id="library",
        rect=Rect(0, lib_y, width, lib_h),
        kind="library",
        children=[
            {"id": "libraryTree", "rect": Rect(0, lib_y, tree_w, lib_h).as_dict()},
            {"id": "trackTable", "rect": Rect(tree_w, lib_y, list_w, lib_h).as_dict()},
        ],
    ))

    return Screen(
        id=f"full-{width}x{height}",
        name=f"Full {width}x{height} — responsivo",
        width=width, height=height, scale=scale, mode="full", state="performance",
        sections=sections,
    )


def compact_layout(width: int, height: int, state: str = "performance") -> Screen:
    """Layout Compact v2 — anatomia do Nexus DJ.

    Medido na captura do Nexus (1920x1200) e reescalado para o canvas do
    djdeck. Cima para baixo:

        1. barra de navegacao (logo, SOURCE/BROWSE/TAG LIST/PLAYLIST/SEARCH,
           pílula do hardware ligado, modos DECKS/MIXER/PADS, relógio);
        2. sub-barra de estado (REMAIN, VINYL, MASTER TEMPO);
        3. as duas big waveforms empilhadas, cada uma com o bloco de info
           do deck à esquerda (DECK n, source, key, bars) e a coluna de FX
           à direita;
        4. faixa BEAT FX / COLOR FX com as opcoes de efeito e o knob de nivel
           (sem X-PAD: o DDJ-400 nao tem X-Pad);
        5. linha divisoria a cheio;
        6. rodape com os dois decks lado a lado: cabecalho com numero em
           circulo, titulo, key, artista, TRACK/QUANTIZE/HOT CUE/AUTO CUE,
           REMAIN grande, TEMPO %, BPM, e a mini waveform com marcadores
           de cue coloridos e a barra de espectro por baixo.

    O browse entra como overlay sobre o rodape (a zona 6), mantendo as
    big waveforms visiveis.
    """
    scale = compute_scale(width, height)

    # Alturas derivadas das fraccoes medidas no Nexus.
    topbar_h = max(36, round(height * NEXUS_TOPBAR_FRAC * scale))
    status_h = max(22, round(height * NEXUS_STATUS_FRAC * scale))
    fxband_h = max(56, round(height * NEXUS_FXBAND_FRAC * scale))

    # O rodape leva o que sobra depois das ondas e da faixa FX.
    waves_h = round(height * NEXUS_WAVES_FRAC * scale)
    footer_h = height - topbar_h - status_h - waves_h - fxband_h
    footer_h = max(150, footer_h)

    # Reparte a altura excedente entre ondas e rodape.
    overflow = (topbar_h + status_h + waves_h + fxband_h + footer_h) - height
    if overflow > 0:
        waves_h = max(120, waves_h - overflow)

    bw_h = waves_h / 2
    waves_top = topbar_h + status_h
    fxband_top = waves_top + waves_h
    footer_top = fxband_top + fxband_h

    info_w = round(width * NEXUS_INFOBLOCK_W)
    fxcol_w = round(width * NEXUS_FXCOL_W)
    header_h = round(COMPACT_HEADER_H * scale)

    sections: list[Section] = []

    # 1. Barra de navegacao ----------------------------------------------------
    sections.append(Section(
        id="modebar",
        rect=Rect(0, 0, width, topbar_h),
        kind="bar",
        children=[
            {"label": "SOURCE"}, {"label": "BROWSE"}, {"label": "TAG LIST"},
            {"label": "PLAYLIST"}, {"label": "SEARCH"},
            {"label": "INFO", "active": True},
            {"brand": True},
            {"hardware": "ALPHATHETA CORPORATION  DDJ-400"},
            {"viewModes": NEXUS_MODES},
            {"clock": "00:00:00"},
        ],
    ))

    # 2. Sub-barra de estado ---------------------------------------------------
    sections.append(Section(
        id="statusbar",
        rect=Rect(0, topbar_h, width, status_h),
        kind="status",
        children=[
            {"label": "REMAIN", "value": "00:04:32", "progress": 0.62},
            {"label": "VINYL", "value": "OFF"},
            {"label": "MASTER TEMPO", "value": "ON"},
        ],
    ))

    # 3. Big waveforms empilhadas ---------------------------------------------
    sections.append(Section(
        id="bigwaveforms",
        rect=Rect(0, waves_top, width, waves_h),
        kind="wave",
        children=[
            # Coords dos filhos RELATIVAS ao frame 'bigwaveforms'.
            {"id": "bigwaveform1",
             "rect": Rect(info_w, 0, width - info_w - fxcol_w, bw_h).as_dict(),
             "colour": NEXUS_COLOURS["wave"], "label": "",
             "info": {"deck": "DECK 1", "source": DECK_TRACKS["deck1"]["source"],
                      "key": DECK_TRACKS["deck1"]["key"],
                      "bars": DECK_TRACKS["deck1"]["bars"]}},
            {"id": "bigwaveform2",
             "rect": Rect(info_w, bw_h, width - info_w - fxcol_w, bw_h).as_dict(),
             "colour": NEXUS_COLOURS["wave"], "label": "",
             "info": {"deck": "DECK 2", "source": DECK_TRACKS["deck2"]["source"],
                      "key": DECK_TRACKS["deck2"]["key"],
                      "bars": DECK_TRACKS["deck2"]["bars"]}},
        ],
    ))

    # Coluna de FX a direita das waveforms (medida no Nexus).
    sections.append(Section(
        id="fxcolumn",
        rect=Rect(width - fxcol_w, waves_top, fxcol_w, waves_h),
        kind="fxcolumn",
        children=[
            {"label": "BEAT FX", "value": "DELAY", "active": True},
            {"label": "COLOR FX", "value": "FILTER", "active": True},
            {"label": "MASTER", "value": "130.0"},
        ],
    ))

    # 4. Faixa BEAT FX / COLOR FX --------------------------------------------
    # Mostra o efeito selecionado e o knob de nivel. O X-PAD nao entra: o
    # DDJ-400 nao tem X-Pad — seria peca de RX3 que a controladora nao tem.
    sections.append(Section(
        id="fxband",
        rect=Rect(0, fxband_top, width, fxband_h),
        kind="fxband",
        children=[
            {"effects": NEXUS_FX_EFFECTS, "active": "FILTER",
             "knob": DDJ400_FX_PANEL["beatFxKnob"], "knobValue": "62"},
        ],
    ))

    # 5. Rodape com os dois decks ---------------------------------------------
    deck_w = width / 2
    sections.append(Section(
        id="deckfooter",
        rect=Rect(0, footer_top, width, footer_h),
        kind="deckfooter",
        children=[
            {"id": "deck1", "rect": Rect(0, 0, deck_w, footer_h).as_dict(),
             "meta": DECK_TRACKS["deck1"], "mirrored": False},
            {"id": "deck2", "rect": Rect(deck_w, 0, width - deck_w, footer_h).as_dict(),
             "meta": DECK_TRACKS["deck2"], "mirrored": True},
        ],
    ))

    # Browse: overlay sobre o rodape, waveforms intactas.
    if state == "browse":
        sections.append(Section(
            id="browseOverlay",
            rect=Rect(0, footer_top, width, footer_h),
            kind="browse",
            children=[
                # Coords RELATIVAS ao frame do overlay.
                {"id": "browseCategories",
                 "rect": Rect(0, 0, COMPACT_CATEGORY_W, footer_h).as_dict(),
                 "items": BROWSE_CATEGORIES},
                {"id": "browseTracks",
                 "rect": Rect(COMPACT_CATEGORY_W, 0,
                              width - COMPACT_CATEGORY_W, footer_h).as_dict(),
                 "rows": COMPACT_BROWSE_ROWS},
            ],
        ))

    return Screen(
        id=f"compact-{width}x{height}-{state}",
        name=f"Compact {width}x{height} — {state}",
        width=width, height=height, scale=scale, mode="compact", state=state,
        sections=sections,
    )


def all_screens() -> list[Screen]:
    """Os frames que o gerador cria no Figma."""
    return [
        full_layout(1280, 768),
        full_layout(1024, 600),
        compact_layout(1452, 813, "performance"),
        compact_layout(1452, 813, "browse"),
        compact_layout(1024, 600, "performance"),
    ]


# ---------------------------------------------------------------------------
# Consumidor 1: fragmento para Source/layout.json
# ---------------------------------------------------------------------------

def layout_json_fragment() -> dict[str, Any]:
    """O bloco 'responsive' que tools/layout_codegen.py passa a emitir."""
    return {
        "responsive": {
            "note": (
                "Gerado por tools/figma_layout_generator.py. O modo Full e' o "
                "layout completo actual, tornado responsivo; Compact e' o modo "
                "XDJ/DDJ-400. A escala global so entra abaixo de 1280x768."
            ),
            "reference": {
                "width": CANONICAL_W,
                "height": CANONICAL_H,
            },
            "scale": {
                "thresholdWidth": SCALE_THRESHOLD_W,
                "thresholdHeight": SCALE_THRESHOLD_H,
                "minScale": MIN_SCALE,
            },
            "full": {
                "waveHeightFraction": round(FULL_WAVE_H / CANONICAL_H, 6),
                "decksHeightFraction": round(FULL_DECKS_H / CANONICAL_H, 6),
                "mixerWidthPx": FULL_MIXER_W,
                "columnGapPx": FULL_GAP,
                "treeWidthPx": FULL_TREE_W,
                "treeWidthPxNarrow": FULL_TREE_W_NARROW,
                "treeWidthThresholdPx": FULL_TREE_W_THRESHOLD,
                "minWaveHeightPx": 100,
                "minDecksHeightPx": 200,
                "minLibraryHeightPx": 180,
            },
            "compact": {
                "barHeightPx": COMPACT_BAR_H,
                "deckRegionFraction": COMPACT_DECK_REGION_FRAC,
                "headerHeightPx": COMPACT_HEADER_H,
                "browseRows": COMPACT_BROWSE_ROWS,
                "modebar": ["SOURCE", "BROWSE", "TAG LIST", "PLAYLIST",
                            "SEARCH", "INFO"],
            },
        },
        "figmaFrames": [s.as_dict() for s in all_screens()],
    }


# ---------------------------------------------------------------------------
# Consumidor 2: codigo JavaScript do Figma Plugin API
# ---------------------------------------------------------------------------

def _load_renderer() -> str:
    """Le o renderizador JS de tools/figma_layout_renderer.js.

    O renderizador vive num ficheiro PROPRIO, nao dentro deste. Uma string
    Python a conter JS tornava o par frágil: um '\"\"\"' dentro do JS calava a
    string Python e o gerador emitia o ficheiro a meio. Com o JS separado,
    a sintaxe dos dois e validada independentemente pelo Node e pelo ast.
    """
    here = os.path.dirname(os.path.abspath(__file__))
    path = os.path.join(here, "figma_layout_renderer.js")
    with open(path, encoding="utf-8", newline="\n") as fh:
        return fh.read()


_JS_TEMPLATE = _load_renderer()



def _spec_dicts() -> list[dict[str, Any]]:
    """Spec em dicts — a mesma forma de `Screen.as_dict()`, sem encoding
    posicional.

    O encoding posicional obrigava a duplicar posicoes com placeholders e
    ja causou dois bugs silenciosos (um campo a cair na posicao de outro).
    Com objectos, um campo novo nao pode deslocar outro.
    """
    return [s.as_dict() for s in all_screens()]


def emit_figma_js() -> str:
    # O spec vai como JSON.parse('<json>'): as aspas simples evitam o
    # escaping fragil de aspas duplas quando o codigo e' transportado para
    # o Figma, e o JSON garante a forma dos dados.
    raw = json.dumps(_spec_dicts(), separators=(",", ":"), ensure_ascii=False)
    if "'" in raw:
        raise ValueError("O spec contem aspas simples; JSON.parse('...') nao serve.")
    js = _JS_TEMPLATE.replace("__SPEC__", "JSON.parse('" + raw + "')")
    js = js.replace("__COLOURS__", "JSON.parse('" +
                    json.dumps(COLOURS, separators=(",", ":")) + "')")
    js = js.replace("__NEXUS_COLOURS__", "JSON.parse('" +
                    json.dumps(NEXUS_COLOURS, separators=(",", ":")) + "')")
    return js.lstrip("\n")


# ---------------------------------------------------------------------------
# CLI
# ---------------------------------------------------------------------------

def print_summary() -> None:
    for s in all_screens():
        print(f"{s.name:<44} escala={s.scale:.3f}")
        for sec in s.sections:
            r = sec.rect
            print(f"    {sec.id:<16} x={r.x:>7.1f} y={r.y:>7.1f} "
                  f"w={r.w:>7.1f} h={r.h:>7.1f}")
        print()


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--figma-js", action="store_true",
                    help="emite codigo JavaScript do Figma Plugin API")
    ap.add_argument("--layout-json", action="store_true",
                    help="emite o fragmento JSON para Source/layout.json")
    ap.add_argument("--print-summary", action="store_true",
                    help="imprime a geometria calculada")
    args = ap.parse_args()

    if args.figma_js:
        print(emit_figma_js())
    elif args.layout_json:
        print(json.dumps(layout_json_fragment(), indent=2, ensure_ascii=False))
    elif args.print_summary:
        print_summary()
    else:
        ap.print_help()


if __name__ == "__main__":
    main()

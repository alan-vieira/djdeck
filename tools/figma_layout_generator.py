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

CANONICAL_W = 1440
CANONICAL_H = 900

# Abaixo deste par, a escala global dos controlos entra.
SCALE_THRESHOLD_W = 1280
SCALE_THRESHOLD_H = 768
MIN_SCALE = 0.75

# Geometria canonica do modo Full (design 1440x900, HANDOFF sec. 4).
# As bandas do topo sao FIXAS (232 e 274); a biblioteca e o resto (flex).
# mixer fica com largura fixa de 94; os decks repartem o resto com a
# costura simetrica "tipo grade" ((W-94-2*FULL_GAP)/2 por deck).
FULL_WAVE_H = 232          # bigwaveform1 (116) + bigwaveform2 (116)
FULL_DECKS_H = 274
FULL_MIXER_W = 94
# Separacao simetrica "tipo grade" (decisao 2026-12-28): costura de
# FULL_GAP px em CADA lado do mixer; decks = (W - mixer - 2*FULL_GAP)/2.
FULL_GAP = 2
FULL_TREE_W = 218          # arvore da biblioteca
FULL_MIN_LIB_H = 120      # piso da biblioteca (apenas para janelas baixas)

# ---------------------------------------------------------------------------
# Anatomia do modo Compact — transcrita das telas do Nexus DJ.
#
# Fontes: as 8 capturas oficiais em nexusdjapp.com/assets/ (1600x1000 e
# 1920x1200) e a homepage, que descreve o produto. As medidas abaixo sao
# fraccoes medidas nas capturas, nao estimadas a olho.
#
# O ecrã do Compact vive no PC/tablet, logo PODE ser touch — e o Nexus
# tambem corre num ecrã touch. Por isso o X-PAD (superficie touch de FX)
# entra no Compact: e' o que da ao DDJ-400 o poder que o RX3 tem nativamente.
# ---------------------------------------------------------------------------

COMPACT_BAR_H = 44
COMPACT_STATUS_H = 28        # sub-barra de estado (REMAIN / VINYL / relogio)
COMPACT_HEADER_H = 44
COMPACT_CATEGORY_W = 190          # coluna de categorias do browse
COMPACT_BROWSE_ROWS = 9
COMPACT_MIN_WAVES_H = 120      # piso da regiao elastica das ondas
COMPACT_MIN_TOPBAR_H = 36      # pisos das bandas fixas do Compact
COMPACT_MIN_STATUS_H = 22
COMPACT_MIN_FXBAND_H = 56
COMPACT_MIN_FOOTER_H = 150

# Fraccoes de altura medidas nas capturas do Nexus.
NEXUS_TOPBAR_FRAC = 64 / 1200        # barra de navegacao
NEXUS_STATUS_FRAC = 61 / 1200        # sub-barra de estado
NEXUS_WAVES_FRAC = 604 / 1200        # as duas big waveforms empilhadas
NEXUS_FXBAND_FRAC = 85 / 1200        # faixa de efeitos com o X-PAD
NEXUS_FOOTER_FRAC = 300 / 1200       # rodape com os dois decks
NEXUS_INFOBLOCK_W = 234 / 1920       # bloco de info a esquerda de cada waveform
NEXUS_FXCOL_W = 244 / 1920           # coluna de FX a direita

# --- vocabulario do Nexus --------------------------------------------------
# Navegacao da barra de topo, pela ordem das capturas.
NEXUS_NAV = ["SOURCE", "BROWSE", "TAG LIST", "PLAYLIST", "SEARCH", "MENU"]
NEXUS_VIEW_MODES = ["DECKS", "MIXER", "PADS"]

# Colunas da tabela do browse, pela ordem das capturas.
NEXUS_BROWSE_COLUMNS = ["TRACK", "ARTIST", "ALBUM", "KEY", "BPM", "TIME",
                         "RATING"]
# Categorias do browse: a homepage lista "Playlist, artist, album, genre,
# key, BPM, color, history and folders, plus Tag List and search"; as
# capturas mostram a ordem exacta da coluna.
NEXUS_BROWSE_CATEGORIES = ["PLAYLIST", "ARTIST", "ALBUM", "TRACK", "GENRE",
                            "KEY", "BPM", "RATING", "COLOR", "HISTORY", "FOLDER"]
NEXUS_BROWSE_ACTIONS = ["BACK", "+ TODAS NA TAG LIST", "CARREGAR 1ª NO DECK LIVRE"]

# Beat FX (7 nomes na homepage) e Color FX (6 nomes na homepage).
NEXUS_BEAT_FX = ["FLANGER", "PHASER", "ROLL", "TRIPLE ROLL", "HELIX",
                 "MOBIUS", "DELAY"]
NEXUS_COLOR_FX = ["SPACE", "DUB ECHO", "CRUSH", "SWEEP", "NOISE", "FILTER"]
# Divisoes do X-PAD: de 1/16 a 4 batidas (homepage).
NEXUS_XPAD_DIVS = ["1/16", "1/8", "1/4", "1/2", "3/4", "1", "2", "4"]

# Coluna da direita (capturas de decks e de efeitos).
NEXUS_FXCOL = [
    {"label": "BEAT FX", "value": "DELAY", "active": True},
    {"label": "COLOR FX", "value": "FILTER", "active": True},
    {"label": "CH SELECT", "value": "MASTER"},
    {"label": "FX LEVEL", "value": "50%"},
    {"label": "BPM", "value": "132.0"},
    {"label": "TIME", "value": "57 msec"},
    {"label": "BEAT", "value": "1/8 BEAT"},
    {"label": "ZOOM", "value": "-  +"},
    {"label": "GRID", "value": ""},
]

# Rodape: os dois decks lado a lado.
NEXUS_FOOTER_FIELDS = ["TRACK", "CONTINUE", "QUANTIZE", "A.HOT CUE", "AUTO CUE"]

# Marcadores de cue A-F na mini waveform, com as cores medidas.
NEXUS_CUE_COLOURS = ["#E51E1F", "#3499BF", "#2E841C", "#625B34", "#6A609C",
                     "#E5641E"]

# Metadados por deck usados nos cabecalhos. Cada deck tem a SUA faixa —
# o mock do Deck 2 tem de mostrar uma faixa diferente do Deck 1.
DECK_TRACKS = {
    "deck1": {"title": "Too Hot For Drumstep", "artist": "Wondawulf",
              "bpm": "132.0", "key": "8A", "remain": "04:55.334",
              "tempo": "+1.54%", "source": "USB1", "bars": "159.4 BARS",
              "trackNo": "21", "status": "CONTINUE", "master": True},
    "deck2": {"title": "On My Knees (MEDUN Remix)", "artist": "MEDUN, Schwartz",
              "bpm": "130.0", "key": "11A", "remain": "03:56.284",
              "tempo": "0.00%", "source": "USB1", "bars": "127.4 BARS",
              "trackNo": "05", "status": "CONTINUE", "master": False},
}

# O modo Compact segue a linguagem visual do Nexus DJ (valores medidos nas
# capturas, nao estimados). O modo Full mantem a paleta do djdeck/Rekordbox.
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
    "hardware": "#3E9B5F",
    # Chaves que o renderer usa em ambos os modos; a paleta Nexus tem de as
    # ter todas, ou um `pal.<chave>` devolve undefined e o rectangulo sai
    # sem preenchimento (sem erro visivel — so um no que nao aparece).
    "key": "#CCCCCC",
    "cue": "#E51E1F",
    "loop": "#E5641E",
    "wave1": "#F1E4CD",
    "wave2": "#F1E4CD",
    "selection": "#052E64",
}

# Paleta (mesma do Source/layout.json — ver docs/DOCUMENTACAO_LAYOUT_UI.md §1).
COLOURS = {
    "background": "#191919",
    # Chaves que o renderer usa no modo Full; a paleta Nexus tem de ter as
    # mesmas, para nenhum `pal.<chave>` devolver undefined.
    "active": "#007DE1",
    "divider": "#EFEFEF",
    "hardware": "#3E9B5F",
    "playhead": "#E51E1F",
    "wave": "#007DE1",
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

    # Alturas preferidas das secoes verticais (medidas do Figma).
    # As bandas do topo sao FIXAS (232 e 274); a biblioteca e o resto.
    wave_h = FULL_WAVE_H
    decks_h = FULL_DECKS_H
    lib_h = max(FULL_MIN_LIB_H, height - wave_h - decks_h)

    mixer_w = FULL_MIXER_W
    deck_w = (width - mixer_w - 2 * FULL_GAP) // 2
    tree_w = FULL_TREE_W
    list_w = width - tree_w

    sections: list[Section] = []

    sections.append(Section(
        id="bigwaveforms",
        rect=Rect(0, 0, width, wave_h),
        kind="wave",
        children=[
            {"id": "bigwaveform1", "rect": Rect(0, 0, width, wave_h // 2).as_dict(),
             "colour": COLOURS["wave1"], "label": "DECK 1 — Too Hot For Drumstep"},
            {"id": "bigwaveform2",
             "rect": Rect(0, wave_h // 2, width, wave_h - wave_h // 2).as_dict(),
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
            {"id": "deck2", "rect": Rect(deck_w + 2 * FULL_GAP + mixer_w, deck_y,
                                        width - deck_w - 2 * FULL_GAP - mixer_w, decks_h).as_dict(),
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
    """Layout Compact — anatomia integral do Nexus DJ.

    Transcrita das capturas oficiais do Nexus. De cima para baixo:

        1. barra de navegacao (logo, SOURCE/BROWSE/TAG LIST/PLAYLIST/SEARCH/
           MENU, pilula do hardware ligado, modos DECKS/MIXER/PADS);
        2. sub-barra de estado (REMAIN com barra de progresso, VINYL 1/VINYL 2,
           relogio, INFO);
        3. as duas big waveforms empilhadas, cada uma com o bloco de info do
           deck a esquerda (DECK n, source, key, compassos) e o playhead fixo
           a ~1/3;
        4. coluna da direita (BEAT FX, COLOR FX, CH SELECT, FX LEVEL, BPM,
           TIME, BEAT, ZOOM, GRID);
        5. faixa de efeitos: selecao de Beat FX / Color FX a esquerda e o
           X-PAD (1/16..4) a direita — superficie touch, como no Nexus;
        6. linha divisoria a cheio;
        7. rodape com os dois decks lado a lado: numero em circulo, titulo,
           key, artista, TRACK/CONTINUE/QUANTIZE/A.HOT CUE/AUTO CUE, REMAIN
           grande, TEMPO %, BPM, mini waveform com marcadores A-F e barra de
           espectro colorida.

    O browse entra como overlay sobre o rodape (a zona 7), mantendo as big
    waveforms visiveis.
    """
    scale = compute_scale(width, height)

    # Alturas derivadas das fraccoes medidas nas capturas do Nexus.
    topbar_h = max(36, round(height * NEXUS_TOPBAR_FRAC * scale))
    status_h = max(22, round(height * NEXUS_STATUS_FRAC * scale))
    fxband_h = max(56, round(height * NEXUS_FXBAND_FRAC * scale))
    footer_h = max(150, round(height * NEXUS_FOOTER_FRAC * scale))
    waves_h = height - topbar_h - status_h - fxband_h - footer_h
    if waves_h < 120:
        # A 1024x600 as fraccoes nao cabem: encolhe as ondas, que sao a
        # regiao elástica (os controlos mantem o tamanho).
        waves_h = 120
        footer_h = height - topbar_h - status_h - fxband_h - waves_h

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
            {"label": "MENU"},
            {"brand": True},
            {"hardware": "ALPHATHETA CORPORATION  DDJ-400"},
            {"viewModes": NEXUS_VIEW_MODES},
            {"clock": "00:00:00"},
            {"info": True},
        ],
    ))

    # 2. Sub-barra de estado ---------------------------------------------------
    sections.append(Section(
        id="statusbar",
        rect=Rect(0, topbar_h, width, status_h),
        kind="status",
        children=[
            {"label": "REMAIN", "value": "00:04:55", "progress": 0.62},
            {"label": "VINYL", "value": "VINYL 1", "toggle": True},
            {"label": "VINYL", "value": "VINYL 2", "toggle": True},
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

    # 4. Coluna da direita (BEAT FX / COLOR FX / CH SELECT / BPM / ZOOM ...) ---
    sections.append(Section(
        id="fxcolumn",
        rect=Rect(width - fxcol_w, waves_top, fxcol_w, waves_h),
        kind="fxcolumn",
        children=list(NEXUS_FXCOL),
    ))

    # 5. Faixa de efeitos com o X-PAD -----------------------------------------
    # O X-PAD e' superficie TOUCH: e' o que da ao DDJ-400 o poder que o RX3
    # tem nativamente. O ecra do Compact vive no PC/tablet, logo pode ser
    # touch — exactamente como o Android onde corre o Nexus.
    sections.append(Section(
        id="fxband",
        rect=Rect(0, fxband_top, width, fxband_h),
        kind="fxband",
        children=[
            {"effects": NEXUS_COLOR_FX, "active": "FILTER",
             "title": "COLOR FX"},
            {"beatFx": NEXUS_BEAT_FX, "active": "TRIPLE ROLL",
             "title": "BEAT FX"},
            {"divisions": NEXUS_XPAD_DIVS, "active": "1/8"},
        ],
    ))

    # 6. Rodape com os dois decks ---------------------------------------------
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
                 "items": NEXUS_BROWSE_CATEGORIES},
                {"id": "browseTracks",
                 "rect": Rect(COMPACT_CATEGORY_W, 0,
                              width - COMPACT_CATEGORY_W, footer_h).as_dict(),
                 "rows": COMPACT_BROWSE_ROWS,
                 "columns": NEXUS_BROWSE_COLUMNS,
                 "actions": NEXUS_BROWSE_ACTIONS,
                 "breadcrumb": "PLAYLIST  >  Stay Encore",
                 "source": "USB1"},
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
        full_layout(1440, 900),
        full_layout(1280, 768),
        full_layout(1024, 640),
        compact_layout(1452, 813, "performance"),
        compact_layout(1452, 813, "browse"),
        compact_layout(1024, 600, "performance"),
    ]


# ---------------------------------------------------------------------------
# Consumidor 1: fragmento para Source/layout.json
# ---------------------------------------------------------------------------

def reference_screens() -> list[Screen]:
    """Os tamanhos cujo layout o gate do C++ tem de reproduzir exactamente.

    Inclui o Full a 1452x813 (o canvas canonico, que nao existe como frame
    no Figma porque e' o layout actual) e os frames que o plugin gera.
    """
    return [
        full_layout(CANONICAL_W, CANONICAL_H),
        full_layout(1280, 768),
        full_layout(1024, 640),
        compact_layout(1452, 813, "performance"),
        compact_layout(1452, 813, "browse"),
        compact_layout(1024, 600, "performance"),
    ]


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
                "waveHeightPx": FULL_WAVE_H,
                "decksHeightPx": FULL_DECKS_H,
                "minWaveHeightPx": FULL_WAVE_H,
                "minDecksHeightPx": FULL_DECKS_H,
                "minLibraryHeightPx": FULL_MIN_LIB_H,
                "mixerWidthPx": FULL_MIXER_W,
                "columnGapPx": FULL_GAP,
                "treeWidthPx": FULL_TREE_W
            },
            "compact": {
                "barHeightPx": COMPACT_BAR_H,
                "statusHeightPx": COMPACT_STATUS_H,
                "headerHeightPx": COMPACT_HEADER_H,
                "browseRows": COMPACT_BROWSE_ROWS,
                "categoryColumnWidthPx": COMPACT_CATEGORY_W,
                # Pisos das bandas do Compact (gerador + motor leem daqui).
                "minTopbarHeightPx": COMPACT_MIN_TOPBAR_H,
                "minStatusHeightPx": COMPACT_MIN_STATUS_H,
                "minFxBandHeightPx": COMPACT_MIN_FXBAND_H,
                "minFooterHeightPx": COMPACT_MIN_FOOTER_H,
                # Fraccoes de altura medidas nas capturas do Nexus DJ.
                "topbarHeightFraction": round(NEXUS_TOPBAR_FRAC, 12),
                "statusHeightFraction": round(NEXUS_STATUS_FRAC, 12),
                # As ondas do Compact sao a REGIAO ELASTICA: o que sobra
                # depois da barra, da sub-barra, da faixa de efeitos e do
                # rodape. Nao ha fracao - ha um PISO.
                "minWavesHeightPx": COMPACT_MIN_WAVES_H,
                "fxBandHeightFraction": round(NEXUS_FXBAND_FRAC, 12),
                "footerHeightFraction": round(NEXUS_FOOTER_FRAC, 12),
                # Larguras fixas, como fraccao da largura.
                "infoBlockWidthFraction": round(NEXUS_INFOBLOCK_W, 12),
                "fxColumnWidthFraction": round(NEXUS_FXCOL_W, 12),
                "modebar": NEXUS_NAV,
                "viewModes": NEXUS_VIEW_MODES,
                "beatFx": NEXUS_BEAT_FX,
                "colorFx": NEXUS_COLOR_FX,
                "xpadDivisions": NEXUS_XPAD_DIVS,
                "browseCategories": NEXUS_BROWSE_CATEGORIES,
                "browseColumns": NEXUS_BROWSE_COLUMNS,
                "browseActions": NEXUS_BROWSE_ACTIONS,
                "fxColumn": [c["label"] for c in NEXUS_FXCOL],
                "cueColours": NEXUS_CUE_COLOURS,
            },
        },
        "figmaFrames": [s.as_dict() for s in all_screens()],
        # Geometria de REFERENCIA: a saida exacta do gerador nos tamanhos que
        # o gate do C++ tem de reproduzir. O motor em C++ (ResponsiveLayout.h)
        # e' verificado contra isto - e' a forma de garantir que o codigo
        # reproduz os frames do Figma sem copiar numeros a mao.
        "responsiveSpec": [
            {
                "id": s.id,
                "mode": s.mode,
                "state": s.state,
                "width": s.width,
                "height": s.height,
                "scale": round(s.scale, 6),
                "sections": [
                    {"id": sec.id, "x": sec.rect.x, "y": sec.rect.y,
                     "w": sec.rect.w, "h": sec.rect.h,
                     # Filhos com geometria (deck1, mixer, arvore, ...): o
                     # gate do C++ compara o motor contra isto AO PIXEL.
                     # As coordenadas dos filhos sao as absolutas do frame
                     # no modo Full (como no generator); no Compact os
                     # filhos sem rect (rotulos) ficam de fora.
                     "children": [
                         {"id": c["id"], **c["rect"]}
                         for c in sec.children if "rect" in c and "id" in c
                     ]}
                    for sec in s.sections
                ],
            }
            for s in reference_screens()
        ],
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


PLUGIN_HEAD = """// Plugin local do Figma Desktop — gerado por tools/figma_layout_generator.py.
//
// NAO EDITAR A MAO. Para regenerar:
//     python3 tools/figma_layout_generator.py --figma-plugin
//
// Como usar (Figma Desktop):
//   1. Plugins > Development > Import plugin from manifest...
//   2. Escolher tools/figma_plugin/manifest.json
//   3. Abrir o ficheiro Figma alvo e correr o plugin (Ctrl+Alt+P / Cmd+Alt+P)
//
// O plugin cria a pagina "Responsivo + Compact" com os frames do modo Full
// e do modo Compact. Nao usa a rede e nao depende do MCP — que tem um teto
// de 20 chamadas/mes no assento View do plano Starter.
//
// A spec e' embutida no ficheiro porque o Figma Desktop nao le o disco do
// gerador: o plugin tem de ser auto-contido.

"""


def emit_figma_plugin() -> str:
    """Emite o plugin local (code.js) com a spec embutida.

    O renderer vive em `figma_layout_renderer.js` e usa `await` de topo, que
    o runtime de plugin aceita mas o `node --check` nao — por isso vai
    envolvido numa IIFE assincrona.

    A spec e' embutida porque o Figma Desktop nao le o disco do gerador: o
    plugin tem de ser auto-contido.
    """
    raw = json.dumps(_spec_dicts(), separators=(",", ":"), ensure_ascii=False)
    if "'" in raw:
        raise ValueError("O spec contem aspas simples; JSON.parse('...') nao serve.")
    renderer = _load_renderer().rstrip("\n")
    renderer = renderer.replace("__SPEC__", "JSON.parse('" + raw + "')")
    renderer = renderer.replace("__COLOURS__", "JSON.parse('" +
                                json.dumps(COLOURS, separators=(",", ":")) + "')")
    renderer = renderer.replace("__NEXUS_COLOURS__", "JSON.parse('" +
                                json.dumps(NEXUS_COLOURS, separators=(",", ":")) + "')")
    # O runtime do Figma executa o ficheiro como o CORPO de uma funcao
    # assincrona: o `await` de topo e o `return` final sao validos. Nao
    # embrulhar numa IIFE — isso faria o `return` de topo ser invalido.
    return PLUGIN_HEAD + renderer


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
    ap.add_argument("--figma-plugin", action="store_true",
                    help="emite o plugin local do Figma Desktop (code.js)")
    args = ap.parse_args()

    if args.figma_js:
        print(emit_figma_js())
    elif args.layout_json:
        print(json.dumps(layout_json_fragment(), indent=2, ensure_ascii=False))
    elif args.print_summary:
        print_summary()
    elif args.figma_plugin:
        print(emit_figma_plugin())
    else:
        ap.print_help()


if __name__ == "__main__":
    main()

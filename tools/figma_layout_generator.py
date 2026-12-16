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
COMPACT_DECK_REGION_FRAC = 0.40   # a faixa de baixo (decks + browse)
COMPACT_HEADER_H = 44
COMPACT_WAVE_BARS = 26
COMPACT_BROWSE_ROWS = 9
COMPACT_CATEGORY_W = 190          # coluna de categorias do browse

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
              "bpm": "128.00", "key": "8A", "time": "-03:42"},
    "deck2": {"title": "On My Knees (MEDUN Remix)", "artist": "MEDUN, Schwartz",
              "bpm": "126.00", "key": "11A", "time": "-05:08"},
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
    """Layout Compact — modo XDJ/DDJ-400.

    Barra de modos em cima, big waveforms empilhadas, e uma faixa inferior
    dividida entre os decks (modo leitura) e o browse (overlay).
    """
    scale = compute_scale(width, height)

    bar_h = round(COMPACT_BAR_H * scale)
    deck_region_h = round(height * COMPACT_DECK_REGION_FRAC)
    wave_region_h = height - bar_h - deck_region_h
    bw_h = wave_region_h / 2
    header_h = round(COMPACT_HEADER_H * scale)

    deck_w = width / 2
    deck_top = bar_h + wave_region_h

    sections: list[Section] = []

    sections.append(Section(
        id="modebar",
        rect=Rect(0, 0, width, bar_h),
        kind="bar",
        children=[
            {"label": "SOURCE"}, {"label": "BROWSE"}, {"label": "TAG LIST"},
            {"label": "PLAYLIST"}, {"label": "SEARCH"}, {"label": "INFO"},
        ],
    ))

    sections.append(Section(
        id="bigwaveforms",
        rect=Rect(0, bar_h, width, wave_region_h),
        kind="wave",
        children=[
            # As coordenadas dos filhos sao RELATIVAS ao frame 'bigwaveforms'.
            {"id": "bigwaveform1", "rect": Rect(0, 0, width, bw_h).as_dict(),
             "colour": COLOURS["wave1"], "label": "DECK 1 — Too Hot For Drumstep"},
            {"id": "bigwaveform2",
             "rect": Rect(0, bw_h, width, bw_h).as_dict(),
             "colour": COLOURS["wave2"], "label": "DECK 2 — On My Knees (MEDUN Remix)"},
        ],
    ))

    sections.append(Section(
        id="deckrow",
        rect=Rect(0, deck_top, width, deck_region_h),
        kind="deckrow",
        children=[
            # waveformRect RELATIVO ao frame do deck (nao ao canvas).
            {"id": "deck1", "rect": Rect(0, deck_top, deck_w, deck_region_h).as_dict(),
             "mirrored": False, "headerH": header_h,
             "meta": DECK_TRACKS["deck1"],
             "waveformRect": Rect(12, header_h + 8,
                                  deck_w - 24, deck_region_h - header_h - 20).as_dict()},
            {"id": "deck2", "rect": Rect(deck_w, deck_top, width - deck_w, deck_region_h).as_dict(),
             "mirrored": True, "headerH": header_h,
             "meta": DECK_TRACKS["deck2"],
             "waveformRect": Rect(12, header_h + 8,
                                  width - deck_w - 24,
                                  deck_region_h - header_h - 20).as_dict()},
        ],
    ))

    if state == "browse":
        sections.append(Section(
            id="browseOverlay",
            rect=Rect(0, deck_top, width, deck_region_h),
            kind="browse",
            children=[
                # Coordenadas RELATIVAS ao frame do overlay.
                {"id": "browseCategories",
                 "rect": Rect(0, 0, COMPACT_CATEGORY_W, deck_region_h).as_dict(),
                 "items": BROWSE_CATEGORIES},
                {"id": "browseTracks",
                 "rect": Rect(COMPACT_CATEGORY_W, 0,
                              width - COMPACT_CATEGORY_W, deck_region_h).as_dict(),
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

_JS_TEMPLATE = r"""
// Gerado por tools/figma_layout_generator.py — NAO EDITAR A MAO.
// Executa no Figma pelo MCP `use_figma` ou dentro de um plugin local.
//
// O SPEC chega compacto (arrays) e e' expandido por `expand()` antes de ser
// usado — o corpo do gerador fica identico ao que produz a geometria em
// Source/layout.json.
//
// SPEC: [modo, estado, largura, altura, escala, nome, secoes]
//   secao: [kind, x, y, w, h, filhos]
//     'bar'      filhos: [rotulo]
//     'wave'     filhos: [id, x, y, w, h, cor, rotulo]
//     'deckrow'  filhos: [id, x, y, w, h, espelhado, headerH?, waveRect?]
//     'library'  filhos: [id, x, y, w, h]
//     'browse'   filhos: [id, x, y, w, h, payload]

const RAW = __SPEC__;
const C = __COLOURS__;

const rect = (a) => ({ x: a[0], y: a[1], w: a[2], h: a[3] });

function expand(raw) {
  return raw.map((s) => ({
    mode: s[0], state: s[1], width: s[2], height: s[3], scale: s[4],
    name: s[5],
    sections: s[6].map((sec) => {
      const kind = sec[0];
      const kids = sec[5].map((k) => {
        if (kind === 'bar') return { label: k[0] };
        if (kind === 'wave') {
          return { id: k[0], rect: rect(k.slice(1, 5)), colour: k[5], label: k[6] };
        }
        if (kind === 'deckrow') {
          // Posicoes fixas: [id,x,y,w,h,mirrored,headerH,waveRect,meta].
          const child = { id: k[0], rect: rect(k.slice(1, 5)), mirrored: k[5] };
          if (k.length > 6 && k[6] != null) child.headerH = k[6];
          if (k.length > 7 && k[7] != null) child.waveformRect = rect(k[7]);
          if (k.length > 8 && k[8] != null) child.meta = k[8];
          return child;
        }
        if (kind === 'library') return { id: k[0], rect: rect(k.slice(1, 5)) };
        const child = { id: k[0], rect: rect(k.slice(1, 5)), payload: k[5] };
        if (child.id === 'browseCategories') child.items = k[5];
        if (child.id === 'browseTracks') child.rows = k[5];
        return child;
      });
      return { id: sec[0] + '-' + kind, kind, rect: rect(sec.slice(1, 5)), children: kids };
    }),
  }));
}

const SPEC = expand(RAW);

const px = (v) => Math.round(v * 100) / 100;
const rgb = (hex) => {
  const h = hex.replace('#', '');
  return { r: parseInt(h.slice(0, 2), 16) / 255,
           g: parseInt(h.slice(2, 4), 16) / 255,
           b: parseInt(h.slice(4, 6), 16) / 255 };
};
const solid = (hex, opacity) => ({ type: 'SOLID', color: rgb(hex), opacity: opacity ?? 1 });

// ---- fontes -------------------------------------------------------------
const available = await figma.listAvailableFontsAsync();
const pick = (family, styles) => {
  for (const s of styles) {
    const hit = available.find((f) => f.fontName.family === family && f.fontName.style === s);
    if (hit) return hit.fontName;
  }
  const sameFamily = available.find((f) => f.fontName.family === family);
  if (sameFamily) return sameFamily.fontName;
  // Sem a familia preferida: usa QUALQUER fonte disponivel, para nunca
  // atirar no loadFontAsync com uma fonte que nao existe.
  return available[0].fontName;
};
const FONT_REGULAR = pick('Inter', ['Regular', 'Book', 'Normal']);
const FONT_BOLD = pick('Inter', ['Bold', 'Semi Bold', 'Semibold', 'Bold']);
await figma.loadFontAsync(FONT_REGULAR);
await figma.loadFontAsync(FONT_BOLD);

// ---- helpers ------------------------------------------------------------
const created = [];

function newFrame(parent, name, x, y, w, h, fillHex) {
  const f = figma.createFrame();
  f.name = name;
  f.resize(w, h);
  f.fills = fillHex ? [solid(fillHex)] : [];
  f.clipsContent = true;
  parent.appendChild(f);
  // x/y sao RELATIVOS ao pai: so se define depois de appendChild, ou o
  // reparenting preserva a posicao absoluta e o node sai deslocado.
  f.x = x;
  f.y = y;
  created.push(f.id);
  return f;
}

function newText(parent, name, chars, size, colour, bold, x, y, w, align) {
  const t = figma.createText();
  t.name = name;
  t.fontName = bold ? FONT_BOLD : FONT_REGULAR;
  t.characters = chars;
  t.fontSize = size;
  t.fills = [solid(colour)];
  t.resize(w, size * 1.4);
  t.textAutoResize = 'HEIGHT';
  t.textAlignHorizontal = align || 'LEFT';
  parent.appendChild(t);
  t.x = x;
  t.y = y;
  created.push(t.id);
  return t;
}

function newRect(parent, name, x, y, w, h, fillHex, radius) {
  const r = figma.createRectangle();
  r.name = name;
  r.resize(w, h);
  r.fills = [solid(fillHex)];
  if (radius) r.cornerRadius = radius;
  parent.appendChild(r);
  r.x = x;
  r.y = y;
  created.push(r.id);
  return r;
}

function newEllipse(parent, name, x, y, d, fillHex) {
  const e = figma.createEllipse();
  e.name = name;
  e.resize(d, d);
  e.fills = [solid(fillHex)];
  parent.appendChild(e);
  e.x = x;
  e.y = y;
  created.push(e.id);
  return e;
}

// Onda aproximada: barras com alturas pseudo-aleatorias (deterministicas).
function drawWave(parent, x, y, w, h, colour, label, bars) {
  const band = h / 3;
  for (let i = 0; i < bars; i++) {
    const bw = (w / bars) * 0.62;
    const bx = x + (i + 0.5) * (w / bars) - bw / 2;
    const seed = Math.sin((i + 1) * 12.9898) * 43758.5453;
    const frac = seed - Math.floor(seed);
    const bh = Math.max(2, band * (0.35 + frac * 0.9));
    newRect(parent, 'wave', bx, y + h / 2 - bh / 2, bw, bh, colour, 1);
  }
  if (label) {
    newText(parent, 'label', label, 12, C.textSecondary, false, x + 12, y + 6, w - 24);
  }
}

// ---- construcao ---------------------------------------------------------
const pages = figma.root.children;
let page = pages.find((p) => p.name === 'Responsivo + Compact');
if (!page) {
  page = figma.createPage();
  page.name = 'Responsivo + Compact';
}
await figma.setCurrentPageAsync(page);

// Remove frames anteriores com os mesmos nomes: o gerador e' idempotente.
const wanted = new Set(SPEC.map((s) => s[5]));
for (const node of page.children.filter((c) => wanted.has(c.name))) {
  node.remove();
}

// Afasta-se do que ja existe na pagina.
let cursorX = 0;
for (const child of page.children) {
  cursorX = Math.max(cursorX, child.x + child.width);
}
if (cursorX > 0) cursorX += 120;

const built = [];

for (const screen of SPEC) {
  const root = newFrame(page, screen.name, cursorX, 0, screen.width, screen.height,
                        C.background);
  root.fills = [solid(C.background)];

  // barra de modos (apenas no Compact)
  for (const section of screen.sections) {
    if (section.kind === 'bar') {
      const r = section.rect;
      const bar = newFrame(root, 'modebar', r.x, r.y, r.w, r.h, C.panelRaised);
      const items = section.children.map((c) => c.label);
      const pad = 16;
      const itemW = (r.w - pad * 2) / items.length;
      items.forEach((label, i) => {
        newText(bar, 'mode', label, 12, C.textSecondary, true,
                pad + i * itemW, (r.h - 16) / 2, itemW - 8, 'CENTER');
      });
      // divisor inferior
      newRect(bar, 'divider', 0, r.h - 1, r.w, 1, C.separator);
    }

    if (section.kind === 'wave') {
      const r = section.rect;
      const waveBox = newFrame(root, 'bigwaveforms', r.x, r.y, r.w, r.h, null);
      for (const child of section.children) {
        const cr = child.rect;
        newRect(waveBox, child.id, cr.x, cr.y, cr.w, cr.h, C.canvas);
        drawWave(waveBox, cr.x, cr.y, cr.w, cr.h, child.colour, child.label, 26);
      }
    }

    if (section.kind === 'deckrow') {
      for (const child of section.children) {
        if (child.id === 'mixer') {
          const cr = child.rect;
          newRect(root, 'mixer', cr.x, cr.y, cr.w, cr.h, C.panel);
          newText(root, 'mixerLabel', 'MIXER', 11, C.textTertiary, false,
                  cr.x + 8, cr.y + 8, cr.w - 16, 'CENTER');
          continue;
        }
        const cr = child.rect;
        const deck = newFrame(root, child.id, cr.x, cr.y, cr.w, cr.h, C.panel);
        const headerH = child.headerH || 44;
        const meta = child.meta || { title: 'Track', artist: 'Artist',
                                     bpm: '120.00', key: '8A', time: '-00:00' };

        // Cabecalho comum aos dois modos.
        newRect(deck, 'header', 0, 0, cr.w, headerH, C.panel);
        newRect(deck, 'headerDivider', 0, headerH - 1, cr.w, 1, C.separator);
        newText(deck, 'deckNumber', child.id === 'deck1' ? '1' : '2', 14,
                C.textPrimary, true, 8, 8, 24);
        newText(deck, 'title', meta.title, 15, C.textPrimary, true,
                34, 6, Math.max(80, cr.w * 0.34));
        newText(deck, 'artist', meta.artist, 11, C.textSecondary, false,
                34, 24, Math.max(80, cr.w * 0.30));
        newText(deck, 'bpm', meta.bpm, 11, C.textPrimary, false,
                cr.w - 190, 10, 70, 'RIGHT');
        newText(deck, 'key', meta.key, 11, C.key, true, cr.w - 112, 10, 40, 'CENTER');
        newText(deck, 'time', meta.time, 14, C.textSecondary, true,
                cr.w - 66, 8, 58, 'RIGHT');
        newText(deck, 'sync', 'SYNC', 10, C.textTertiary, false,
                cr.w - 190, 26, 40, 'LEFT');
        newText(deck, 'master', 'MASTER', 10, C.textTertiary, false,
                cr.w - 140, 26, 60, 'LEFT');

        const waveColour = child.id === 'deck1' ? C.wave1 : C.wave2;

        if (child.waveformRect) {
          // COMPACT: deck em modo LEITURA — cabecalho + mini waveform.
          const wr = child.waveformRect;
          newRect(deck, 'deckWave', wr.x, wr.y, wr.w, wr.h, C.canvas);
          drawWave(deck, wr.x, wr.y, wr.w, wr.h, waveColour, null, 30);
          newRect(deck, 'hotCue', wr.x + wr.w * 0.22, wr.y, 2, wr.h, C.cue);
          newRect(deck, 'loop', wr.x + wr.w * 0.55, wr.y, 2, wr.h, C.loop);
        } else {
          // FULL: wireframe do deck completo (jog, pads, transporte).
          // O wireframe encolhe com a ESCALA do ecra: a 1024x600 o deck tem
          // 200 px de altura e os controlos a 102 px nao cabem.
          const miniY = headerH + 6;
          const miniH = Math.max(18, Math.round(34 * screen.scale));
          newRect(deck, 'deckWave', 8, miniY, cr.w - 16, miniH, C.canvas);
          drawWave(deck, 8, miniY, cr.w - 16, miniH, waveColour, null, 30);

          const stripH = Math.max(20, Math.round(38 * screen.scale));
          const jogSize = Math.max(48, Math.round(102 * screen.scale));
          const padsW = Math.max(96, Math.round(160 * screen.scale));
          const padsH = Math.max(60, Math.round(100 * screen.scale));
          const jogY = cr.h - jogSize - stripH - 4;

          // Pads 4x2 no lado oposto ao jog.
          const padsX = child.mirrored ? cr.w - padsW - 12 : 12;
          for (let r = 0; r < 2; r++) {
            for (let c = 0; c < 4; c++) {
              newRect(deck, 'pad', padsX + c * (padsW / 4), jogY + r * (padsH / 2),
                      padsW / 4 - 3, padsH / 2 - 3,
                      (r === 0 && c === 0) ? C.accent : C.panelRaised, 2);
            }
          }

          // Jog wheel.
          const jogX = child.mirrored ? 12 : cr.w - jogSize - 12;
          newEllipse(deck, 'jog', jogX, jogY, jogSize, C.panelRaised);
          newEllipse(deck, 'jogInner', jogX + jogSize * 0.22, jogY + jogSize * 0.22,
                     jogSize * 0.56, C.canvas);
          newText(deck, 'jogBpm', '128', 15, C.textPrimary, true,
                  jogX + jogSize * 0.22, jogY + jogSize * 0.4, jogSize * 0.56, 'CENTER');

          // Transporte.
          newRect(deck, 'transport', 8, cr.h - stripH, cr.w - 16, stripH - 4, C.panelRaised);
        }
      }
    }

    if (section.kind === 'library') {
      const r = section.rect;
      for (const child of section.children) {
        const cr = child.rect;
        const isTree = child.id === 'libraryTree';
        newRect(root, child.id, cr.x, cr.y, cr.w, cr.h,
                isTree ? C.panel : C.background);
        if (isTree) {
          ['Collection', 'Playlists', 'Explorer', 'Devices', 'Histories',
           'Recordings'].forEach((label, i) => {
            newText(root, 'treeNode', label, 11,
                    i < 3 ? C.textPrimary : C.textTertiary, false,
                    cr.x + 14, cr.y + 16 + i * 22, cr.w - 24);
          });
        } else {
          ['Title / Artist', 'Album', 'Genre', 'Rating', 'Duration']
            .forEach((label, i) => {
              newText(root, 'column', label, 11, C.textTertiary, true,
                      cr.x + 14 + i * 150, cr.y + 10, 140);
            });
          for (let i = 0; i < 12; i++) {
            newRect(root, 'rowDivider', cr.x, cr.y + 32 + i * 24, cr.w, 1, C.separator);
            newText(root, 'rowTitle', 'Track ' + (i + 1), 11, C.textSecondary, false,
                    cr.x + 14, cr.y + 38 + i * 24, 220);
          }
        }
      }
    }

    if (section.kind === 'browse') {
      const r = section.rect;
      const overlay = newFrame(root, 'browseOverlay', r.x, r.y, r.w, r.h, C.background);
      overlay.strokes = [solid(C.separator)];
      for (const child of section.children) {
        const cr = child.rect;
        if (child.id === 'browseCategories') {
          newRect(overlay, 'categories', cr.x, cr.y, cr.w, cr.h, C.panel);
          child.items.forEach((label, i) => {
            newText(overlay, 'category', label, 11,
                    i === 0 ? C.accent : C.textSecondary, i === 0,
                    cr.x + 16, cr.y + 14 + i * 22, cr.w - 28);
          });
        } else {
          newRect(overlay, 'tracks', cr.x, cr.y, cr.w, cr.h, C.background);
          newText(overlay, 'breadcrumb', 'PLAYLIST  >  Stay Encore', 11,
                  C.textTertiary, false, cr.x + 16, cr.y + 10, cr.w - 32);
          const rowH = (cr.h - 40) / child.rows;
          for (let i = 0; i < child.rows; i++) {
            const y = cr.y + 36 + i * rowH;
            if (i % 2 === 0) {
              newRect(overlay, 'rowBg', cr.x, y, cr.w, rowH, C.panel);
            }
            newText(overlay, 'rowTitle', 'Track ' + (i + 1), 12, C.textPrimary, false,
                    cr.x + 18, y + rowH / 2 - 8, cr.w * 0.5);
            newText(overlay, 'rowKey', '8A', 11, C.key, false,
                    cr.x + cr.w - 150, y + rowH / 2 - 8, 40, 'RIGHT');
            newText(overlay, 'rowBpm', '128', 11, C.textSecondary, false,
                    cr.x + cr.w - 100, y + rowH / 2 - 8, 40, 'RIGHT');
            newText(overlay, 'rowTime', '05:12', 11, C.textSecondary, false,
                    cr.x + cr.w - 52, y + rowH / 2 - 8, 40, 'RIGHT');
          }
        }
      }
    }
  }

  built.push({ id: root.id, name: root.name, w: root.width, h: root.height,
               mode: screen.mode, state: screen.state });
  cursorX += screen.width + 120;
}

return { pageId: page.id, pageName: page.name, createdNodeIds: created,
         frames: built };
"""


def _compact_spec() -> list[list[Any]]:
    """Spec compacto: [modo, estado, W, H, escala, nome, secoes]."""
    out: list[list[Any]] = []
    for s in all_screens():
        secs: list[list[Any]] = []
        for sec in s.sections:
            r = sec.rect
            kids: list[list[Any]] = []
            for c in sec.children:
                if sec.kind == "bar":
                    kids.append([c["label"]])
                elif sec.kind == "wave":
                    cr = c["rect"]
                    kids.append([c["id"], cr["x"], cr["y"], cr["w"], cr["h"],
                                 c["colour"], c["label"]])
                elif sec.kind == "deckrow":
                    cr = c["rect"]
                    # Encoding POSICIONAL com placeholders explicitos: as
                    # posicoes sao sempre [id,x,y,w,h,mirrored,headerH,waveRect,meta].
                    # Sem os nulls, o 'meta' do layout Full cairia na posicao
                    # do 'headerH' e o JS leria-o como altura.
                    wr = c.get("waveformRect")
                    row = [c["id"], cr["x"], cr["y"], cr["w"], cr["h"],
                           c.get("mirrored", False),
                           c.get("headerH"),
                           [wr["x"], wr["y"], wr["w"], wr["h"]] if wr else None,
                           c.get("meta")]
                    kids.append(row)
                elif sec.kind == "library":
                    cr = c["rect"]
                    kids.append([c["id"], cr["x"], cr["y"], cr["w"], cr["h"]])
                elif sec.kind == "browse":
                    cr = c["rect"]
                    payload = c.get("items", c.get("rows"))
                    kids.append([c["id"], cr["x"], cr["y"], cr["w"], cr["h"],
                                 payload])
            secs.append([sec.kind, r.x, r.y, r.w, r.h, kids])
        out.append([s.mode, s.state, s.width, s.height, round(s.scale, 4),
                    s.name, secs])
    return out


def emit_figma_js() -> str:
    # O spec vai como JSON.parse('<json>'): as aspas simples evitam o
    # escaping fragil de aspas duplas quando o codigo e' transportado para
    # o Figma, e o JSON garante a forma dos dados.
    raw = json.dumps(_compact_spec(), separators=(",", ":"))
    if "'" in raw:
        raise ValueError("O spec contem aspas simples; JSON.parse('...') nao serve.")
    js = _JS_TEMPLATE.replace("__SPEC__", "JSON.parse('" + raw + "')")
    js = js.replace("__COLOURS__", "JSON.parse('" +
                    json.dumps(COLOURS, separators=(",", ":")) + "')")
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

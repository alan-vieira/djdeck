// Gerado por tools/figma_layout_generator.py — NAO EDITAR A MAO.
// Executa no Figma pelo MCP `use_figma` ou dentro de um plugin local.
//
// O SPEC chega como JSON.parse de uma lista de objectos (um por ecra). Cada
// ecra tem {mode, state, width, height, scale, name, sections[]} e cada
// seccao tem {id, kind, rect:{x,y,w,h}, children[]}.
//
// O encoding e' DICT-BASED de proposito: um encoding posicional obrigou a
// duplicar posicoes com placeholders e ja causou dois bugs silenciosos (um
// campo a cair na posicao de outro). Com objectos, um campo novo nao pode
// deslocar outro.
//
// As coordenadas dos filhos sao RELATIVAS ao frame da seccao.

const RAW = __SPEC__;
const C = __COLOURS__;
const NEXUS = __NEXUS_COLOURS__;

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
function drawWave(parent, x, y, w, h, colour, label, bars, pal) {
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
    newText(parent, 'label', label, 12, pal.textSecondary, false, x + 12, y + 6, w - 24);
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
const wanted = new Set(RAW.map((s) => s.name));
for (const node of page.children.filter((c) => wanted.has(c.name))) {
  node.remove();
}

let cursorX = 0;
for (const child of page.children) {
  cursorX = Math.max(cursorX, child.x + child.width);
}
if (cursorX > 0) cursorX += 120;

const built = [];

for (const screen of RAW) {
  const pal = screen.mode === 'compact' ? NEXUS : C;
  const root = newFrame(page, screen.name, cursorX, 0, screen.width, screen.height,
                        pal.background);

  for (const section of screen.sections) {
    const r = section.rect;

    // ---- 1. Barra de navegacao (Full: simples; Compact: estilo Nexus) ----
    if (section.kind === 'bar') {
      const bar = newFrame(root, 'modebar', r.x, r.y, r.w, r.h, pal.panelRaised);
      const nav = section.children.filter((c) => c.label);
      const brand = section.children.find((c) => c.brand);
      const hw = section.children.find((c) => c.hardware);
      const modes = section.children.find((c) => c.viewModes);
      const clock = section.children.find((c) => c.clock);

      let x = 16;
      if (brand) {
        newEllipse(bar, 'brandMark', x, r.h / 2 - 9, 18, pal.accent);
        newText(bar, 'brandText', 'djdeck', 13, pal.textPrimary, true,
                x + 24, r.h / 2 - 9, 90);
        x += 130;
      }
      const navW = nav.length ? 104 : 0;
      nav.forEach((c, i) => {
        newText(bar, 'mode', c.label, 12,
                c.active ? pal.accent : pal.textSecondary, true,
                x + i * navW, r.h / 2 - 8, navW - 12);
      });
      x += nav.length * navW;

      // Elementos alinhados a direita: pílula do hardware, modos, relógio.
      let rx = r.w - 16;
      if (clock) {
        newText(bar, 'clock', clock.clock, 12, pal.textSecondary, false,
                rx - 76, r.h / 2 - 8, 76, 'RIGHT');
        rx -= 88;
      }
      if (modes) {
        const mw = 68;
        modes.viewModes.forEach((m, i) => {
          newText(bar, 'viewMode', m, 11, pal.textTertiary, false,
                  rx - modes.viewModes.length * mw + i * mw, r.h / 2 - 8,
                  mw - 10, 'CENTER');
        });
        rx -= modes.viewModes.length * mw;
      }
      if (hw) {
        const pillW = Math.max(150, hw.hardware.length * 6.2);
        newRect(bar, 'hardwarePill', rx - pillW, r.h / 2 - 12, pillW, 24,
                pal.background, 12);
        newText(bar, 'hardwareText', hw.hardware, 10, '#3E9B5F', false,
                rx - pillW + 10, r.h / 2 - 7, pillW - 20, 'CENTER');
      }
      newRect(bar, 'divider', 0, r.h - 1, r.w, 1, pal.separator);
    }

    // ---- 2. Sub-barra de estado (REMAIN / VINYL / MASTER TEMPO) ----------
    if (section.kind === 'status') {
      const bar = newFrame(root, 'statusbar', r.x, r.y, r.w, r.h, pal.panel);
      let x = 16;
      for (const c of section.children) {
        newText(bar, 'statusLabel', c.label, 10, pal.textTertiary, false,
                x, r.h / 2 - 7, 90);
        x += 84;
        newText(bar, 'statusValue', c.value, 11, pal.textPrimary, true,
                x, r.h / 2 - 8, 90);
        x += 84;
        if (c.progress != null) {
          const pw = Math.max(80, r.w * 0.18);
          newRect(bar, 'progressTrack', x, r.h / 2 - 3, pw, 6, pal.separator, 3);
          newRect(bar, 'progressFill', x, r.h / 2 - 3, pw * c.progress, 6,
                  pal.accent, 3);
          x += pw + 16;
        }
      }
    }

    // ---- 3. Big waveforms + bloco de info a esquerda ----------------------
    if (section.kind === 'wave') {
      const waveBox = newFrame(root, 'bigwaveforms', r.x, r.y, r.w, r.h, null);
      for (const child of section.children) {
        const cr = child.rect;
        newRect(waveBox, child.id, cr.x, cr.y, cr.w, cr.h, pal.canvas);

        // Bloco de info do deck, a esquerda da waveform (estilo Nexus).
        if (child.info) {
          const ix = cr.x - 176;
          newText(waveBox, 'infoDeck', child.info.deck, 12, pal.textPrimary, true,
                  ix + 12, cr.y + 10, 100);
          newText(waveBox, 'infoSource', child.info.source, 10,
                  pal.textTertiary, false, ix + 12, cr.y + 30, 100);
          newText(waveBox, 'infoKey', child.info.key, 11, pal.textSecondary, true,
                  ix + 12, cr.y + 48, 100);
          newText(waveBox, 'infoBars', child.info.bars, 10, pal.textTertiary,
                  false, ix + 12, cr.y + 66, 120);
        }

        drawWave(waveBox, cr.x, cr.y, cr.w, cr.h, child.colour, child.label, 30, pal);

        // Playhead fixo a ~1/3 da largura da waveform (medido no Nexus).
        const ph = cr.x + cr.w * 0.335;
        newRect(waveBox, 'playhead', ph, cr.y, 2, cr.h, pal.playhead);
        newRect(waveBox, 'playheadTop', ph - 5, cr.y, 12, 10, pal.playhead);
      }
    }

    // ---- 4. Coluna de FX a direita ---------------------------------------
    if (section.kind === 'fxcolumn') {
      const col = newFrame(root, 'fxcolumn', r.x, r.y, r.w, r.h, pal.panel);
      let y = 12;
      for (const c of section.children) {
        newText(col, 'fxLabel', c.label, 10, pal.textTertiary, false, 12, y,
                r.w - 24);
        y += 16;
        newText(col, 'fxValue', c.value, 15,
                c.active ? pal.active : pal.textPrimary, true, 12, y, r.w - 24);
        y += 34;
      }
    }

    // ---- 5. Faixa BEAT FX / COLOR FX + knob de nivel --------------------
    // O X-PAD nao entra: o DDJ-400 nao tem X-Pad (e' peca do RX3/Nexus).
    if (section.kind === 'fxband') {
      const band = newFrame(root, 'fxband', r.x, r.y, r.w, r.h, pal.panelRaised);
      const fx = section.children.find((c) => c.effects);
      if (fx) {
        newText(band, 'fxBandTitle', 'BEAT FX / COLOR FX', 10,
                pal.textTertiary, false, 12, 6, 200);
        const ew = Math.max(66, (r.w * 0.62) / fx.effects.length);
        fx.effects.forEach((e, i) => {
          const on = e === fx.active;
          newRect(band, 'fxEffect', 12 + i * ew, 24, ew - 6, r.h - 32,
                  on ? pal.active : pal.background, 3);
          newText(band, 'fxEffectText', e, 10,
                  on ? '#FFFFFF' : pal.textSecondary, on,
                  12 + i * ew, 24 + (r.h - 32) / 2 - 6, ew - 6, 'CENTER');
        });

        // Knob de nivel do FX, no canto direito — o DDJ-400 tem um knob
        // unico de nivel, nao um X-Pad com divisoes rítmicas.
        const kd = Math.min(30, r.h - 34);
        const kx = r.w - kd - 16;
        const ky = 22;
        newEllipse(band, 'fxKnob', kx, ky, kd, pal.panelRaised);
        newEllipse(band, 'fxKnobInner', kx + 5, ky + 5, kd - 10, pal.background);
        newText(band, 'fxKnobLabel', fx.knob, 9, pal.textTertiary, false,
                kx - 96, ky + 4, 92, 'RIGHT');
        newText(band, 'fxKnobValue', fx.knobValue + '%', 12, pal.active, true,
                kx - 96, ky + 18, 92, 'RIGHT');
      }
    }

    // ---- 6. Rodape com os dois decks (estilo Nexus) ----------------------
    if (section.kind === 'deckfooter') {
      // Linha divisoria a cheio, medida no Nexus (rows 891..893).
      newRect(root, 'footerDivider', 0, r.y - 6, r.w, 2, pal.divider);

      for (const child of section.children) {
        const cr = child.rect;
        const meta = child.meta;
        const deck = newFrame(root, child.id, cr.x, cr.y, cr.w, cr.h, pal.canvas);
        const num = child.id === 'deck1' ? '1' : '2';

        // Cabecalho: numero em circulo, titulo, key, artista.
        newEllipse(deck, 'deckNumberCircle', 14, 12, 34, pal.active);
        newText(deck, 'deckNumber', num, 16, '#FFFFFF', true, 14, 20, 34, 'CENTER');
        newText(deck, 'deckLabel', 'DECK', 10, pal.textTertiary, false, 54, 14, 60);
        newText(deck, 'title', meta.title, 16, pal.textPrimary, true, 54, 28,
                cr.w * 0.42);
        newText(deck, 'key', meta.key, 13, pal.textSecondary, true,
                cr.w * 0.42, 12, 44);
        newText(deck, 'artist', meta.artist, 11, pal.textSecondary, false,
                cr.w * 0.42, 30, cr.w * 0.36);

        // Estado: TRACK / CONTINUE / QUANTIZE / HOT CUE / AUTO CUE.
        newText(deck, 'trackNo', 'TRACK ' + meta.trackNo, 10, pal.textTertiary,
                false, 14, 60, 110);
        newText(deck, 'status', meta.status, 10, pal.textSecondary, false,
                14, 76, 110);
        newText(deck, 'quantize', 'QUANTIZE', 10, pal.active, true, 140, 60, 90);
        newText(deck, 'hotCue', 'A.HOT CUE', 10, pal.textSecondary, false,
                240, 60, 90);
        newText(deck, 'autoCue', 'AUTO CUE', 10, pal.textSecondary, false,
                340, 60, 90);

        // REMAIN grande + TEMPO % + BPM, alinhados a direita.
        newText(deck, 'remainLabel', 'REMAIN', 10, pal.textTertiary, false,
                cr.w - 250, 56, 80);
        newText(deck, 'remain', meta.time, 26, pal.textPrimary, true,
                cr.w - 250, 70, 180, 'RIGHT');
        newText(deck, 'tempo', '0.00%', 14, pal.textSecondary, true,
                cr.w - 70, 62, 60, 'RIGHT');
        newRect(deck, 'bpmBox', cr.w - 78, 12, 64, 26, pal.active, 3);
        newText(deck, 'bpm', meta.bpm, 13, '#FFFFFF', true,
                cr.w - 78, 18, 64, 'CENTER');

        // Mini waveform com marcadores de cue coloridos.
        const waveY = 96;
        const waveH = Math.max(30, r.h - waveY - 26);
        drawWave(deck, 14, waveY, cr.w - 28, waveH, pal.wave, null, 40, pal);
        const cues = [pal.cueA, pal.cueB, pal.cueC, pal.cueD, pal.cueE, pal.cueF];
        const cuePos = [0.06, 0.22, 0.38, 0.55, 0.72, 0.88];
        cuePos.forEach((p, i) => {
          const cx = 14 + (cr.w - 28) * p;
          newRect(deck, 'cue', cx, waveY, 2, waveH, cues[i]);
          newText(deck, 'cueLabel', 'ABCDEF'[i], 9, cues[i], true,
                  cx - 3, waveY - 12, 14, 'CENTER');
        });

        // Barra de espectro/phrases colorida por baixo da mini waveform.
        const specY = waveY + waveH + 4;
        const segs = [pal.cueA, pal.cueC, pal.accent, pal.cueE, pal.cueD,
                      pal.accent, pal.cueC, pal.cueA];
        const segW = (cr.w - 28) / segs.length;
        segs.forEach((col, i) => {
          newRect(deck, 'phrase', 14 + i * segW, specY, segW - 2, 10, col);
        });
      }
    }

    // ---- 7. Deck row do modo Full (com jog, pads e transporte) ----------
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
          const wr = child.waveformRect;
          newRect(deck, 'deckWave', wr.x, wr.y, wr.w, wr.h, C.canvas);
          drawWave(deck, wr.x, wr.y, wr.w, wr.h, waveColour, null, 30, C);
          newRect(deck, 'hotCue', wr.x + wr.w * 0.22, wr.y, 2, wr.h, C.cue);
          newRect(deck, 'loop', wr.x + wr.w * 0.55, wr.y, 2, wr.h, C.loop);
        } else {
          const miniY = headerH + 6;
          const miniH = Math.max(18, Math.round(34 * screen.scale));
          newRect(deck, 'deckWave', 8, miniY, cr.w - 16, miniH, C.canvas);
          drawWave(deck, 8, miniY, cr.w - 16, miniH, waveColour, null, 30, C);

          const stripH = Math.max(20, Math.round(38 * screen.scale));
          const jogSize = Math.max(48, Math.round(102 * screen.scale));
          const padsW = Math.max(96, Math.round(160 * screen.scale));
          const padsH = Math.max(60, Math.round(100 * screen.scale));
          const jogY = cr.h - jogSize - stripH - 4;

          const padsX = child.mirrored ? cr.w - padsW - 12 : 12;
          for (let r = 0; r < 2; r++) {
            for (let c = 0; c < 4; c++) {
              newRect(deck, 'pad', padsX + c * (padsW / 4), jogY + r * (padsH / 2),
                      padsW / 4 - 3, padsH / 2 - 3,
                      (r === 0 && c === 0) ? C.accent : C.panelRaised, 2);
            }
          }

          const jogX = child.mirrored ? 12 : cr.w - jogSize - 12;
          newEllipse(deck, 'jog', jogX, jogY, jogSize, C.panelRaised);
          newEllipse(deck, 'jogInner', jogX + jogSize * 0.22, jogY + jogSize * 0.22,
                     jogSize * 0.56, C.canvas);
          newText(deck, 'jogBpm', '128', 15, C.textPrimary, true,
                  jogX + jogSize * 0.22, jogY + jogSize * 0.4, jogSize * 0.56, 'CENTER');

          newRect(deck, 'transport', 8, cr.h - stripH, cr.w - 16, stripH - 4, C.panelRaised);
        }
      }
    }

    // ---- 8. Biblioteca do modo Full -------------------------------------
    if (section.kind === 'library') {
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

    // ---- 9. Browse (overlay) --------------------------------------------
    if (section.kind === 'browse') {
      const overlay = newFrame(root, 'browseOverlay', r.x, r.y, r.w, r.h, pal.background);
      overlay.strokes = [solid(pal.separator)];
      for (const child of section.children) {
        const cr = child.rect;
        if (child.id === 'browseCategories') {
          newRect(overlay, 'categories', cr.x, cr.y, cr.w, cr.h, pal.panel);
          child.items.forEach((label, i) => {
            newText(overlay, 'category', label, 11,
                    i === 0 ? pal.accent : pal.textSecondary, i === 0,
                    cr.x + 16, cr.y + 14 + i * 22, cr.w - 28);
          });
        } else {
          newRect(overlay, 'tracks', cr.x, cr.y, cr.w, cr.h, pal.background);
          newText(overlay, 'breadcrumb', 'PLAYLIST  >  Stay Encore', 11,
                  pal.textTertiary, false, cr.x + 16, cr.y + 10, cr.w - 32);
          const rowH = (cr.h - 40) / child.rows;
          for (let i = 0; i < child.rows; i++) {
            const y = cr.y + 36 + i * rowH;
            if (i % 2 === 0) {
              newRect(overlay, 'rowBg', cr.x, y, cr.w, rowH, pal.panel);
            }
            newText(overlay, 'rowTitle', 'Track ' + (i + 1), 12, pal.textPrimary, false,
                    cr.x + 18, y + rowH / 2 - 8, cr.w * 0.5);
            newText(overlay, 'rowKey', '8A', 11, pal.key || '#A63031', false,
                    cr.x + cr.w - 150, y + rowH / 2 - 8, 40, 'RIGHT');
            newText(overlay, 'rowBpm', '128', 11, pal.textSecondary, false,
                    cr.x + cr.w - 100, y + rowH / 2 - 8, 40, 'RIGHT');
            newText(overlay, 'rowTime', '05:12', 11, pal.textSecondary, false,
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

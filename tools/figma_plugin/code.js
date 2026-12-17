// Plugin local do Figma Desktop — gerado por tools/figma_layout_generator.py.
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

const RAW = JSON.parse('[{"id":"full-1280x768","name":"Full 1280x768 — responsivo","width":1280,"height":768,"scale":1.0,"mode":"full","state":"performance","sections":[{"id":"bigwaveforms","kind":"wave","rect":{"x":0,"y":0,"w":1280,"h":129},"children":[{"id":"bigwaveform1","rect":{"x":0,"y":0,"w":1280,"h":64.5},"colour":"#007DE1","label":"DECK 1 — Too Hot For Drumstep"},{"id":"bigwaveform2","rect":{"x":0,"y":64.5,"w":1280,"h":64.5},"colour":"#A63031","label":"DECK 2 — On My Knees (MEDUN Remix)"}]},{"id":"decksAndMixer","kind":"deckrow","rect":{"x":0,"y":129,"w":1280,"h":229},"children":[{"id":"deck1","rect":{"x":0,"y":129,"w":585.0,"h":229},"mirrored":false,"meta":{"title":"Too Hot For Drumstep","artist":"Wondawulf","bpm":"132.0","key":"8A","remain":"04:55.334","tempo":"+1.54%","source":"USB1","bars":"159.4 BARS","trackNo":"21","status":"CONTINUE","master":true}},{"id":"mixer","rect":{"x":586.0,"y":129,"w":109,"h":229}},{"id":"deck2","rect":{"x":695.0,"y":129,"w":585.0,"h":229},"mirrored":true,"meta":{"title":"On My Knees (MEDUN Remix)","artist":"MEDUN, Schwartz","bpm":"130.0","key":"11A","remain":"03:56.284","tempo":"0.00%","source":"USB1","bars":"127.4 BARS","trackNo":"05","status":"CONTINUE","master":false}}]},{"id":"library","kind":"library","rect":{"x":0,"y":358,"w":1280,"h":410},"children":[{"id":"libraryTree","rect":{"x":0,"y":358,"w":249,"h":410}},{"id":"trackTable","rect":{"x":249,"y":358,"w":1031,"h":410}}]}]},{"id":"full-1024x600","name":"Full 1024x600 — responsivo","width":1024,"height":600,"scale":0.7812,"mode":"full","state":"performance","sections":[{"id":"bigwaveforms","kind":"wave","rect":{"x":0,"y":0,"w":1024,"h":101},"children":[{"id":"bigwaveform1","rect":{"x":0,"y":0,"w":1024,"h":50.5},"colour":"#007DE1","label":"DECK 1 — Too Hot For Drumstep"},{"id":"bigwaveform2","rect":{"x":0,"y":50.5,"w":1024,"h":50.5},"colour":"#A63031","label":"DECK 2 — On My Knees (MEDUN Remix)"}]},{"id":"decksAndMixer","kind":"deckrow","rect":{"x":0,"y":101,"w":1024,"h":200},"children":[{"id":"deck1","rect":{"x":0,"y":101,"w":457.0,"h":200},"mirrored":false,"meta":{"title":"Too Hot For Drumstep","artist":"Wondawulf","bpm":"132.0","key":"8A","remain":"04:55.334","tempo":"+1.54%","source":"USB1","bars":"159.4 BARS","trackNo":"21","status":"CONTINUE","master":true}},{"id":"mixer","rect":{"x":458.0,"y":101,"w":109,"h":200}},{"id":"deck2","rect":{"x":567.0,"y":101,"w":457.0,"h":200},"mirrored":true,"meta":{"title":"On My Knees (MEDUN Remix)","artist":"MEDUN, Schwartz","bpm":"130.0","key":"11A","remain":"03:56.284","tempo":"0.00%","source":"USB1","bars":"127.4 BARS","trackNo":"05","status":"CONTINUE","master":false}}]},{"id":"library","kind":"library","rect":{"x":0,"y":301,"w":1024,"h":299},"children":[{"id":"libraryTree","rect":{"x":0,"y":301,"w":200,"h":299}},{"id":"trackTable","rect":{"x":200,"y":301,"w":824,"h":299}}]}]},{"id":"compact-1452x813-performance","name":"Compact 1452x813 — performance","width":1452,"height":813,"scale":1.0,"mode":"compact","state":"performance","sections":[{"id":"modebar","kind":"bar","rect":{"x":0,"y":0,"w":1452,"h":43},"children":[{"label":"SOURCE"},{"label":"BROWSE"},{"label":"TAG LIST"},{"label":"PLAYLIST"},{"label":"SEARCH"},{"label":"MENU"},{"brand":true},{"hardware":"ALPHATHETA CORPORATION  DDJ-400"},{"viewModes":["DECKS","MIXER","PADS"]},{"clock":"00:00:00"},{"info":true}]},{"id":"statusbar","kind":"status","rect":{"x":0,"y":43,"w":1452,"h":41},"children":[{"label":"REMAIN","value":"00:04:55","progress":0.62},{"label":"VINYL","value":"VINYL 1","toggle":true},{"label":"VINYL","value":"VINYL 2","toggle":true}]},{"id":"bigwaveforms","kind":"wave","rect":{"x":0,"y":84,"w":1452,"h":468},"children":[{"id":"bigwaveform1","rect":{"x":177,"y":0,"w":1090,"h":234.0},"colour":"#F1E4CD","label":"","info":{"deck":"DECK 1","source":"USB1","key":"8A","bars":"159.4 BARS"}},{"id":"bigwaveform2","rect":{"x":177,"y":234.0,"w":1090,"h":234.0},"colour":"#F1E4CD","label":"","info":{"deck":"DECK 2","source":"USB1","key":"11A","bars":"127.4 BARS"}}]},{"id":"fxcolumn","kind":"fxcolumn","rect":{"x":1267,"y":84,"w":185,"h":468},"children":[{"label":"BEAT FX","value":"DELAY","active":true},{"label":"COLOR FX","value":"FILTER","active":true},{"label":"CH SELECT","value":"MASTER"},{"label":"FX LEVEL","value":"50%"},{"label":"BPM","value":"132.0"},{"label":"TIME","value":"57 msec"},{"label":"BEAT","value":"1/8 BEAT"},{"label":"ZOOM","value":"-  +"},{"label":"GRID","value":""}]},{"id":"fxband","kind":"fxband","rect":{"x":0,"y":552,"w":1452,"h":58},"children":[{"effects":["SPACE","DUB ECHO","CRUSH","SWEEP","NOISE","FILTER"],"active":"FILTER","title":"COLOR FX"},{"beatFx":["FLANGER","PHASER","ROLL","TRIPLE ROLL","HELIX","MOBIUS","DELAY"],"active":"TRIPLE ROLL","title":"BEAT FX"},{"divisions":["1/16","1/8","1/4","1/2","3/4","1","2","4"],"active":"1/8"}]},{"id":"deckfooter","kind":"deckfooter","rect":{"x":0,"y":610,"w":1452,"h":203},"children":[{"id":"deck1","rect":{"x":0,"y":0,"w":726.0,"h":203},"meta":{"title":"Too Hot For Drumstep","artist":"Wondawulf","bpm":"132.0","key":"8A","remain":"04:55.334","tempo":"+1.54%","source":"USB1","bars":"159.4 BARS","trackNo":"21","status":"CONTINUE","master":true},"mirrored":false},{"id":"deck2","rect":{"x":726.0,"y":0,"w":726.0,"h":203},"meta":{"title":"On My Knees (MEDUN Remix)","artist":"MEDUN, Schwartz","bpm":"130.0","key":"11A","remain":"03:56.284","tempo":"0.00%","source":"USB1","bars":"127.4 BARS","trackNo":"05","status":"CONTINUE","master":false},"mirrored":true}]}]},{"id":"compact-1452x813-browse","name":"Compact 1452x813 — browse","width":1452,"height":813,"scale":1.0,"mode":"compact","state":"browse","sections":[{"id":"modebar","kind":"bar","rect":{"x":0,"y":0,"w":1452,"h":43},"children":[{"label":"SOURCE"},{"label":"BROWSE"},{"label":"TAG LIST"},{"label":"PLAYLIST"},{"label":"SEARCH"},{"label":"MENU"},{"brand":true},{"hardware":"ALPHATHETA CORPORATION  DDJ-400"},{"viewModes":["DECKS","MIXER","PADS"]},{"clock":"00:00:00"},{"info":true}]},{"id":"statusbar","kind":"status","rect":{"x":0,"y":43,"w":1452,"h":41},"children":[{"label":"REMAIN","value":"00:04:55","progress":0.62},{"label":"VINYL","value":"VINYL 1","toggle":true},{"label":"VINYL","value":"VINYL 2","toggle":true}]},{"id":"bigwaveforms","kind":"wave","rect":{"x":0,"y":84,"w":1452,"h":468},"children":[{"id":"bigwaveform1","rect":{"x":177,"y":0,"w":1090,"h":234.0},"colour":"#F1E4CD","label":"","info":{"deck":"DECK 1","source":"USB1","key":"8A","bars":"159.4 BARS"}},{"id":"bigwaveform2","rect":{"x":177,"y":234.0,"w":1090,"h":234.0},"colour":"#F1E4CD","label":"","info":{"deck":"DECK 2","source":"USB1","key":"11A","bars":"127.4 BARS"}}]},{"id":"fxcolumn","kind":"fxcolumn","rect":{"x":1267,"y":84,"w":185,"h":468},"children":[{"label":"BEAT FX","value":"DELAY","active":true},{"label":"COLOR FX","value":"FILTER","active":true},{"label":"CH SELECT","value":"MASTER"},{"label":"FX LEVEL","value":"50%"},{"label":"BPM","value":"132.0"},{"label":"TIME","value":"57 msec"},{"label":"BEAT","value":"1/8 BEAT"},{"label":"ZOOM","value":"-  +"},{"label":"GRID","value":""}]},{"id":"fxband","kind":"fxband","rect":{"x":0,"y":552,"w":1452,"h":58},"children":[{"effects":["SPACE","DUB ECHO","CRUSH","SWEEP","NOISE","FILTER"],"active":"FILTER","title":"COLOR FX"},{"beatFx":["FLANGER","PHASER","ROLL","TRIPLE ROLL","HELIX","MOBIUS","DELAY"],"active":"TRIPLE ROLL","title":"BEAT FX"},{"divisions":["1/16","1/8","1/4","1/2","3/4","1","2","4"],"active":"1/8"}]},{"id":"deckfooter","kind":"deckfooter","rect":{"x":0,"y":610,"w":1452,"h":203},"children":[{"id":"deck1","rect":{"x":0,"y":0,"w":726.0,"h":203},"meta":{"title":"Too Hot For Drumstep","artist":"Wondawulf","bpm":"132.0","key":"8A","remain":"04:55.334","tempo":"+1.54%","source":"USB1","bars":"159.4 BARS","trackNo":"21","status":"CONTINUE","master":true},"mirrored":false},{"id":"deck2","rect":{"x":726.0,"y":0,"w":726.0,"h":203},"meta":{"title":"On My Knees (MEDUN Remix)","artist":"MEDUN, Schwartz","bpm":"130.0","key":"11A","remain":"03:56.284","tempo":"0.00%","source":"USB1","bars":"127.4 BARS","trackNo":"05","status":"CONTINUE","master":false},"mirrored":true}]},{"id":"browseOverlay","kind":"browse","rect":{"x":0,"y":610,"w":1452,"h":203},"children":[{"id":"browseCategories","rect":{"x":0,"y":0,"w":190,"h":203},"items":["PLAYLIST","ARTIST","ALBUM","TRACK","GENRE","KEY","BPM","RATING","COLOR","HISTORY","FOLDER"]},{"id":"browseTracks","rect":{"x":190,"y":0,"w":1262,"h":203},"rows":9,"columns":["TRACK","ARTIST","ALBUM","KEY","BPM","TIME","RATING"],"actions":["BACK","+ TODAS NA TAG LIST","CARREGAR 1ª NO DECK LIVRE"],"breadcrumb":"PLAYLIST  >  Stay Encore","source":"USB1"}]}]},{"id":"compact-1024x600-performance","name":"Compact 1024x600 — performance","width":1024,"height":600,"scale":0.7812,"mode":"compact","state":"performance","sections":[{"id":"modebar","kind":"bar","rect":{"x":0,"y":0,"w":1024,"h":36},"children":[{"label":"SOURCE"},{"label":"BROWSE"},{"label":"TAG LIST"},{"label":"PLAYLIST"},{"label":"SEARCH"},{"label":"MENU"},{"brand":true},{"hardware":"ALPHATHETA CORPORATION  DDJ-400"},{"viewModes":["DECKS","MIXER","PADS"]},{"clock":"00:00:00"},{"info":true}]},{"id":"statusbar","kind":"status","rect":{"x":0,"y":36,"w":1024,"h":24},"children":[{"label":"REMAIN","value":"00:04:55","progress":0.62},{"label":"VINYL","value":"VINYL 1","toggle":true},{"label":"VINYL","value":"VINYL 2","toggle":true}]},{"id":"bigwaveforms","kind":"wave","rect":{"x":0,"y":60,"w":1024,"h":334},"children":[{"id":"bigwaveform1","rect":{"x":125,"y":0,"w":769,"h":167.0},"colour":"#F1E4CD","label":"","info":{"deck":"DECK 1","source":"USB1","key":"8A","bars":"159.4 BARS"}},{"id":"bigwaveform2","rect":{"x":125,"y":167.0,"w":769,"h":167.0},"colour":"#F1E4CD","label":"","info":{"deck":"DECK 2","source":"USB1","key":"11A","bars":"127.4 BARS"}}]},{"id":"fxcolumn","kind":"fxcolumn","rect":{"x":894,"y":60,"w":130,"h":334},"children":[{"label":"BEAT FX","value":"DELAY","active":true},{"label":"COLOR FX","value":"FILTER","active":true},{"label":"CH SELECT","value":"MASTER"},{"label":"FX LEVEL","value":"50%"},{"label":"BPM","value":"132.0"},{"label":"TIME","value":"57 msec"},{"label":"BEAT","value":"1/8 BEAT"},{"label":"ZOOM","value":"-  +"},{"label":"GRID","value":""}]},{"id":"fxband","kind":"fxband","rect":{"x":0,"y":394,"w":1024,"h":56},"children":[{"effects":["SPACE","DUB ECHO","CRUSH","SWEEP","NOISE","FILTER"],"active":"FILTER","title":"COLOR FX"},{"beatFx":["FLANGER","PHASER","ROLL","TRIPLE ROLL","HELIX","MOBIUS","DELAY"],"active":"TRIPLE ROLL","title":"BEAT FX"},{"divisions":["1/16","1/8","1/4","1/2","3/4","1","2","4"],"active":"1/8"}]},{"id":"deckfooter","kind":"deckfooter","rect":{"x":0,"y":450,"w":1024,"h":150},"children":[{"id":"deck1","rect":{"x":0,"y":0,"w":512.0,"h":150},"meta":{"title":"Too Hot For Drumstep","artist":"Wondawulf","bpm":"132.0","key":"8A","remain":"04:55.334","tempo":"+1.54%","source":"USB1","bars":"159.4 BARS","trackNo":"21","status":"CONTINUE","master":true},"mirrored":false},{"id":"deck2","rect":{"x":512.0,"y":0,"w":512.0,"h":150},"meta":{"title":"On My Knees (MEDUN Remix)","artist":"MEDUN, Schwartz","bpm":"130.0","key":"11A","remain":"03:56.284","tempo":"0.00%","source":"USB1","bars":"127.4 BARS","trackNo":"05","status":"CONTINUE","master":false},"mirrored":true}]}]}]');
const C = JSON.parse('{"background":"#191919","active":"#007DE1","divider":"#EFEFEF","hardware":"#3E9B5F","playhead":"#E51E1F","wave":"#007DE1","panel":"#1A1A1A","panelRaised":"#282828","canvas":"#000000","separator":"#323232","textPrimary":"#FFFFFF","textSecondary":"#CCCCCC","textTertiary":"#AEAEAE","accent":"#007DE1","selection":"#052E64","wave1":"#007DE1","wave2":"#A63031","cue":"#A63031","loop":"#FF8C00","key":"#A63031"}');
const NEXUS = JSON.parse('{"background":"#09090B","panel":"#181818","panelRaised":"#1D1D1D","canvas":"#000000","separator":"#242426","divider":"#EFEFEF","textPrimary":"#FFFFFF","textSecondary":"#CCCCCC","textTertiary":"#8E8E92","accent":"#1E6AFF","active":"#E5641E","wave":"#F1E4CD","waveLow":"#D70F0C","playhead":"#E51E1F","hardware":"#3E9B5F","key":"#CCCCCC","cue":"#E51E1F","loop":"#E5641E","wave1":"#F1E4CD","wave2":"#F1E4CD","selection":"#052E64"}');
// Cores dos marcadores de cue A-F, medidas nas capturas do Nexus.
const CUE_COLOURS = ['#E51E1F', '#3499BF', '#2E841C', '#625B34', '#6A609C',
                     '#E5641E'];

const px = (v) => Math.round(v * 100) / 100;
const rgb = (hex) => {
  const h = hex.replace('#', '');
  return { r: parseInt(h.slice(0, 2), 16) / 255,
           g: parseInt(h.slice(2, 4), 16) / 255,
           b: parseInt(h.slice(4, 6), 16) / 255 };
};
// O sandbox do Figma Desktop (QuickJS) NAO aceita arrow function que devolve
// objecto com parentesis a volta — `=> ({...})` da SyntaxError ali (linha 49:25),
// ao contrario do Node. Por isso esta e' uma FUNCTION DECLARATIVA.
// Regra para todos os helpers daqui para baixo: funcao com `}` a fechar,
// nunca `=> ({`.
function solid(hex, opacity) {
  return {
    type: 'SOLID',
    color: rgb(hex),
    opacity: (opacity === undefined || opacity === null) ? 1 : opacity
  };
}

// ---- fontes -------------------------------------------------------------
async function main() {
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
    // Um texto VAZIO nao pode ser redimensionado: o Figma lanca. E um valor
    // undefined no `characters` tambem lanca. Por isso normaliza para ''
    // e salta o resize quando nao ha nada para mostrar.
    const text = (chars == null) ? '' : String(chars);
    t.characters = text;
    t.fontSize = size;
    t.fills = [solid(colour)];
    if (text.length > 0) {
      t.resize(w, size * 1.4);
    } else {
      t.resize(w, size * 1.4);
    }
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
    // A waveform e' UM SVG com todas as barras, nao `bars` rects.
  //
  // Motivo (medido): com rects individuais o plugin criava ~2000 nos e cada
  // propriedade e' um IPC para o renderer do Figma — a execucao passava de
  // 90 segundos no Figma Desktop. Um SVG por waveform corta isso para ~25
  // nos, e as barras continuam a ser vectores editaveis (nao raster).
  function drawWave(parent, x, y, w, h, colour, label, bars, pal) {
    const gap = w / bars;
    const bw = gap * 0.62;
    const band = h / 3;
    let paths = '';
    for (let i = 0; i < bars; i++) {
      const seed = Math.sin((i + 1) * 12.9898) * 43758.5453;
      const frac = seed - Math.floor(seed);
      const bh = Math.max(2, band * (0.35 + frac * 0.9));
      const bx = i * gap + (gap - bw) / 2;
      const by = (h - bh) / 2;
      paths += '<rect x="' + bx.toFixed(2) + '" y="' + by.toFixed(2) +
               '" width="' + bw.toFixed(2) + '" height="' + bh.toFixed(2) +
               '" rx="1" fill="' + colour + '"/>';
    }
    const svg = '<svg xmlns="http://www.w3.org/2000/svg" width="' +
                w.toFixed(2) + '" height="' + h.toFixed(2) +
                '" viewBox="0 0 ' + w.toFixed(2) + ' ' + h.toFixed(2) + '">' +
                paths + '</svg>';
    const wave = figma.createNodeFromSvg(svg);
    wave.name = 'wave';
    parent.appendChild(wave);
    wave.resize(w, h);
    wave.x = x;
    wave.y = y;
    created.push(wave.id);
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
        const info = section.children.find((c) => c.info);

        let x = 16;
        if (brand) {
          newEllipse(bar, 'brandMark', x, r.h / 2 - 9, 18, pal.accent);
          newText(bar, 'brandText', 'djdeck', 13, pal.textPrimary, true,
                  x + 24, r.h / 2 - 9, 90);
          x += 130;
        }
        // Largura do item de navegacao ADAPTATIVA. Era fixa (104px): a
        // 1452x813 cabia, mas a 1024x600 os seis itens ocupavam 624px e o
        // aglomerado da direita (pilula do hardware, modos, relogio, info)
        // comeca em rx=392 -> MENU batia em DECKS. A largura passa a ser o
        // espaco LIVRE entre a marca e o aglomerado, com tecto de 104.
        const infoW0 = info ? 62 : 0;
        const clockW0 = clock ? 88 : 0;
        const modesW0 = modes ? modes.viewModes.length * 68 : 0;
        const pillW0 = hw ? Math.max(170, hw.hardware.length * 6.6 + 44) : 0;
        const rx0 = r.w - 16 - infoW0 - clockW0 - modesW0 - pillW0;
        const navW = nav.length
          ? Math.max(56, Math.min(104, (rx0 - x - 8) / nav.length))
          : 0;
        nav.forEach((c, i) => {
          newText(bar, 'mode', c.label, 12,
                  c.active ? pal.accent : pal.textSecondary, true,
                  x + i * navW, r.h / 2 - 8, navW - 12);
        });
        x += nav.length * navW;

        // Elementos alinhados a direita. As larguras sao calculadas ANTES
        // de desenhar: desenhar e decrementar ao mesmo tempo fazia o texto
        // do relogio invadir a pílula do hardware.
        const infoW = info ? 62 : 0;
        const clockW = clock ? 88 : 0;
        const modesW = modes ? modes.viewModes.length * 68 : 0;
        // Largura da pill dimensionada pelo texto: 6.6 px por caractere em
        // Inter 10 + o ponto e as margens. A medicao anterior (6.2) deixava
        // o texto mais largo que a pill, e ele invadia o botao seguinte.
        const pillW = hw ? Math.max(170, hw.hardware.length * 6.6 + 44) : 0;

        let rx = r.w - 16 - infoW - clockW - modesW - pillW;
        if (hw) {
          newRect(bar, 'hardwarePill', rx, r.h / 2 - 12, pillW, 24,
                  pal.background, 12);
          newEllipse(bar, 'hardwareDot', rx + 10, r.h / 2 - 3, 6,
                     pal.hardware || '#3E9B5F');
          newText(bar, 'hardwareText', hw.hardware, 10,
                  pal.hardware || '#3E9B5F', false,
                  rx + 22, r.h / 2 - 7, pillW - 32, 'LEFT');
          rx += pillW;
        }
        if (modes) {
          const mw = 68;
          modes.viewModes.forEach((m, i) => {
            newText(bar, 'viewMode', m, 11, pal.textTertiary, false,
                    rx + i * mw, r.h / 2 - 8, mw - 10, 'CENTER');
          });
          rx += modesW;
        }
        if (clock) {
          newText(bar, 'clock', clock.clock, 12, pal.textSecondary, false,
                  rx, r.h / 2 - 8, clockW - 12, 'RIGHT');
          rx += clockW;
        }
        if (info) {
          newRect(bar, 'infoButton', rx, r.h / 2 - 11, 52, 22, pal.background, 3);
          newText(bar, 'infoText', 'INFO', 10, pal.textSecondary, true,
                  rx, r.h / 2 - 7, 52, 'CENTER');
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
        // O passo era fixo (16+34=50px por item). A 1452x813 a coluna tem
        // 468px e 9 itens cabem (450). A 1024x600 tem 334px: os tres
        // ultimos (BEAT, ZOOM, GRID) transbordavam para a faixa de efeitos
        // e colidiam com o X-PAD — medido no SVG. O passo passa a ser
        // proporcional a altura da coluna.
        const n = section.children.length;
        const step = (r.h - 20) / Math.max(1, n);
        const valSize = Math.min(15, Math.max(11, step - 20));
        let y = 10;
        for (const c of section.children) {
          newText(col, 'fxLabel', c.label, 10, pal.textTertiary, false, 12, y,
                  r.w - 24);
          // A linha de base do valor: step - valSize deixava o valor a
          // comecar 1px acima do fim do rotulo (medido no SVG). O +1 da-lhe
          // ar para respirar sem encostar no rotulo seguinte.
          const vy = y + step - valSize + 1;
          // O valor pode ser vazio (o GRID e' so um rotulo): nesse caso
          // desenha-se um marcador, nao um texto vazio.
          if (c.value) {
            newText(col, 'fxValue', c.value, valSize,
                    c.active ? pal.active : pal.textPrimary, true, 12, vy, r.w - 24);
          } else {
            newRect(col, 'fxMarker', 12, vy + 4, 18, valSize, pal.accent, 2);
          }
          y += step;
        }
      }

      // ---- 5. Faixa de efeitos: selecao de Beat FX / Color FX + X-PAD ------
      // O X-PAD e' superficie TOUCH: e' o que da ao DDJ-400 o poder que o
      // RX3 tem nativamente. O ecra do Compact vive no PC/tablet, logo pode
      // ser touch — exactamente como o Android onde corre o Nexus.
      if (section.kind === 'fxband') {
        const band = newFrame(root, 'fxband', r.x, r.y, r.w, r.h, pal.panelRaised);
        const colorFx = section.children.find((c) => c.effects);
        const beatFx = section.children.find((c) => c.beatFx);
        const pad = section.children.find((c) => c.divisions);

        // Divisao: Beat FX | Color FX | X-PAD (a ordem das capturas).
        const padW = pad ? Math.min(r.w * 0.34, 8 * 56 + 24) : 0;
        const fxW = (r.w - padW - 24) / 2;

        const drawFxGroup = (child, x0, w) => {
          if (!child) return;
          newText(band, 'fxGroupTitle', child.title, 9, pal.textTertiary, false,
                  x0, 5, w);
          // SEM piso de 52px: a 1024px o grupo BEAT FX (7 botoes) acabaria em
          // 12+7*52 = 376 e o COLOR FX comecaria em 338 — os dois grupos
          // sobrepunham-se (medido no SVG: DELAY <-> SPACE). A largura e'
          // sempre (w-12)/n, e encolhe com o ecra.
          const bw = (w - 12) / child[child.effects ? 'effects' : 'beatFx'].length;
          const list = child.effects || child.beatFx;
          // SEM piso de 52px: a 1024px o grupo BEAT FX (7 botoes) acabaria em
          // 12+7*52 = 376 e o COLOR FX comecaria em 338 — os dois grupos
          // sobrepunham-se (medido no SVG: DELAY <-> SPACE). A largura e'
          // sempre (w-12)/n, e encolhe com o ecra.
          list.forEach((e, i) => {
            const on = e === child.active;
            newRect(band, 'fxEffect', x0 + i * bw, 20, bw - 5, r.h - 28,
                    on ? pal.active : pal.background, 3);
            newText(band, 'fxEffectText', e, 9,
                    on ? '#FFFFFF' : pal.textSecondary, on,
                    x0 + i * bw, 20 + (r.h - 28) / 2 - 5, bw - 5, 'CENTER');
          });
        };

        drawFxGroup(beatFx, 12, fxW);
        drawFxGroup(colorFx, 12 + fxW, fxW);

        // O X-PAD: 8 segmentos, com o activo a laranja.
        if (pad) {
          const px0 = r.w - padW;
          newText(band, 'xpadTitle', 'X-PAD', 9, pal.textTertiary, false,
                  px0, 5, padW);
          const sw = (padW - 12) / pad.divisions.length;
          pad.divisions.forEach((d, i) => {
            const on = d === pad.active;
            newRect(band, 'xpadSeg', px0 + i * sw, 20, sw - 4, r.h - 28,
                    on ? pal.active : pal.background, 3);
            newText(band, 'xpadSegText', d, 9,
                    on ? '#FFFFFF' : pal.textSecondary, on,
                    px0 + i * sw, 20 + (r.h - 28) / 2 - 5, sw - 4, 'CENTER');
          });
        }
      }

      // ---- 6. Rodape com os dois decks (estilo Nexus) ----------------------
      if (section.kind === 'deckfooter') {
        // Linha divisoria a cheio, medida no Nexus (rows 891..893).
        newRect(root, 'footerDivider', 0, r.y - 6, r.w, 2, pal.divider);

        for (const child of section.children) {
          const cr = child.rect;
          const meta = child.meta;
          // O rect do filho e' RELATIVO a seccao (y=0). O frame do deck e'
          // filho do root, por isso tem de levar o offset da seccao (r.y).
          // Sem isto os decks ficavam em y=0, por cima das waveforms.
          const deck = newFrame(root, child.id, r.x + cr.x, r.y + cr.y, cr.w, r.h,
                                pal.canvas);
          const num = child.id === 'deck1' ? '1' : '2';

          // Cabecalho: rotulo DECK, numero em circulo, titulo, key, artista.
          newText(deck, 'deckLabel', 'DECK', 10, pal.textTertiary, false,
                  14, 14, 44);
          newEllipse(deck, 'deckNumberCircle', 52, 10, 32, pal.active);
          newText(deck, 'deckNumber', num, 16, '#FFFFFF', true, 52, 17, 32, 'CENTER');
          // O titulo comeca em x=94 e a key fica em cr.w*0.40. Um nome longo
          // ("On My Knees (MEDUN Remix)") transborda e bate na key — medido
          // no SVG: ox=21 num deck largo e ox=14 num estreito. Truncar ao
          // espaco LIVRE, que e' o que o Figma acabaria por fazer a ver.
          const titleX = 94;
          const keyX = Math.round(cr.w * 0.40);
          const titleW = Math.max(80, keyX - titleX - 12);
          const maxChars = Math.max(6, Math.floor(titleW / (16 * 0.55)));
          const title = meta.title.length > maxChars
            ? meta.title.slice(0, Math.max(1, maxChars - 1)) + '\u2026'
            : meta.title;
          newText(deck, 'title', title, 16, pal.textPrimary, true,
                  titleX, 10, titleW);
          newText(deck, 'key', meta.key, 13, pal.textSecondary, true,
                  cr.w * 0.40, 12, 44);
          newText(deck, 'artist', meta.artist, 11, pal.textSecondary, false,
                  cr.w * 0.40, 30, cr.w * 0.32);

          // Estado: TRACK / CONTINUE / QUANTIZE / A.HOT CUE / AUTO CUE.
          newText(deck, 'trackNo', 'TRACK ' + meta.trackNo, 10, pal.textTertiary,
                  false, 14, 56, 110);
          newText(deck, 'status', meta.status, 10, pal.textSecondary, false,
                  14, 72, 110);
          // Os tres rotulos de estado cabem em x=140/240/340 so se o deck
          // for largo. Em 1024x600 o deck tem 512px e a coluna da direita
          // (BPM/TEMPO/REMAIN) comeca em cr.w-346 = 166 -> colisao real,
          // medida no SVG: 12 sobreposicoes no rodape nesse tamanho. Nesse
          // caso ficam so QUANTIZE e AUTO CUE.
          // Os tres rotulos de estado cabem em x=140/240/340 so se o deck for
          // largo. Em 1024x600 o deck tem 512px e a coluna BPM/TEMPO/REMAIN
          // comeca em cr.w-346 = 156 -> a linha y=56 colidia (12 sobreposicoes
          // medidas no SVG). Em deck estreito os rotulos vao para a linha
          // y=90, abaixo do TRACK/CONTINUE e acima da mini-waveform.
          if (cr.w >= 700) {
            newText(deck, 'quantize', 'QUANTIZE', 10, pal.active, true, 140, 56, 90);
            newText(deck, 'hotCue', 'A.HOT CUE', 10, pal.textSecondary, false,
                    240, 56, 90);
            newText(deck, 'autoCue', 'AUTO CUE', 10, pal.textSecondary, false,
                    340, 56, 90);
          } else {
            // Em deck estreito (1024x600, cr.w=512) nao ha espaco vertical
            // entre o CONTINUE (y1=535 local) e os marcadores de cue
            // (y0=543 local): 8px, e um texto de 10px precisa de ~12. Os
            // rotulos de estado ficam de fora — sao estado, nao informacao
            // de faixa, e o rodape ja mostra titulo/artista/BPM/TEMPO/
            // REMAIN/waveform nesse tamanho.
          }

          // REMAIN grande + TEMPO % + BPM, alinhados a direita.
          //
          // Cada numero ocupa a SUA faixa: o REMAIN e' largo (o valor tem
          // 9 caracteres), o TEMPO e' estreito e o BPM fica numa caixa acima.
          // Sem esta separacao, os tres trespassavam um sobre o outro.
          const bpmW = 74;
          const tempoW = 68;
          const remainW = 190;
          const bpmX = cr.w - bpmW - 14;
          const tempoX = bpmX - tempoW - 10;
          const remainX = tempoX - remainW;

          newRect(deck, 'bpmBox', bpmX, 10, bpmW, 26, pal.active, 3);
          newText(deck, 'bpm', meta.bpm, 13, '#FFFFFF', true,
                  bpmX, 16, bpmW, 'CENTER');
          if (meta.master) {
            newText(deck, 'master', 'MASTER', 8, pal.textTertiary, false,
                    bpmX, 38, bpmW, 'CENTER');
          }

          newText(deck, 'tempo', 'TEMPO', 9, pal.textTertiary, false,
                  tempoX, 48, tempoW, 'RIGHT');
          newText(deck, 'tempoValue', meta.tempo, 14, pal.textSecondary, true,
                  tempoX, 64, tempoW, 'RIGHT');

          // O rotulo fica ACIMA do valor, com a base Y distinta: alinhados a
          // direita na mesma linha, as caixas cruzavam e o numero ficava
          // ilegivel por baixo do rotulo.
          newText(deck, 'remainLabel', 'REMAIN / TIME', 9, pal.textTertiary, false,
                  remainX, 48, remainW - 10, 'RIGHT');
          newText(deck, 'remain', meta.remain, 24, pal.textPrimary, true,
                  remainX, 74, remainW - 10, 'RIGHT');

          // Mini waveform com marcadores de cue coloridos.
          // waveY deixa folga para o REMAIN grande (que ocupa ate ~80) e
          // para os rotulos de cue, que ficam 12 px acima da waveform.
          const waveY = 104;
          const waveH = Math.max(24, r.h - waveY - 22);
          drawWave(deck, 14, waveY, cr.w - 28, waveH, pal.wave, null, 40, pal);
          const cuePos = [0.06, 0.22, 0.38, 0.55, 0.72, 0.88];
          cuePos.forEach((p, i) => {
            const cx = 14 + (cr.w - 28) * p;
            newRect(deck, 'cue', cx, waveY, 2, waveH, CUE_COLOURS[i]);
            newText(deck, 'cueLabel', 'ABCDEF'[i], 9, CUE_COLOURS[i], true,
                    cx - 3, waveY - 12, 14, 'CENTER');
          });

          // Barra de espectro/phrases colorida por baixo da mini waveform.
          const specY = waveY + waveH + 4;
          const segs = [CUE_COLOURS[0], CUE_COLOURS[2], pal.accent, CUE_COLOURS[4],
                        CUE_COLOURS[3], pal.accent, CUE_COLOURS[2], CUE_COLOURS[0]];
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
          // O DECK_TRACKS tem 'remain' (formato Nexus, 04:55.334); o modo Full
          // lia 'time'. Com 'time' em falta o valor chegava undefined ao texto
          // e o Figma atira ao escrever `characters` — sem mensagem util.
          const metaTitle = meta.title || 'Track';
          const metaArtist = meta.artist || 'Artist';
          const metaBpm = meta.bpm || '120.00';
          const metaKey = meta.key || '8A';
          const metaTime = meta.time || meta.remain || '-00:00';
          newText(deck, 'title', metaTitle, 15, C.textPrimary, true,
                  34, 6, Math.max(80, cr.w * 0.34));
          newText(deck, 'artist', metaArtist, 11, C.textSecondary, false,
                  34, 24, Math.max(80, cr.w * 0.30));
          newText(deck, 'bpm', metaBpm, 11, C.textPrimary, false,
                  cr.w - 190, 10, 70, 'RIGHT');
          newText(deck, 'key', metaKey, 11, C.key, true, cr.w - 112, 10, 40, 'CENTER');
          newText(deck, 'time', metaTime, 14, C.textSecondary, true,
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

      // ---- 9. Browse (overlay sobre o rodape) -----------------------------
      if (section.kind === 'browse') {
        const overlay = newFrame(root, 'browseOverlay', r.x, r.y, r.w, r.h,
                                 pal.background);
        overlay.strokes = [solid(pal.separator)];
        for (const child of section.children) {
          const cr = child.rect;
          if (child.id === 'browseCategories') {
            // Coluna de categorias (a ordem das capturas do Nexus).
            newRect(overlay, 'categories', cr.x, cr.y, cr.w, cr.h, pal.panel);
            // O passo e' calculado pelo espaco disponivel: com 11 categorias
            // a 22 px fixos, a ultima ficava cortada num rodape baixo.
            const step = Math.max(14, Math.min(22,
                (cr.h - 20) / Math.max(1, child.items.length)));
            child.items.forEach((label, i) => {
              newText(overlay, 'category', label, 11,
                      i === 0 ? pal.accent : pal.textSecondary, i === 0,
                      cr.x + 16, cr.y + 14 + i * step, cr.w - 28);
            });
          } else {
            // Tabela: breadcrumb, barra de acções, cabeçalhos, linhas.
            newRect(overlay, 'tracks', cr.x, cr.y, cr.w, cr.h, pal.background);

            newText(overlay, 'breadcrumb', child.breadcrumb || '', 12,
                    pal.textSecondary, true, cr.x + 16, cr.y + 8, cr.w * 0.4);
            newRect(overlay, 'sourceButton', cr.x + cr.w - 150, cr.y + 6, 60, 22,
                    pal.panelRaised, 3);
            newText(overlay, 'sourceText', child.source || 'USB1', 10,
                    pal.textSecondary, false, cr.x + cr.w - 150, cr.y + 10, 60,
                    'CENTER');
            newRect(overlay, 'closeButton', cr.x + cr.w - 84, cr.y + 6, 68, 22,
                    pal.panelRaised, 3);
            newText(overlay, 'closeText', 'CLOSE', 10, pal.textSecondary, false,
                    cr.x + cr.w - 84, cr.y + 10, 68, 'CENTER');

            // Barra de acções, como nas capturas.
            const acts = child.actions || [];
            let ax = cr.x + 16;
            acts.forEach((a) => {
              const aw = a.length * 6.6 + 24;
              newRect(overlay, 'action', ax, cr.y + 34, aw, 22, pal.panelRaised, 3);
              newText(overlay, 'actionText', a, 9, pal.textSecondary, false,
                      ax, cr.y + 39, aw, 'CENTER');
              ax += aw + 8;
            });

            // Cabecalhos das colunas.
            const cols = child.columns || [];
            const colW = (cr.w - 32) / Math.max(1, cols.length);
            cols.forEach((c, i) => {
              newText(overlay, 'column', c, 9, pal.textTertiary, true,
                      cr.x + 16 + i * colW, cr.y + 62, colW - 6, 'LEFT');
            });

            // Linhas: preview, campos, rating em estrelas, botoes 1 e 2.
            // Pitch minimo de 18px: o texto das linhas tem 11px e com o
            // pitch fixo de (h-96)/9 = 11,9px as linhas colavam umas nas
            // outras (62 sobreposicoes medidas no SVG no ecra de browse).
            // O numero de linhas passa a depender da altura disponivel.
            const minPitch = 18;
            const availH = cr.h - 78;
            const nRows = Math.max(3, Math.min(child.rows,
                                              Math.floor(availH / minPitch)));
            const rowH = availH / nRows;
            for (let i = 0; i < nRows; i++) {
              const y = cr.y + 78 + i * rowH;
              if (i % 2 === 0) {
                newRect(overlay, 'rowBg', cr.x, y, cr.w, rowH, pal.panel);
              }
              newEllipse(overlay, 'previewDot', cr.x + 18, y + rowH / 2 - 4, 8,
                         pal.accent);
              newText(overlay, 'rowTitle', 'Track ' + (i + 1), 11,
                      pal.textPrimary, false, cr.x + 34, y + rowH / 2 - 7,
                      colW - 12);
              newText(overlay, 'rowArtist', 'Artist ' + (i + 1), 11,
                      pal.textSecondary, false, cr.x + 16 + colW, y + rowH / 2 - 7,
                      colW - 6);
              newText(overlay, 'rowKey', '8A', 11, pal.textSecondary, false,
                      cr.x + 16 + colW * 3, y + rowH / 2 - 7, colW - 6);
              newText(overlay, 'rowBpm', '128.0', 11, pal.active, false,
                      cr.x + 16 + colW * 4, y + rowH / 2 - 7, colW - 6);
              newText(overlay, 'rowTime', '3:40', 11, pal.textSecondary, false,
                      cr.x + 16 + colW * 5, y + rowH / 2 - 7, colW - 6);
              // Rating em estrelas.
              for (let s = 0; s < 5; s++) {
                newText(overlay, 'rating', s < 4 ? '\u2605' : '\u2606', 9,
                        pal.active, false, cr.x + 16 + colW * 6 + s * 12,
                        y + rowH / 2 - 7, 12);
              }
              // Botoes de acao no fim da linha: play, +TAG, 1, 2.
              newRect(overlay, 'rowAction', cr.x + cr.w - 132, y + rowH / 2 - 8,
                      26, 16, pal.panelRaised, 2);
              newText(overlay, 'rowActionText', '\u25B6', 8, pal.textSecondary,
                      false, cr.x + cr.w - 132, y + rowH / 2 - 7, 26, 'CENTER');
              newText(overlay, 'rowTag', '+TAG', 8, pal.textSecondary, false,
                      cr.x + cr.w - 104, y + rowH / 2 - 7, 34, 'CENTER');
              newRect(overlay, 'rowLoad1', cr.x + cr.w - 64, y + rowH / 2 - 8,
                      26, 16, pal.panelRaised, 2);
              newText(overlay, 'rowLoad1Text', '1', 9, pal.textSecondary, false,
                      cr.x + cr.w - 64, y + rowH / 2 - 7, 26, 'CENTER');
              newRect(overlay, 'rowLoad2', cr.x + cr.w - 34, y + rowH / 2 - 8,
                      26, 16, pal.panelRaised, 2);
              newText(overlay, 'rowLoad2Text', '2', 9, pal.textSecondary, false,
                      cr.x + cr.w - 34, y + rowH / 2 - 7, 26, 'CENTER');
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

}

// Envolvido em async function + catch: o Figma mostra o erro num toast
// em vez de um popup de sintaxe sem contexto. Um erro de runtime real
// (fonte em falta, frame invalido) passa a dizer o que foi.
main().then((r) => {
  figma.notify('Layout gerado: ' + r.frames.length + ' frames na pagina \''
    + r.pageName + '\'');
}).catch((e) => {
  figma.notify('Erro: ' + (e && e.message ? e.message : String(e)),
               { error: true });
});

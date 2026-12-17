// Mock do runtime do Figma Plugin API.
//
// Executa o code.js do plugin SEM abrir o Figma, para apanhar erros que o
// `node --check` nao ve.
//
//   node tools/figma_plugin/mock_runtime.js tools/figma_plugin/code.js
//
// Porque e' preciso: o sandbox do Figma (QuickJS, modo script) e' mais
// POBRE que o Node. O `node --check` tratava o ficheiro como modulo ES e
// aceitava top-level await; o Figma parseia-o como script e atira
// "SyntaxError: expecting ';'". Este mock corre o ficheiro no MESMO modo
// (script, sem top-level await) e por isso apanha essa classe de erro.
//
// Reproduz ainda as restricoes que o Figma real impoe e que ja causaram
// atiramentos: `characters = undefined` lanca, e um texto vazio e' um bug
// (rotulo invisivel) — sai com codigo 3.
//
// O report corre no `figma.notify` de sucesso: e' ai que o plugin termina.
//
// Codigos de saida:
//   0  tudo bem
//   1  excecao de runtime
//   2  a pagina nao foi criada
//   3  algum texto ficou vazio
//   4  geometria errada (elemento no sitio errado)

'use strict';

const fs = require('fs');

let idCounter = 1;
const nextId = () => `${idCounter++}:1`;

class BaseNode {
  constructor(type) {
    this.id = nextId();
    this.type = type;
    this.name = '';
    this.x = 0;
    this.y = 0;
    this.width = 0;
    this.height = 0;
    this.children = [];
    this.parent = null;
    this.visible = true;
    this.opacity = 1;
    this.fills = [];
    this.strokes = [];
    this.cornerRadius = 0;
    this.clipsContent = false;
    this.fixedRatio = false;
    this.constraints = { horizontal: 'MIN', vertical: 'MIN' };
    this.rotation = 0;
  }

  appendChild(child) {
    if (child.parent) {
      child.parent.children = child.parent.children.filter((c) => c !== child);
    }
    child.parent = this;
    this.children.push(child);
    return child;
  }

  remove() {
    if (this.parent) {
      this.parent.children = this.parent.children.filter((c) => c !== this);
      this.parent = null;
    }
  }

  resize(w, h) {
    this.width = w;
    this.height = h;
  }

  set fills(v) { this._fills = v; }
  get fills() { return this._fills; }
  set strokes(v) { this._strokes = v; }
  get strokes() { return this._strokes; }
  clone() { return this; }
  removeText() {}
}

class FrameNode extends BaseNode {
  constructor() {
    super('FRAME');
    this.layoutMode = 'NONE';
  }
}

class RectangleNode extends BaseNode {
  constructor() { super('RECTANGLE'); }
}

class EllipseNode extends BaseNode {
  constructor() { super('ELLIPSE'); }
}

class TextNode extends BaseNode {
  constructor() {
    super('TEXT');
    this._characters = '';
    this.fontSize = 12;
    this.fontName = { family: 'Inter', style: 'Regular' };
    this.textAutoResize = 'NONE';
    this.textAlignHorizontal = 'LEFT';
    this.textAlignVertical = 'TOP';
  }

  set characters(v) {
    // O Figma real lanca se `characters` for undefined.
    if (v === undefined || v === null) {
      throw new Error('characters = undefined num TEXT (' + this.name + ')');
    }
    this._characters = String(v);
  }

  get characters() { return this._characters; }

  set textAutoResize(v) {
    if (v === 'HEIGHT' && this.width === 0) {
      throw new Error('textAutoResize=HEIGHT sem largura num TEXT (' + this.name + ')');
    }
    this._textAutoResize = v;
  }

  get textAutoResize() { return this._textAutoResize; }
}

class PageNode extends BaseNode {
  constructor(name) {
    super('PAGE');
    this.name = name;
  }
}

const pages = [];

const figma = {
  root: {
    get children() { return pages; },
  },
  createFrame: () => new FrameNode(),
  createRectangle: () => new RectangleNode(),
  createEllipse: () => new EllipseNode(),
  createText: () => new TextNode(),
  // createNodeFromSvg: o mock cria UM no com as dimensoes do SVG. E' o que
  // o Figma faz em espaco de nos (um frame com os paths dentro), e e' o que
  // interessa para a contagem.
  createNodeFromSvg: (svg) => {
    const wm = /width="([\d.]+)"/.exec(svg);
    const hm = /height="([\d.]+)"/.exec(svg);
    const f = new FrameNode();
    f.name = 'svg';
    f.width = wm ? parseFloat(wm[1]) : 0;
    f.height = hm ? parseFloat(hm[1]) : 0;
    return f;
  },
  createPage: () => {
    const pg = new PageNode('untitled');
    pages.push(pg);
    return pg;
  },
  listAvailableFontsAsync: async () => ([
    { fontName: { family: 'Inter', style: 'Regular' } },
    { fontName: { family: 'Inter', style: 'Bold' } },
  ]),
  loadFontAsync: async () => {},
  setCurrentPageAsync: async () => {},
  currentPage: null,
};

// ---- report ---------------------------------------------------------------

function report() {
  console.log('PAGINAS:', pages.map((p) => p.name).join(', '));

  const page = pages.find((p) => p.name === 'Responsivo + Compact');
  if (!page) {
    console.log('ERRO: a pagina "Responsivo + Compact" nao foi criada');
    return 2;
  }

  for (const f of page.children) {
    console.log('  frame:', f.name, f.width + 'x' + f.height,
                '| filhos:', f.children.length);
  }

  // Inventario de textos: nenhum pode ter ficado vazio (rotulo invisivel).
  const textos = [];
  (function walk(n, path) {
    if (n.type === 'TEXT') {
      textos.push({ path, name: n.name, chars: n.characters });
    }
    for (const c of (n.children || [])) walk(c, path + '/' + n.name);
  })(page, '');

  const vazios = textos.filter((t) => !t.chars);
  console.log('  textos:', textos.length, '| vazios:', vazios.length);
  if (vazios.length) {
    console.log('  VAZIOS:', JSON.stringify(vazios.slice(0, 10)));
    return 3;
  }

  // Geometria: os decks do Compact tem de ficar no rodape (y=610 e nao 0).
  // Um bug real aconteceu aqui: o rect do filho e' relativo a seccao, e o
  // frame do deck e' filho do root — sem o offset da seccao os decks ficavam
  // por cima das waveforms.
  let mau = 0;
  for (const f of page.children) {
    if (!f.name || f.name.indexOf('Compact 1452') !== 0) continue;
    for (const c of f.children) {
      if (c.name !== 'deck1' && c.name !== 'deck2') continue;
      console.log('    DUMP', f.name, '->', c.name,
                  'x=' + c.x, 'y=' + c.y, 'h=' + c.height);
      if (c.y === 0) {
        console.log('    ERRO: ' + c.name + ' em y=0 (deveria estar no rodape)');
        mau++;
      }
    }
  }
  if (mau) return 4;

  return 0;
}

// ---- execucao -------------------------------------------------------------

const file = process.argv[2];
if (!file) {
  console.error('uso: node mock_runtime.js <code.js>');
  process.exit(2);
}

const code = fs.readFileSync(file, 'utf8');

// O Figma executa o code.js como SCRIPT (nao como modulo): nao ha top-level
// await nem top-level return. O mock usa `vm.runInThisContext`, que e'
// exactamente o mesmo modo — por isso apanha o SyntaxError que o Node
// deixava passar.
const vm = require('vm');

globalThis.figma = figma;

let reportCode = 0;
let reportDone = false;

figma.notify = function (msg, opts) {
  const prefix = opts && opts.error ? '  NOTIFY (ERRO): ' : '  NOTIFY: ';
  console.log(prefix + msg);
  if (opts && opts.error) {
    reportDone = true;
    process.exitCode = 1;
    return;
  }
  if (!reportDone) {
    reportDone = true;
    reportCode = report();
    process.exitCode = reportCode;
  }
};

try {
  vm.runInThisContext(code, { filename: file });
} catch (e) {
  console.error('EXCEPCAO:', e && e.stack ? e.stack : e);
  process.exitCode = 1;
}

// Mock do runtime do Figma Plugin API.
//
// Executa o code.js do plugin SEM abrir o Figma, para apanhar erros de
// runtime que o `node --check` nao ve.
//
//   node tools/figma_plugin/mock_runtime.js tools/figma_plugin/code.js
//
// Reproduz as restricoes que o Figma real impoe e que causes atirarem:
//   - `characters = undefined` lanca;
//   - `resize()` num texto sem conteudo lanca;
//   - `textAutoResize = 'HEIGHT'` sem largura lanca.
//
// Cada uma destas regras apanhou um bug real do plugin: o `meta.time`
// inexistente (undefined ao texto) e o `fxValue` vazio do item GRID.
//
// Sai com codigo 3 se algum texto ficar vazio — o Figma nao accepta.

// Mock do runtime do Figma Plugin API, para EXECUTAR o plugin local sem
// abrir o Figma. Serve para apanhar erros de runtime (metodos inexistentes,
// tipos errados) que o `node --check` nao ve.
//
//   node mock_figma_runtime.js tools/figma_plugin/code.js

const fs = require('fs');

const nodes = [];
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
    nodes.push(this);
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
  constructor() {
    super('RECTANGLE');
  }
}

class EllipseNode extends BaseNode {
  constructor() {
    super('ELLIPSE');
  }
}

class TextNode extends BaseNode {
  constructor() {
    super('TEXT');
    this.characters = '';
    this.fontSize = 12;
    this.fontName = { family: 'Inter', style: 'Regular' };
    this.textAutoResize = 'NONE';
    this.textAlignHorizontal = 'LEFT';
    this.textAlignVertical = 'TOP';
  }
  resize(w, h) {
    // O Figma real lanca se o texto nao tem conteudo ao ser redimensionado.
    if (!this.characters) {
      throw new Error('resize() em TEXT sem characters: ' + this.name);
    }
    this.width = w;
    this.height = h;
  }
  set characters(v) {
    if (v === undefined || v === null) {
      throw new Error('characters = undefined num TEXT (' + this.name + ')');
    }
    this._characters = String(v);
  }
  set textAutoResize(v) {
    if (v === 'HEIGHT' && this.width === 0) {
      throw new Error('textAutoResize=HEIGHT sem largura num TEXT (' + this.name + ')');
    }
    this._textAutoResize = v;
  }
  get textAutoResize() { return this._textAutoResize; }
  get characters() { return this._characters; }
}

class PageNode extends BaseNode {
  constructor(name) {
    super('PAGE');
    this.name = name;
  }
  appendChild(child) {
    // Uma page aceita VARIOS filhos (o Figma permite varias frames na mesma
    // pagina).
    if (child.parent) {
      child.parent.children = child.parent.children.filter((c) => c !== child);
    }
    child.parent = this;
    this.children.push(child);
    return child;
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

// O plugin usa `return` no topo do ficheiro -> o runtime do Figma aceita.
// Para o Node, embrulhamos o codigo e chamamos a funcao.
const code = fs.readFileSync(process.argv[2], 'utf8');
// O plugin usa 'return' no topo do ficheiro. O runtime do Figma executa o
// ficheiro como o corpo de uma funcao, por isso o mock faz o mesmo: a
// funcao devolve o valor do return.
// O runtime do Figma executa o ficheiro como o corpo de uma funcao
// assincrona: `await` de topo e `return` final sao validos. O mock faz o
// mesmo, chamando a funcao e awaiting o resultado.
const wrapped = `
(async function () {
  const __plugin = async function () {
${code}
  };
  return await __plugin();
})().then((res) => {
  console.log('RESULTADO:', JSON.stringify(res, null, 2));
  console.log('PAGINAS:', figma.root.children.map((p) => p.name).join(', '));
  const page = figma.root.children.find((p) => p.name === 'Responsivo + Compact');
  if (!page) { console.log('ERRO: pagina nao criada'); process.exit(2); }
  for (const f of page.children) {
    console.log('  frame:', f.name, f.width + 'x' + f.height,
                '| filhos:', f.children.length);
  }
  // Inventario: nenhum texto pode ter ficado vazio.
  const textos = [];
  (function walk(n, path) {
    if (n.type === 'TEXT') textos.push({ path, name: n.name, chars: n.characters });
    for (const c of (n.children || [])) walk(c, path + '/' + n.name);
  })(page, '');
  const vazios = textos.filter((t) => !t.chars);
  console.log('  textos:', textos.length, '| vazios:', vazios.length);
  if (vazios.length) {
    console.log('  VAZIOS:', JSON.stringify(vazios.slice(0, 10)));
    process.exit(3);
  }
  process.exit(0);
}).catch((e) => {
  console.error('EXCEPCAO:', e && e.stack ? e.stack : e);
  process.exit(1);
});
`;

// Instrumentacao: o mock registra os argumentos de newRect quando o fill
// e' undefined, para apanhar o chamador.
const origCreateRect = figma.createRectangle;
figma.createRectangle = () => new RectangleNode();

const vm = require('vm');
const ctx = vm.createContext({ figma, console, process, __filename: 'plugin' });
vm.runInContext(wrapped, ctx, { filename: process.argv[2] });

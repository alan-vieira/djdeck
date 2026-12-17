// Portas de compatibilidade do sandbox do Figma (QuickJS).
//
// O Node aceita sintaxes que o sandbox do Figma rejeita. Um gate que nao as
// detecte manda o utilizador ao Figma buscar um SyntaxError opaco.
//
// O mais traicoeiro dos tres ja quebrou o plugin em producao:
// o top-level `await`. No QuickJS (modo script) `await` nao e' palavra
// reservada, e o parser atira "SyntaxError: expecting ';'". Passa em Node
// porque o Node trata o ficheiro como modulo ES.
//
// ESSE e' detectado pelo mock_runtime.js, que corre o ficheiro no MESMO
// modo script (vm.runInThisContext) e reproduz o erro. Este gate cobre os
// outros padroes, que sao por linha e nao dependem de modo de execucao.
//
// Uso: node tools/figma_plugin/check_quickjs.js tools/figma_plugin/code.js

'use strict';

const fs = require('fs');

const file = process.argv[2];
if (!file) {
  console.error('uso: node check_quickjs.js <code.js>');
  process.exit(2);
}

const src = fs.readFileSync(file, 'utf8');
const lines = src.split('\n');

let falhou = 0;
const erro = function (linha, msg) {
  console.log('ERRO  L' + linha + ': ' + msg);
  falhou++;
};

for (let i = 0; i < lines.length; i++) {
  const n = i + 1;
  const l = lines[i];

  // Linhas de comentario nao contam: os proprios comentarios deste ficheiro
  // mencionam os padroes que ele detecta.
  if (/^\s*(\/\/|\/\*|\*)/.test(l)) continue;

  if (/=>\s*\(\s*\{/.test(l)) {
    erro(n, 'arrow a devolver objecto com parenteses: ' + l.trim().slice(0, 60) +
        ' -> converter em function declarativa');
  }
  if (l.indexOf('??') !== -1) {
    erro(n, 'operador ??: ' + l.trim().slice(0, 60));
  }
  if (l.indexOf('?.') !== -1) {
    erro(n, 'optional chaining ?.: ' + l.trim().slice(0, 60));
  }
}

if (falhou) {
  console.log('\n' + falhou + ' problema(s) de compatibilidade. ' +
              'O QuickJS do Figma rejeita-os.');
  process.exit(1);
}
console.log('Compatibilidade QuickJS: OK (' + lines.length + ' linhas)');

# Plugin local do Figma Desktop — gerador de layout do djdeck

Este plugin cria a pagina **"Responsivo + Compact"** no ficheiro Figma com os
cinco frames do gerador:

| Frame | Modo | Estado |
|---|---|---|
| Full 1280x768 — responsivo | Full | performance |
| Full 1024x600 — responsivo | Full | performance |
| Compact 1452x813 — performance | Compact | performance |
| Compact 1452x813 — browse | Compact | browse |
| Compact 1024x600 — performance | Compact | performance |

## Porquê um plugin e não o MCP

O MCP do Figma tem um teto de **20 chamadas por mês** no assento `View` do
plano Starter. O plugin local nao passa pelo MCP e nao tem limite. O plugin
nao usa a rede.

## Como usar

1. Instalar/abrir o **Figma Desktop** (nao o Figma no browser).
2. `Plugins > Development > Import plugin from manifest...`
3. Escolher `tools/figma_plugin/manifest.json` deste repositorio.
4. Abrir o ficheiro Figma alvo.
5. Correr o plugin (`Ctrl+Alt+P` no Windows, `Cmd+Option+P` no macOS).

O plugin e' **idempotente**: remove os frames anteriores com os mesmos nomes
antes de criar os novos, por isso pode ser corrido varias vezes.

## Verificar antes de correr

Quatro portas, por esta ordem. A 3 e a 4 apanharam bugs reais que o Figma
so mostraria um de cada vez:

```bash
# 1. Sintaxe, no MESMO modo que o Figma executa (script, nao modulo)
node --check tools/figma_plugin/code.js

# 2. Padroes que o QuickJS rejeita (??, ?., => ({...}))
node tools/figma_plugin/check_quickjs.js tools/figma_plugin/code.js

# 3. Execucao no mock do runtime — apanha o top-level await, o characters
#    undefined, textos vazios e a geometria do rodape
node tools/figma_plugin/mock_runtime.js tools/figma_plugin/code.js

# 4. Geometria: renderiza o SVG e mede sobreposicoes respeitando a pintura
node tools/figma_plugin/render_svg.js tools/figma_plugin/code.js /tmp/c.svg
node tools/figma_plugin/check_overlap.js /tmp/c.svg
```

A porta 4 e' a que exige cuidado: o `render_svg.js` e' um SEGUNDO renderer,
independente do que corre no Figma. Ja divergiu duas vezes, e nesses casos a
verificacao passava enquanto o plugin desenhava outra coisa. REGRA: qualquer
correccao de geometria em `figma_layout_renderer.js` tem de ser reflectida no
`render_svg.js` na mesma leva.

### O bug mais traicoeiro: top-level await

O `node --check` passava o `code.js` e o Figma atirava
`SyntaxError: expecting ';'` — porque o Node trata o ficheiro como modulo ES
(onde `await` de topo e' valido) e o sandbox do Figma corre-o como script,
onde `await` nao e' palavra reservada. A porta 3 reproduz o modo script e
apanha-o. Por isso todo o codigo do plugin vive dentro de `async function
main()`.

## Regenerar

O `code.js` tem restrições que o Figma impõe e que um `node --check` não
vê (um texto vazio ou com `characters = undefined` atira em runtime). O
mock do runtime executa o plugin sem abrir o Figma e reproduz essas
restrições:

```bash
node tools/figma_plugin/mock_runtime.js tools/figma_plugin/code.js
```

Sai com código 3 se algum texto ficar vazio, e imprime os 5 frames criados.

## Regenerar

`code.js` e' gerado — nao se edita a mao:

```bash
python3 tools/figma_layout_generator.py --figma-plugin > tools/figma_plugin/code.js
```

A spec fica embutida no `code.js` porque o Figma Desktop nao le o disco do
gerador: o plugin tem de ser auto-contido.

## Anatomia do modo Compact

Transcrita das capturas oficiais do Nexus DJ (`nexusdjapp.com/assets/`):

1. barra de navegacao (logo, SOURCE/BROWSE/TAG LIST/PLAYLIST/SEARCH/MENU,
   pilula do hardware ligado, modos DECKS/MIXER/PADS, relogio, INFO);
2. sub-barra de estado (REMAIN com barra de progresso, VINYL 1/VINYL 2);
3. as duas big waveforms empilhadas, cada uma com o bloco de info do deck a
   esquerda (DECK n, source, key, compassos) e o playhead fixo a ~1/3;
4. coluna da direita (BEAT FX, COLOR FX, CH SELECT, FX LEVEL, BPM, TIME,
   BEAT, ZOOM, GRID);
5. faixa de efeitos: selecao de Beat FX / Color FX e o X-PAD (1/16..4) —
   superficie touch, que da ao DDJ-400 o poder que o RX3 tem nativamente;
6. linha divisoria a cheio;
7. rodape com os dois decks lado a lado.

O browse entra como overlay sobre o rodape (a zona 7), mantendo as big
waveforms visiveis.

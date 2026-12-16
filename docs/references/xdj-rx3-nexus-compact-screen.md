# Referência: XDJ-RX3 + Nexus — tela enxuta para djdeck com DDJ-400

> **Lido a:** 2026-12-16.
> **Porque existe este documento:** o utilizador apontou o **XDJ-RX3** como
> referência visual/arquitetural principal, com o **Nexus DJ** como prova de
> que a linguagem do RX3 pode virar software enxuto para DDJ. A direção pedida
> é: **RX3 → Nexus → djdeck com DDJ-400**.
> **Não é aprovação de implementação.** Este documento regista o que é facto,
> o que é inferência de design e o que continua por decidir.

---

## 1. Direção escolhida

A referência deixa de ser "XDJ genérica" ou "XDJ-XZ" e passa a ser o
**XDJ-RX3**, que tem a tela como a grande superfície de interação. O Nexus DJ é
usado como referência de produto enxuto: ele se apresenta com suporte a
DDJ-400 e com interface "inspirada em XDJ"[8]. O DDJ-400 entra como
**superfície física de controle** e fonte de restrições; a tela do djdeck é
onde a experiência XDJ é reconstruída.

---

### 1.1 Páginas e línguas do Nexus (levantamento independente)

O Nexus DJ App tem três páginas públicas equivalentes — `/` (pt), `/en/` e
`/es/` — e um seletor PT/EN/ES. Os três idiomas usam a mesma promessa
"Sua/Your/Tu DDJ. Agora/Now/Ahora es una XDJ" e a mesma expressão "interface
inspirada em XDJ". O site declara produto independente, não oficial da
Pioneer DJ, e ainda sem venda aberta.

**Fato verificável:** em nenhum dos três idiomas o nome "XDJ-RX3" aparece.
A home fala em XDJ genérico [8]. Portanto, a escolha do RX3 como
referência principal é uma **decisão de projeto do utilizador**, corroborada
pela semelhança de recursos — não uma declaração de que o Nexus copiou o RX3.

### 1.2 Galeria de telas do Nexus

A home tem uma galeria por abas com 8 telas: Biblioteca, Playlists, Faixas,
Decks, Browse, Controladora, Efeitos e Mixagem. As imagens são WebP
1600×1000 (a de mixagem, 1920×1200), o que sugere alvo de tela grande /
tablet em paisagem. Todas as capturas públicas foram feitas com a
**DDJ-FLX4**, não com a DDJ-400.

---

## 2. Cadeia de referência e status

| Elo | Papel | Status |
|---|---|---|
| **XDJ-RX3** | referência oficial de telas, browse, decks, FX e settings | facto do manual oficial[11] |
| **Nexus DJ** | referência de app enxuto para DDJ, incluindo DDJ-400 | facto da home: "Interface inspirada em XDJ", suporte a DDJ-400[8]; não é produto oficial Pioneer[8] |
| **DDJ-400** | controlador alvo | facto: manual, hardware diagram e suporte a MIDI[1][2][4] |
| **djdeck atual** | base de código que vai receber eventualmente um modo enxuto | facto lido em `Source/` |

**Ressalva importante:** a home do Nexus diz "inspirada em XDJ", não
"inspirada especificamente no XDJ-RX3"[8]. A asserção de que o Nexus copiou
diretamente o RX3 é **direção dada pelo utilizador**, não facto verificado
neste levantamento. O que se pode afirmar é que RX3 e Nexus pertencem à mesma
família de linguagem visual e de fluxo.

---

## 3. O que o RX3 define como referência

### 3.1 Barra/menu alto: fonte, browse, tag, playlist, busca

O manual do RX3 descreve a tela inicial por contextos: `[SOURCE]`,
`[BROWSE]`, `[TAG LIST]`, `[PLAYLIST]` e `[SEARCH]` abrem a tela de
navegação/browse[11]. A ordem mental é: **escolher origem → escolher lista →
escolher faixa → carregar no deck**.

Uma reconstrução pública do RX3 em tela cheia deixa isso especialmente claro:
a barra superior oferece `BACK`, `SOURCE`, `BROWSE`, `TAG LIST`, `PLAYLIST`,
`SEARCH`, menu e atalho, com relógio/restante à esquerda e `INFO` à
direita[12][13]. Essa é uma evidência de implementação/adaptação, não do
manual oficial.

### 3.2 Browse é lista curta, não biblioteca pesada

O manual descreve a tela de browse com categoria, dispositivo, nível acima,
lista de faixas com prévia de waveform e artwork, contagem/restante, Master
Rec e `INFO` para detalhes[11]. O foco é selecionar rápido e carregar; não é
gestão profunda de biblioteca durante a performance.

### 3.3 Decks leem estado essencial

A captura do projeto de tela cheia do RX3 mostra os dois decks com `DECK1`,
`DECK2`, origem, título, estado tipo `SINGLE`, `QUANTIZE`, timer, `BEAT FX`,
`MASTER`, BPM master e navegação de faixa[12]. Ou seja: o deck de tela grande
prioriza **o que o DJ precisa decidir agora**, não todos os parâmetros.

### 3.4 FX ficam disponíveis, mas não dominam a tela

O RX3 expõe Beat FX e Sound Color FX na sua interface e em painéis[11][12].
Para uma tela enxuta, isso deve ser secundário: painel/bank enxuto, não uma
parede de efeitos.

---

## 4. O que o Nexus confirma e o que limita

### 4.1 Confirma o caminho

A home do Nexus declara, e a sua própria captura de mixagem mostra dois
decks, waveform em destaque e FX ativos na descrição pública da imagem[9].

- suporte a **DDJ-FLX4, DDJ-400 e DDJ-FLX2**[8];
- "Visual e fluxo de XDJ", waveforms em destaque, decks lado a lado e leitura
  rápida de BPM/tom[8];
- navegação por playlist, artista, álbum, gênero, tom, BPM, cor, histórico,
  pastas, Tag List e busca[8];
- duas waveforms em 3 bandas, zoom de 8 a 32 s, contagem de compassos e BPM
  master sempre visíveis[8];
- biblioteca vinda de pendrive rekordbox, com playlists, beat grid e hot cues,
  além de MP3/WAV/FLAC/M4A locais[8].

Isso sustenta a direção: uma tela com **dois decks, waveform dominante,
browse no estilo XDJ e leitura imediata de BPM/tom**.

### 4.2 Limita e diferenças de produto

O Nexus é um app Android, não oficial da Pioneer, e ainda depende de lista de
espera na home consultada[8]. Portanto, ele não deve ser tratado como
especificação normativa; ele é **evidência de mercado e de intenção de
produto**.

O Nexus também foi apresentado com DDJ-FLX4, FLX2 e 400[8]; recursos de
4 canais/Quad/Split aparecem na home em relação à FLX4[8]. Isso **não**
significa que o DDJ-400 tenha a mesma arquitetura de áudio. Para o djdeck, a
referência de entrada/saída tem de continuar a ser o manual e o hardware
diagram do DDJ-400[1][4].

---

## 5. Regras de tela enxuta para o djdeck/DDJ-400

Estas são **inferências de design derivadas das referências**, não factos dos
manuais.

1. **Barra superior permanente e curta**
   - `SOURCE`, `BROWSE`, `TAG LIST`, `PLAYLIST`, `SEARCH`, `INFO`.
   - Estado global à vista: BPM master, contagem/compasso, restante, origem e
     gravação ativa.
   - Sem submenus profundos durante a performance.

2. **Waveform e deck antes de biblioteca**
   - Duas waveforms devem mandar na hierarquia visual.
   - A lista de faixas entra como overlay/browse, não como painel fixo
     ocupando metade da janela.
   - BPM, tom, título, estado de sync, master e quantize precisam estar
     legíveis sem entrar em menu.

3. **Interação pensada para DDJ-400 físico**
   - O DDJ-400 é o controle: browse/load, jog, pads, trim/EQ/filter, faders,
     cue/pfl, crossfader.
   - A tela do djdeck deve funcionar como **estado + destino**, sem exigir
     toque fino no meio da mixagem.
   - Toda metáfora de toque do RX3/Nexus precisa de equivalente em controle
     físico ou mouse/teclado; não pode depender de touchscreen no DDJ-400.

4. **Minimalismo operativo, não estético**
   - Esconder o que não decide ação agora.
   - Não esconder o que o DJ precisa sob stress: faixa carregada, BPM
     efetivo, tom, sync/master, tempo restante, origem e alerta de áudio.

5. **Biblioteca continua sendo dados, não tela**
   - Playlists, beat grid, hot cues e metadados vêm do modelo persistido.
   - O modo enxuto muda a **apresentação e o fluxo**, não a semântica dos
     dados da faixa.

---

## 6. Estado atual do djdeck vs. alvo enxuto

| Item | djdeck hoje | Leitura |
|---|---|---|
| Estrutura raiz | `MainComponent` cria `bigWaveforms`, `mixer`, `deck1`, `deck2`, `library` em `Source/MainComponent.cpp:27-72` | base reutilizável |
| Tela raiz | `setSize(djdeck::layout::screenWidth, djdeck::layout::screenHeight)` em `Source/MainComponent.cpp:385` | hoje existe um canvas fixo |
| Layout | `resized()` posiciona waveforms, decks, mixer e biblioteca por coordenadas do Figma em `Source/MainComponent.cpp:863-904` | layout fixo, sem modo alternativo |
| Biblioteca | documentada com `434 px`, cerca de `53%` da tela em `docs/DOCUMENTACAO_LAYOUT_UI.md:216-220` | precisa deixar de dominar a tela no modo enxuto |
| Header global | `GlobalHeaderComponent` existe em `Source/GlobalHeaderComponent.h:7-40`, mas não foi encontrado instanciado em `MainComponent` | peça potencial, hoje não aplicada na raiz |
| Browse no estilo XDJ | árvore/biblioteca e playlists existem, mas não foi encontrada uma barra `SOURCE/BROWSE/TAG LIST/PLAYLIST/SEARCH/INFO` equivalente | lacuna de UX |
| Waveform 3 bandas / compassos | documentação atual trata principalmente waveform em camadas/min-max; não foi confirmado contador de compasso nem zoom 8–32 s no produto atual | lacuna a medir antes de prometer |
| Touch dependencies | componentes têm interação por mouse/teclado; nenhuma dependência de touchscreen deve ser introduzida para o modo DDJ-400 | restrição de desenho |

---

## 7. Fora de escopo nesta leitura

- Não copiar telas de gestão de USB/source do RX3 como produto final.
- Não assumir recursos de áudio do DDJ-FLX4 para o DDJ-400.
- Não transformar o Nexus em especificação: ele é produto comercial externo,
  Android, não oficial e com escopo próprio[8].
- Não reescrever a biblioteca do djdeck apenas para caber numa tela menor.

---

## 8. Comparação RX3 vs Nexus (sem confundir as classes)

| Aspecto | RX3 oficial | Nexus observado | Leitura para o djdeck |
|---|---|---|---|
| Natureza | hardware all-in-one com tela de 10,1" [15][11] | app Android companheiro de DDJ [8] | o RX3 dá o **alvo visual**; o Nexus dá o **caminho de software** |
| Menção ao RX3 | — | **zero menções** a RX3 em pt/en/es [8] | a ponte RX3→Nexus é inferência, não facto |
| Browse | 12 faixas, categorias configuráveis, Tag List, History, Touch Preview [11] | 12 linhas, Playlist/Track/Artist/Album/Genre/Key/BPM/Rating/Color/History/Folder, Tag List, busca [8] | família e densidade alinham; Touch Preview/Playlist Bank não comprovados |
| Waveform | 3Band, zoom, contagem de compassos, key, BPM [11] | 3 bandas, zoom 8–32 s, compassos, BPM master [8] | correspondência alta |
| FX | 14 Beat FX, 6 Sound Color FX, Beat FX Bank, X-Pad [11] | 13 nomes publicados, X-Pad 1/16–4, FX LEVEL [8] | família corresponde; contagem exacta não confirmada |
| Controlador | é o próprio hardware | FLX4 nas capturas; 400/FLX2 só anunciados [8] | o DDJ-400 precisa de prova própria de mapeamento |
| Áudio | mixer com booth/aux, 3 USB | 4 canais, Quad/Split/Stereo demonstrados no FLX4 [8] | **não assumir 4 canais no DDJ-400** |

---

## 9. Decisão aberta

A decisão que impede desenhar implementação é:

> **Como o modo enxuto deve conviver com o layout atual do djdeck?**

Opções a avaliar:

1. **Modo alternado `XDJ COMPACT`: preserva o layout atual e entra por um
   comando/atalho.**
   - Menor risco para o que já funciona.
   - Custo: dois modos de layout para manter.

2. **Perfil `DDJ-400` como layout principal, com o layout completo atrás de
   um atalho.**
   - Mais alinhado à frase "agora é XDJ".
   - Custo: mexe na organização da janela inteira.

3. **Overlay de browse sobre os decks, sem tocar no layout raiz.**
   - Menor invasão.
   - Risco: não entrega a barra superior permanente nem a hierarquia enxuta
     completa.

**Recomendação do levantamento:** a opção 1. Ela preserva o trabalho já
verificado em v0.9.0 (biblioteca com CRUD, grade, sync e fase) e deixa o modo
enxuto crescer atrás de um limite claro, que é o que a própria cadência de
releases do djdeck exige.

---

## Sources

[1]: https://downloads.support.alphatheta.com/manuals/dj-controllers/DDJ-400/DDJ-400_DRI1551B_manual.pdf — DDJ-400 Operating Instructions
[2]: https://downloads.support.alphatheta.com/software_info/dj-controllers/DDJ-400/DDJ-400_MIDI_Message_List_E1.pdf — DDJ-400 MIDI Message List
[4]: https://downloads.support.alphatheta.com/software_info/dj-controllers/DDJ-400/DDJ-400_HardwareDiagram_rekordboxdj_E1.pdf — DDJ-400 Hardware Diagram
[8]: https://nexusdjapp.com — Nexus DJ App homepage
[9]: https://nexusdjapp.com/assets/08-mix.webp — Nexus DJ App, captura de tela de mixagem descrita pela home
[11]: https://downloads.support.alphatheta.com/manuals/all-in-one-dj-systems/XDJ-RX3/XDJ-RX3_DRI1702C_manual.pdf — XDJ-RX3 Instruction Manual
[12]: https://github.com/wilfredilagan/full-touch-ui-xdj-rx3 — Full Touch UI for XDJ-RX3 README
[13]: https://raw.githubusercontent.com/wilfredilagan/full-touch-ui-xdj-rx3/main/docs/images/top-bar.png — RX3 top bar image
[15]: https://www.pioneerdj.com/en/product/all-in-one-dj-systems/xdj-rx3/ — Pioneer DJ XDJ-RX3 product page
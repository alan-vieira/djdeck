# Referência: TubeDJ — Beatgrid Fixer

> **Fonte:** <https://tubedj.com.br/beatgrid> — página do produto, lida a
> 2026-12-06 (pt-BR; ver [1] para o conteúdo integral).
> **Porque existe este documento:** a spec v0.8.0
> (`docs/superpowers/specs/2026-12-05-track-editor-beatsync-design.md`) corrige a
> grade em **espaço de dados** — o áudio não muda. O Beatgrid Fixer corrige o
> **ficheiro**: é produto diferente com o mesmo objectivo. Esta nota regista o que
> a página afirma, o que ela *não* diz, e as quatro decisões que isso coloca ao
> djdeck.

---

## 1. O que o produto é

Um serviço web que recebe a faixa e devolve **um ficheiro novo cujo BPM fica fixo
do primeiro ao último compasso** — "mede cada batida e ajusta o áudio"[1]. A
proposta de valor é explicitamente para gravações ao vivo, remasterizações e
faixas de BPM variável, que "andam no tempo" e desalinham a grade[1]. Compatibilidade
declarada: Rekordbox, Serato DJ, VirtualDJ, Traktor[1].

Isto é a diferença estrutural: **o Rekordbox e o Serato corrigem a grade da base de
dados deles; o TubeDJ corrige o áudio.** O ficheiro que sai do serviço já não
desalinha em software nenhum.

## 2. Os dois modos de correção

| Modo | O que a página afirma | Leitura técnica | Consequência |
|---|---|---|---|
| **Fatias** | "Preserva o tom original. Os trechos são emendados com transições curtas e suavizadas."[1] | corte nas batidas detectadas + re-time dos segmentos + *crossfade* curto nos emendas | tom mantido por construção; emendas audíveis são o risco — minimizadas por caírem sobre a batida |
| **Suave** | "Correção contínua, sem emendas, com leve alteração de tonalidade (poucos cents)."[1] | *time-warp* contínuo (tipo WSOLA/phase-vocoder) com taxa variável ao longo da faixa | sem saltos; o preço é o tom deslocar ligeiramente |

As leituras técnicas da terceira coluna são **inferências a partir da descrição de
marketing** — a página não nomeia algoritmo, nem taxa de *crossfade*, nem o motor
de *stretch* [unverified].

## 3. Fluxo e regras de negócio

**Fluxo em três passos**[1]:

1. **Envie** — até 5 faixas por vez; "a análise é grátis e mostra BPM, tonalidade
   e **quanto a batida oscila**";
2. **Corrija** — escolha o modo e o BPM final; "o uso só é descontado quando o
   resultado passa na conferência de qualidade";
3. **Baixe e mixe** — faixa corrigida disponível por download 7 dias (24 h na faixa
   grátis da semana).

**Regras declaradas**[1]:

- limite de 12 minutos e 95 MB por faixa;
- faixa sem batida claramente identificável é **recusada, sem cobrança**;
- faixa que já está alinhada **não é cobrada**;
- ficheiro original excluído em até 1 hora;
- correcções grátis por semana: **1** no Membro, **5** no Premium, **10** no
  Master + Academy; todo utilizador registado tem **1 faixa grátis por semana**.

Três coisas a notar nas regras, porque são decisões de produto e não limitações
técnicas:

1. **análise grátis, cobrança só no sucesso** — o utilizador paga pelo resultado
   aceitável, nunca pela tentativa. O corolário está escrito: faixa já alinhada e
   faixa sem batida não cobram;
2. **retenção curta** (7 dias / 24 h; original apagado em 1 h) — a página trata o
   produto como *serviço de conversão*, não como biblioteca;
3. **o "quanto a batida oscila" é saída de primeira classe** — medir a oscilação
   é o que permite decidir correcção, cobrar e recusar.

O resto do chrome do site (planos, DJCoins, PIX, cartão virtual) é contexto
comercial e não entra nesta nota.

## 4. O que isto significa para o djdeck

### 4.1 A árvore de decisão que o TubeDJ expõe

| Eixo | TubeDJ | djdeck hoje | Leitura |
|---|---|---|---|
| O que se corrige | o **áudio** (ficheiro novo) | a **grade** (dados: `beatTimesMs` + `bpm` + `gridOffsetMs`) | decisão tomada; o djdeck corrige o modelo, não o som |
| Métrica de desalinhamento | oscilação da batida | não existe — há `bpmConfidence` da análise e o desvio sistemático do snap | **lacuna real e barata** (§4.2) |
| Persistência do resultado | ficheiro exportado | `beat_grids` (DJBG v1, byte reservado em 7) + SQLite | nenhuma escrita de áudio existe no produto |
| Motor de tempo | servidor | Signalsmith Stretch 1.4.0 já compilado no alvo (`CMakeLists.txt` L190-205), **preservador de tom** | o motor do modo "Suave" já está dentro de casa |
| Edição de amplitude | — | envelope nível 1024 (23,2 ms/ponto) | o snap corrige o sistemático, não o milímetro (ROADMAP) |

### 4.2 A cópia barata: a métrica de oscilação

A análise já guarda a lista de batidas (`AnalysisResult::beatGrid`) e corre com uma
só decodificação (`Source/TrackAnalysisPipeline.h`). A oscilação da batida é
derivada directamente dessa lista — período entre batidas consecutivas, e a sua
dispersão (desvio-mediano dos períodos locais; BPM no início vs. no fim). Não há
modelo novo para treinar, não há DSP novo para escrever, e o valor resume-se a um
campo em `AnalysisResult` + coluna em SQLite + escrita em DJBG v2.

O que compra, em três coisas concretas:

- o editor passa a distinguir "grade mal detectada" de "faixa que anda no tempo" —
  hoje o sintoma é o mesmo (a Linear desalinha no fim da faixa);
- fundamenta a escolha Linear/Dynamic com um número em vez de tentativa;
- alimenta um *veredicto* tipo TubeDJ — "esta faixa não precisa de correcção" —
  que é a regra de negócio traduzida para software local.

### 4.3 A cópia cara: reescrever o áudio

Se o djdeck quiser o produto do TubeDJ (saída em ficheiro), falta-lhe o caminho
inteiro de escrita: hoje o `AudioFormatManager` só alimenta *readers*
(`Source/DeckPlayer.h` L18 — `ReaderSource` → `transportSource`), e os únicos
`createWriterFor` do repositório estão em `tests/`, a servir de fixador
sintético. Seria preciso: render *offline* em bloco (nunca PCM integral em
memória — política que o pipeline já segue), escrita WAV/FLAC, e um job com
cancelamento como o do `AnalysisService`. Nada disso é impossível; é projecto
novo, e não está no âmbito da v0.8.0.

Os dois modos do TubeDJ, caso se façam, têm custos assimétricos no djdeck:

- **Fatias** — corta nas `beatTimesMs` que já existem, re-tima, faz *crossfade*
  curto. Tom intacto. É o modo alinhado com o modelo do djdeck (a grade *é* a
  lista de batidas).
- **Suave** — *stretch* contínuo. O Signalsmith do djdeck preserva o tom, portanto
  o djdeck faria o modo "Suave" **sem** os "poucos cents" que a página assume como
  custo [1] — mas com o custo que o wrapper documentado carrega: a latência e o
  pré-roll do motor dependem da taxa (`Source/TimeStretchAudioSource.h`), o que em
  *offline* é irrelevante e em tempo real não é.

### 4.4 O que não se copia

- **Limites de 12 min/95 MB, quotas semanais, retenção, apagamento** — são
  restrições de serviço hospedado, não de aplicação local [1]. O único princípio a
  aproveitar é o "não cobrar o que não presta", que no djdeck é: **não escrever
  áudio nem tocar na grade quando a medição diz que não há o que corrigir** —
  mesma família da política de recusa sem cobrança e do `bpmConfidence` já
  persistido.
- **A promessa de compatibilidade** ("Rekordbox, Serato DJ, VirtualDJ, Traktor"[1])
  funciona para o TubeDJ porque o resultado é um ficheiro de áudio normal. Um
  djdeck que exportasse áudio corrigido teria o mesmo efeito; um djdeck que
  exportasse *grade* ficaria preso ao formato próprio (DJBG/SQLite) — e a
  interoperabilidade com Rekordbox já está fora do âmbito da v0.8.0 (spec §3).

## 5. O que a página não diz

- o algoritmo de cada modo (nomes de *stretch*, comprimento do *crossfade*,
  tratamento de mudanças de compasso/métrica) [unverified];
- o formato de saída e se o ficheiro corrigido grava tags (BPM/key) — decisivo
  para quem depois abre noutro software;
- o que exatamente é a "conferência de qualidade" que libera a cobrança;
- preço, amostras *antes/depois*, e limite de uso por plano além das quotas
  semanais.

Isto fica como lista de perguntas a fazer à página (ou ao suporte) antes de tratar
o produto como referência de implementação.

---

## Sources

[1]: https://tubedj.com.br/beatgrid — "BeatGrid Fixer · TubeDJ" (página do produto, pt-BR)
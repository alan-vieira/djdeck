# Task 9b — Alinhar waveform, VU e áudio no mesmo instante

## Resumo

Task 9b completa e verificada. O requisito do usuário — *as duas waveforms, o VU e o áudio audível acompanhando no mesmo instante* — é satisfeito por **uma única fonte de tempo** (`DeckPlayer::getAudiblePositionInSeconds()`) e **um único timer** no `MainComponent`, que lê essa posição uma vez e a distribui para big waveform, mini waveform, jog e header.

## Achado principal: o lead do brief estava errado por ~82×

O brief e o plano de Key Lock afirmavam um lead de **11,178 ms a 1,00×** e **13,032 ms a 1,16×**, "medido na cadeia real". Uma medição determinística nova, com verdade de campo absoluta e independente de modelo, **refuta esse número**: o lead real do motor é **~0,136 ms (6 amostras de arquivo)**.

### Harness

- WAV mono com um único impulso em tempo de arquivo conhecido `T = 0,5 s`.
- Cadeia real do app: `DeckPlayer::prepareToPlay()` → `loadURL()` → `start()` → `getNextAudioBlock()` direto, **sem dispositivo de áudio**.
- Verdade de campo: o índice global `n` da amostra de saída onde o impulso aparece implica `t_arquivo = n * velocidade / taxaDoDispositivo`. Isso **não usa** `getTransportLeadSeconds()` nem a posição do player.
- Resultado: `t_arquivo` medido = `0,500000 s` (1,00×), `0,500010 s` (1,16×), `0,500009 s` (0,86×). Desvio ≤ 0,01 ms — o mapeamento saída→arquivo está confirmado.

### Tabela medida (5 combinações)

| velocidade | bloco | arquivo | lead medido | samples de arquivo | modelo | erro |
|---|---|---|---|---|---|---|
| 1,00× | 512 | 44100 | 0,1361 ms | 6,000 | 0,1361 ms | −0,0000 ms |
| 1,16× | 512 | 44100 | 0,1370 ms | 6,040 | 0,1361 ms | +0,0009 ms |
| 0,86× | 512 | 44100 | 0,1061 ms | 4,680 | 0,1361 ms | −0,0299 ms |
| 1,00× | 1024 | 44100 | 0,1361 ms | 6,000 | 0,1361 ms | −0,0000 ms |
| 1,00× | 512 | 48000 | 0,1134 ms | 5,442 | 0,1305 ms | −0,0171 ms |

## Modelo ancorado nos parâmetros reais

Verificado no vendor tree do JUCE 9.0.5:

```cpp
// juce_ResamplingAudioSource.cpp:109
const int sampsNeeded = roundToInt (info.numSamples * localRatio) + 3;
```

A folga de `+3` é **absoluta**, não proporcional ao bloco. A cadeia do djdeck tem **dois estágios de resampling**:

1. o resampler **interno** do `AudioTransportSource` (criado porque `setSource()` recebe `sourceSampleRateToCorrectFor = fileRate`) — folga de 3 amostras de **arquivo**;
2. o resampler de **pitch** (`resampleSource`, ratio = velocidade) — folga de 3 amostras de **dispositivo**.

Logo, em segundos de arquivo:

```
lead = 3 / taxaDoDispositivo + 3 / taxaDoArquivo
```

O **block size dimensiona a capacidade** do buffer (`roundToInt(samplesPerBlockExpected * ratio) + 32`), **não o lookahead** — por isso o lead medido é idêntico com blocos 512 e 1024. Isso refuta a hipótese anterior de que o lead escalava com o block size.

**Nota:** este é o lead do **motor** (até a saída do `getNextAudioBlock`). A latência do **dispositivo** de áudio (buffer da placa de som) é um termo separado, não incluído. O JUCE 9 expõe `AudioIODevice::getOutputLatencyInSamples()`, mas o app não o consome — fora do escopo desta task (brief, Regra 3: "compensar o lead, não a latência inteira").

## Consequência para o desalinhamento de 11–44 ms

Se o lead do motor é 0,136 ms, o desalinhamento de 11,2–44,2 ms do brief é dominado pelo **jitter do timer de 30 fps (0–33 ms)**, não pelo lead. A unificação dos timers (Step 2) é que endereça a parte grande; a compensação do lead é uma correção fina, mas correta e agora ancorada em medição.

## O que mudou

### `Source/DeckPlayer.{h,cpp}`
- `getAudiblePositionInSeconds()`, `getAudiblePositionRelative()`, `setAudiblePosition()`.
- `getEngineLatencySeconds()` e `getTransportLeadSeconds()` virtuais (seam para injeção de latência nos testes).
- `getSourceSampleRate()`, `getBlockSize()`.
- Modelo do lead corrigido para `3/taxaDoDispositivo + 3/taxaDoArquivo`, documentado com a tabela medida.
- Logs de diagnóstico por chamada removidos.

### Timer único
- `MainComponent` herda `juce::Timer`, `startTimer(33)` no construtor, `stopTimer()` no destructor (antes dos filhos morrerem).
- `DeckComponent` e `BigWaveformsComponent` **não** herdam mais `juce::Timer`; recebem a posição já lida via `applyPlayheadPosition()` e `setDeckPosition()`.
- O timer do `VUMeterComponent` permanece (aplica decay; brief, Regra 2 proíbe mexer no caminho do VU).

### Hot cues
- Armar: `getAudiblePositionInSeconds()` (antes: read head — marcador gravado à direita do ponto clicado).
- Saltar: `setAudiblePosition()` (antes: `setPosition()` — cue tocava antes do marcador).
- Scratch e beat jump **não** foram alterados: são relativos, e `setPosition(readHead + delta)` já resulta em `audível + delta` (ruling F9b-6).

### Testes
`tests/test_deck_sync.cpp` (novo, 10 casos / 71 asserções):
1. latência injetada via subclasse — `audível = read head − latência`, com arquivo carregado e posição ≠ 0;
2. controle negativo da latência injetada;
3. coerência relativo vs segundos (1 amostra) — `DeckPlayer`;
4. **coerência das DUAS waveforms nos componentes** (1 amostra) — `BigWaveformComponent` vs `MiniWaveformComponent`, com controle negativo de 3 amostras;
5. VU sobe no mesmo instante em que a posição audível aponta o impulso;
6. estabilidade a 1,16× e 0,86×;
7. tabela medida do lead (5 combinações, todas as linhas impressas antes dos gates);
8. lead **não** depende do block size (substitui o gate antigo que exigia o contrário);
9. `getSourceSampleRate()` devolve a taxa do arquivo;
10. `setAudiblePosition()` compensa o lead do seek.

### Build
- `tests/test_deck_sync.cpp`, `Source/BigWaveformComponent.cpp`, `Source/MiniWaveformComponent.cpp` adicionados ao target `djdeck_tests` (nunca substituindo fontes existentes).
- `djdeck_tests` agora depende de `djdeck_layout_codegen` (os componentes incluem `LayoutConfig.hpp`).
- Getter `MiniWaveformComponent::getPositionRelative()` adicionado para o teste 2b.

## Tolerâncias

- **waveform vs waveform:** 1 amostra (as duas derivam do mesmo valor).
- **VU vs waveform:** 2 amostras no gate determinístico, porque a verdade de campo é ancorada na última amostra do bloco e a folga de `+3` do JUCE pode oscilar entre 3 e 4 amostras conforme o acumulado fracionário de `subSampleOffset`. O ruling do controller permitia até 1 bloco (o VU tem granularidade de bloco); o gate entregue é **mais estrito** que o mínimo exigido.

## Verificação

- Debug `djdeck_tests`: exit 0.
- Debug `djdeck` (app): exit 0 — targets compilados **separadamente**.
- Suite completa: **142 casos / 136 passed / 6 skipped / 129921 asserções / result=0**.
- `[DeckSync]`: **10 casos / 71 asserções**, todos verdes.
- `git diff --check`: limpo.

## Pendente (fora do escopo determinístico)

**Medição de campo (Step 5 do brief):** gravar a tela com a faixa tocando e comparar o instante do kick no áudio com o instante em que ele aparece na waveform do deck, alvo < 20 ms. Essa verificação requer dispositivo de áudio real e captura de vídeo — o harness determinístico cobre a parte mensurável (impulso em tempo conhecido + VU + posição audível dentro de 2 amostras), mas a conferência visual com áudio ao vivo permanece manual. O binário Debug foi compilado em `Builds/djdeck_artefacts/Debug/djdeck.exe` para essa verificação.

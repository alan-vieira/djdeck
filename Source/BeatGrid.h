#pragma once

//==============================================================================
// Modelo canonico de grade de batidas (beat grid) do djdeck.
// Este e o modelo unico de grade: detectada, revisao ativa do usuario e
// fallback DSP compartilham a mesma estrutura. Nao depende de nenhum
// cabeçalho de UI — o tipo BeatMarker vive aqui e e consumido pelos
// componentes de waveform (BigWaveformComponent, MiniWaveformComponent).

#include <juce_core/juce_core.h>

enum class BeatGridMode { linear, dynamic };
enum class BeatGridSource { detected, userEdited, fallbackDsp };

// Um marcador de beat, em segundos a partir do inicio do arquivo.
struct BeatMarker
{
    double timeSeconds = 0.0;
    bool isDownbeat = false;
};

// Grade completa de beats/downbeats de uma faixa, em milissegundos.
// `beatTimesMs` e estritamente crescente e nao negativa quando a grade e valida.
struct BeatGrid
{
    BeatGridMode mode = BeatGridMode::linear;
    BeatGridSource source = BeatGridSource::detected;
    double bpm = 0.0;
    double confidence = 0.0;
    juce::int64 firstDownbeatMs = 0;
    juce::int64 gridOffsetMs = 0;
    int downbeatShiftBeats = 0;
    juce::Array<juce::int64> beatTimesMs;
    juce::Array<bool> downbeatFlags;

    // Converte a grade para marcadores em segundos (consumido pelas waveforms).
    juce::Array<BeatMarker> toMarkers() const;

    // true quando o contrato de dominio eh satisfeito:
    // BPM finito > 0, confianca em [0,1], lista de beats nao vazia,
    // contagem de flags igual a de beats, tempos nao-negativos e estritamente crescentes.
    bool isValid() const;
};

// Alinha a grade ao envelope do áudio, por DESLOCAMENTO GLOBAL.
//
// A fase não se mede pelo 0 do ficheiro: mede-se pelo primeiro pico da grade.
// E o primeiro pico detectado pelo modelo raramente coincide com o ataque
// real — medido em 17 faixas reais da biblioteca, as batidas da grade estão
// cerca de 12 ms ANTES dos picos do envelope (mediana −12,4 ms).
//
// `alignToPeak` escolhe o que se persegue: o MÁXIMO do envelope (o pico) ou a
// SUBA (o ataque). O deslocamento é a MEDIANA das diferenças — robusta a
// batidas erradas uma a uma — e a grade inteira desloca (a estrutura não
// muda). `searchWindowMs` limita a busca.
//
// O envelope de nível 1024 tem 23,2 ms por ponto (1024 samples a 44,1 kHz):
// este snap alinha o desvio SISTEMÁTICO, mas não dá para milissegundos —
// para isso é preciso um envelope mais fino ou o ajuste manual.
//
// Sem envelope, sem grade ou sem diferenças: não mexe em nada.
// O envelope e' um ponteiro e uma contagem (e nao um `juce::AudioBuffer`)
// para a grade nao arrastar o modulo de audio: e' uma funcao pura sobre um
// array de floats.
void snapGridToEnvelope (BeatGrid& grid,
                         const float* envelope, int numEnvelopeSamples,
                         double secondsPerEnvelopeSample,
                         bool alignToPeak,
                         juce::int64 searchWindowMs = 60);

//==============================================================================
// A fase de um deck dentro da SUA grade (D3 da spec v0.8.0).
//
// Medir a fase pelo período NOMINAL (60/BPM) assume que o período é constante
// em toda a faixa. Medir pelos MARCADORES — o beat anterior e o seguinte à
// posição — dá o período LOCAL daquele ponto, que é o que a batida realmente
// ocupa. É a mesma razão pela qual o BPM é derivado dos timestamps e não do
// centro de uma bin.
//==============================================================================
struct BeatPhase
{
    // false quando a grade é inválida ou a posição está antes do primeiro beat.
    bool   valid = false;
    // Posição dentro do beat: 0 = no beat, 0,5 = meio beat depois.
    double fraction = 0.0;
    // Duração (segundos) do beat que contém a posição.
    double periodSeconds = 0.0;
};

// A fase de `positionSeconds` dentro de `grid`. Sem grade válida, ou com a
// posição antes do primeiro beat, devolve `valid == false` — o chamador trata
// isso como "sem beat sync possível" (spec: D2, sem grades é TEMPO-ONLY).
BeatPhase beatPhaseAt (const BeatGrid& grid, double positionSeconds);

//==============================================================================
// A BATIDA MAIS PRÓXIMA — o alvo do seek de fase.
//
// O rekordbox arredonda a posição para a batida mais próxima (e não para a
// anterior) e dá a volta quando o deslocamento passa de meia batida, de modo
// que o salto nunca excede meia batida. É o que `SlavePlayerFunctions::
// 0x184a850` faz antes do seek (passos 2 a 4 do §12.2 do relatório RE).
//
// Escolher a mais próxima — e não a anterior — é o que garante a invariante:
// o salto nunca passa de meia batida, e portanto nunca telemove o deck.
struct NearestBeat
{
    // false sem grade válida, ou com a posição antes do primeiro beat.
    bool   valid = false;
    // A posição da batida mais próxima, em segundos de ficheiro.
    double targetSeconds = 0.0;
    // O deslocamento até ela, em BATIDAS (negativo = para trás).
    double deltaBeats = 0.0;
    // A duração do beat que contém a posição.
    double periodSeconds = 0.0;
};

NearestBeat nearestBeatTo (const BeatGrid& grid, double positionSeconds);

//==============================================================================
// O alvo do BEAT JUMP.
//
// O rekordbox salta de beat em beat SOBRE A GRADE
// (`FormattedBeatGrid::getSamplePosBeyondBeats`, §3 do relatório RE), nunca
// sobre o BPM nominal: numa grade dinâmica, o BPM nominal não diz onde estão
// as batidas.
//
// O salto é medido a partir da BATIDA em que o playhead está, e cai numa
// posição da grade: um salto inteiro cai num marcador de batida, um meio
// cai no meio de dois marcadores.
//
// Sem grade válida, ou com o alvo fora dela, o resultado é inválido — o
// chamador decide o que fazer nesse caso.
struct BeatJumpTarget
{
    bool   valid = false;
    // Onde saltar, em segundos de ficheiro.
    double targetSeconds = 0.0;
    // Quantas batidas se andou, medido (pode não ser inteiro: o ponto de
    // partida pode estar a meio de um beat).
    double deltaBeats = 0.0;
    // O período local do beat onde se estava.
    double periodSeconds = 0.0;
};

BeatJumpTarget jumpTarget (const BeatGrid& grid,
                           double currentAudibleSeconds,
                           double beatsToAdvance);

//==============================================================================
// Codec versionado DJBG v1 — blob binario, little-endian, sem memcpy de structs
// (nao depende do layout/padding nativo do compilador).
//
// Layout do blob (todos os campos inteiros e ponto flutuante gravados
// little-endian, byte a byte):
//
//   offset  tipo        campo
//   0       char[4]     magia "DJBG"
//   4       uint16      versao do formato (= 1)
//   6       uint8       flags: bits 0..1 = modo, bits 2..4 = origem
//   7       uint8       reservado (= 0)
//   8       int64       firstDownbeatMs
//   16      double      bpm
//   24      int64       gridOffsetMs
//   32      int8        downbeatShiftBeats
//   33      float       confidence
//   37      uint32      contagem de beats (n)
//   41      int64[n]    beatTimesMs
//   ...     uint8[n]    downbeatFlags (0 ou 1)
//
// O decodificador rejeita: magia invalida, versao nao suportada, bloco
// truncado, comprimento inconsistente, estouro de inteiro e contagem
// impossivel. Em caso de falha nao sobrescreve parcialmente a saida.
juce::MemoryBlock encodeBeatGrid (const BeatGrid&);
bool decodeBeatGrid (const juce::MemoryBlock&, BeatGrid&);

//==============================================================================
// DJUCED operações de edição de grade (Task 6). Nenhuma delas muta o argumento
// `const BeatGrid& detected` de makeLinearGrid/makeDynamicGrid.
BeatGrid makeLinearGrid (const BeatGrid& detected, double bpm);
BeatGrid makeDynamicGrid (const BeatGrid& detected);
void nudgeGrid (BeatGrid& grid, juce::int64 deltaMs);
void shiftDownbeat (BeatGrid& grid, int beats);
void setDownbeat (BeatGrid& grid, juce::int64 beatTimeMs);
void doubleBpm (BeatGrid& grid);
void halfBpm (BeatGrid& grid);

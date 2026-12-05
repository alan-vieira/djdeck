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

// O instante (em segundos) do PRIMEIRO PICO da grade — a âncora da fase.
//
// A fase de um deck mede-se a partir daqui, nunca a partir do 0 do ficheiro:
// medido em 17 faixas reais da biblioteca, a âncora vai de 0,045 s a 4,5 s
// (só 1 das 17 a tem em 0). Alinhar pelas posições cruas erra, portanto, pela
// diferença das âncoras — até 4,5 s.
//
// Sem downbeat, usa o primeiro beat. Sem grade válida: -1 (desconhecido).
double beatGridAnchorSeconds (const BeatGrid&);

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

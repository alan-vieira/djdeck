#include "BeatGrid.h"

#include <cmath>
#include <cstring>
#include <limits>

#include <juce_core/juce_core.h>

namespace
{
//==============================================================================
// Formato DJBG v1: gravacao little-endian explicita, campo a campo.
constexpr char djbgMagic[4] = { 'D', 'J', 'B', 'G' };
constexpr juce::uint16 djbgVersion = 1;
constexpr size_t djbgHeaderSize = 41; // bytes fixos antes dos dados dos beats (offset 41)

inline void writeU8 (juce::MemoryBlock& block, juce::uint8 value)
{
    block.append (&value, 1);
}

inline void writeU16LE (juce::MemoryBlock& block, juce::uint16 value)
{
    juce::uint8 bytes[2];
    bytes[0] = static_cast<juce::uint8> (value);
    bytes[1] = static_cast<juce::uint8> (value >> 8);
    block.append (bytes, 2);
}

inline void writeU32LE (juce::MemoryBlock& block, juce::uint32 value)
{
    juce::uint8 bytes[4];
    bytes[0] = static_cast<juce::uint8> (value);
    bytes[1] = static_cast<juce::uint8> (value >> 8);
    bytes[2] = static_cast<juce::uint8> (value >> 16);
    bytes[3] = static_cast<juce::uint8> (value >> 24);
    block.append (bytes, 4);
}

inline void writeI64LE (juce::MemoryBlock& block, juce::int64 value)
{
    juce::uint64 bits;
    std::memcpy (&bits, &value, 8);
    juce::uint8 bytes[8];
    for (int i = 0; i < 8; ++i)
        bytes[i] = static_cast<juce::uint8> (bits >> (8 * i));
    block.append (bytes, 8);
}

inline void writeFloatLE (juce::MemoryBlock& block, float value)
{
    juce::uint32 bits;
    std::memcpy (&bits, &value, 4);
    writeU32LE (block, bits);
}

inline void writeDoubleLE (juce::MemoryBlock& block, double value)
{
    juce::uint64 bits;
    std::memcpy (&bits, &value, 8);
    juce::uint8 bytes[8];
    for (int i = 0; i < 8; ++i)
        bytes[i] = static_cast<juce::uint8> (bits >> (8 * i));
    block.append (bytes, 8);
}

//==============================================================================
// Leitura com verificacao de limites: avanca um cursor sobre o blob; nunca
// le para fora dele, mesmo com cabecalhos maliciosos.
class Cursor
{
public:
    Cursor (const juce::uint8* data, size_t size) noexcept
        : data (data), size (size), pos (0) {}

    bool take (size_t n) noexcept
    {
        if (n == 0 || size - pos >= n)
        {
            pos += n;
            return true;
        }
        return false;
    }

    juce::uint8 readU8() noexcept
    {
        const auto value = data[pos];
        ++pos;
        return value;
    }

    size_t position() const noexcept { return pos; }

    bool readU16LE (juce::uint16& out) noexcept
    {
        if (! take (2))
            return false;
        out = static_cast<juce::uint16> (data[pos - 2]) | (static_cast<juce::uint16> (data[pos - 1]) << 8);
        return true;
    }

    bool readU32LE (juce::uint32& out) noexcept
    {
        if (! take (4))
            return false;
        out = static_cast<juce::uint32> (data[pos - 4])
            | (static_cast<juce::uint32> (data[pos - 3]) << 8)
            | (static_cast<juce::uint32> (data[pos - 2]) << 16)
            | (static_cast<juce::uint32> (data[pos - 1]) << 24);
        return true;
    }

    bool readI64LE (juce::int64& out) noexcept
    {
        if (! take (8))
            return false;
        juce::uint64 bits = 0;
        for (int i = 0; i < 8; ++i)
            bits |= static_cast<juce::uint64> (data[pos - 8 + i]) << (8 * i);
        std::memcpy (&out, &bits, 8);
        return true;
    }

    bool readFloatLE (float& out) noexcept
    {
        juce::uint32 bits = 0;
        if (! readU32LE (bits))
            return false;
        std::memcpy (&out, &bits, 4);
        return true;
    }

    bool readDoubleLE (double& out) noexcept
    {
        if (! take (8))
            return false;
        juce::uint64 bits = 0;
        for (int i = 0; i < 8; ++i)
            bits |= static_cast<juce::uint64> (data[pos - 8 + i]) << (8 * i);
        std::memcpy (&out, &bits, 8);
        return true;
    }

private:
    const juce::uint8* data;
    size_t size;
    size_t pos;
};

// Valores validos para os campos de 2 e 3 bits embalados em `flags`.
bool isValidMode (juce::uint8 mode) noexcept    { return mode <= static_cast<juce::uint8> (BeatGridMode::dynamic); }
bool isValidSource (juce::uint8 source) noexcept { return source <= static_cast<juce::uint8> (BeatGridSource::fallbackDsp); }
} // namespace

//==============================================================================
juce::MemoryBlock encodeBeatGrid (const BeatGrid& grid)
{
    juce::MemoryBlock block;

    block.append (djbgMagic, 4);
    writeU16LE (block, djbgVersion);

    const juce::uint8 flags = static_cast<juce::uint8> (grid.mode)
        | (static_cast<juce::uint8> (grid.source) << 2);
    writeU8 (block, flags);
    writeU8 (block, 0); // reserved

    writeI64LE (block, grid.firstDownbeatMs);
    writeDoubleLE (block, grid.bpm);
    writeI64LE (block, grid.gridOffsetMs);

    const juce::int8 shift = static_cast<juce::int8> (grid.downbeatShiftBeats);
    block.append (&shift, 1);

    writeFloatLE (block, static_cast<float> (grid.confidence));
    writeU32LE (block, static_cast<juce::uint32> (grid.beatTimesMs.size()));

    for (juce::int64 t : grid.beatTimesMs)
        writeI64LE (block, t);

    for (int i = 0; i < grid.downbeatFlags.size(); ++i)
        writeU8 (block, grid.downbeatFlags.getUnchecked (i) ? 1u : 0u);

    return block;
}

//==============================================================================
bool decodeBeatGrid (const juce::MemoryBlock& blob, BeatGrid& outGrid)
{
    const auto* data = static_cast<const juce::uint8*> (blob.getData());
    const auto size = blob.getSize();

    // Trabalha em um temporario: outGrid so e sobrescrito quando o blob
    // e inteiramente valido, entao uma falha nunca deixa saida parcial.
    BeatGrid decoded{};

    if (size < djbgHeaderSize)
        return false;
    if (std::memcmp (data, djbgMagic, 4) != 0)
        return false;

    Cursor cursor (data, size);
    if (! cursor.take (4)) // pula a magia (ja verificada acima pelo memcmp)
        return false;

    juce::uint16 version = 0;
    if (! cursor.readU16LE (version) || version != djbgVersion)
        return false;

    const juce::uint8 flags = cursor.readU8();
    const juce::uint8 reserved = cursor.readU8();
    (void) reserved; // reservado: ignorado na leitura (compatibilidade futura)

    if (! isValidMode (static_cast<juce::uint8> (flags & 0x03u))
        || ! isValidSource (static_cast<juce::uint8> ((flags >> 2) & 0x07u)))
        return false;

    decoded.mode = static_cast<BeatGridMode> (flags & 0x03u);
    decoded.source = static_cast<BeatGridSource> ((flags >> 2) & 0x07u);

    juce::int64 firstDownbeatMs = 0, gridOffsetMs = 0;
    double bpm = 0.0;
    float confidence = 0.0;
    juce::int8 downbeatShiftBeats = 0;
    juce::uint32 beatCount = 0;

    if (! cursor.readI64LE (firstDownbeatMs)
        || ! cursor.readDoubleLE (bpm)
        || ! cursor.readI64LE (gridOffsetMs))
        return false;

    const juce::uint8 shiftByte = cursor.readU8();
    downbeatShiftBeats = static_cast<juce::int8> (shiftByte);

    if (! cursor.readFloatLE (confidence)
        || ! cursor.readU32LE (beatCount))
        return false;

    // Cada beat custa 8 bytes de tempo + 1 byte de flag. A contagem declarada
    // deve preencher exatamente o restante do blob (sem lixo, sem truncamento)
    // e nao pode estourar aritmetica de tamanho.
    const size_t remaining = size - cursor.position();
    if (beatCount > remaining / 9u || remaining != beatCount * 9u)
        return false;

    decoded.beatTimesMs.ensureStorageAllocated (static_cast<int> (beatCount));
    decoded.downbeatFlags.ensureStorageAllocated (static_cast<int> (beatCount));

    for (juce::uint32 i = 0; i < beatCount; ++i)
    {
        juce::int64 t = 0;
        if (! cursor.readI64LE (t))
            return false;
        decoded.beatTimesMs.add (t);
    }

    for (juce::uint32 i = 0; i < beatCount; ++i)
    {
        const juce::uint8 flag = cursor.readU8();
        if (flag != 0u && flag != 1u)
            return false;
        decoded.downbeatFlags.add (flag != 0u);
    }

    decoded.firstDownbeatMs = firstDownbeatMs;
    decoded.bpm = bpm;
    decoded.gridOffsetMs = gridOffsetMs;
    decoded.downbeatShiftBeats = downbeatShiftBeats;
    decoded.confidence = static_cast<double> (confidence);

    if (! decoded.isValid())
        return false;

    outGrid = decoded;
    return true;
}

//==============================================================================
juce::Array<BeatMarker> BeatGrid::toMarkers() const
{
    juce::Array<BeatMarker> markers;

    for (int i = 0; i < beatTimesMs.size(); ++i)
    {
        bool isDownbeat = false;
        if (downbeatFlags.size() > i)
            isDownbeat = downbeatFlags.getUnchecked (i);
        markers.add (BeatMarker { beatTimesMs[i] / 1000.0, isDownbeat });
    }

    return markers;
}

//==============================================================================
void snapGridToEnvelope (BeatGrid& grid,
                         const float* envelope, int numEnvelopeSamples,
                         double secondsPerEnvelopeSample,
                         bool alignToPeak,
                         juce::int64 searchWindowMs)
{
    if (! grid.isValid() || envelope == nullptr || numEnvelopeSamples <= 0
        || secondsPerEnvelopeSample <= 0.0 || searchWindowMs <= 0)
        return;

    const auto* e = envelope;
    const auto n = numEnvelopeSamples;
    const auto windowSeconds = (searchWindowMs / 1000.0) / secondsPerEnvelopeSample;

    juce::Array<double> deltas;

    for (const auto t : grid.beatTimesMs)
    {
        const auto idx = (t / 1000.0) / secondsPerEnvelopeSample;
        const auto lo = static_cast<int> (juce::jmax (0.0, std::floor (idx - windowSeconds)));
        const auto hi = static_cast<int> (juce::jmin (static_cast<double> (n - 1),
                                                       std::ceil (idx + windowSeconds)));

        if (hi <= lo)
            continue;

        auto best = static_cast<int> (juce::jlimit (static_cast<double> (lo),
                                                     static_cast<double> (hi), idx));

        if (alignToPeak)
        {
            // O MAXIMO do envelope (o pico).
            float bestVal = e[best];

            for (int i = lo; i <= hi; ++i)
                if (e[i] > bestVal)
                {
                    bestVal = e[i];
                    best = i;
                }
        }
        else
        {
            // A SUBA (o ataque): a maior subida de energia na janela.
            float bestRise = -1.0f;

            for (int i = juce::jmax (1, lo); i <= hi; ++i)
                if (const auto rise = e[i] - e[i - 1]; rise > bestRise)
                {
                    bestRise = rise;
                    best = i;
                }
        }

        const auto deltaMs = static_cast<double> (best) * secondsPerEnvelopeSample * 1000.0
                             - static_cast<double> (t);

        if (std::abs (deltaMs) <= static_cast<double> (searchWindowMs))
            deltas.add (deltaMs);
    }

    if (deltas.isEmpty())
        return;

    // A MEDIANA: robusta a batidas erradas uma a uma.
    std::sort (deltas.begin(), deltas.end());

    const auto count = deltas.size();
    const auto mediana = (count % 2 == 1)
        ? deltas[count / 2]
        : 0.5 * (deltas[count / 2 - 1] + deltas[count / 2]);

    nudgeGrid (grid, static_cast<juce::int64> (std::llround (mediana)));
    grid.source = BeatGridSource::userEdited;
}

//==============================================================================
BeatPhase beatPhaseAt (const BeatGrid& grid, double positionSeconds)
{
    BeatPhase phase;

    if (! grid.isValid() || grid.beatTimesMs.size() < 2)
        return phase;

    if (! std::isfinite (positionSeconds) || positionSeconds < 0.0)
        return phase;

    const double positionMs = positionSeconds * 1000.0;
    const int n = grid.beatTimesMs.size();

    // O último beat <= posição (a busca é linear; a grade é ordenada e o custo
    // é irrelevante contra a latência do seek que se segue).
    int index = -1;
    for (int i = 0; i < n; ++i)
    {
        if (static_cast<double> (grid.beatTimesMs.getUnchecked (i)) <= positionMs)
            index = i;
        else
            break;
    }

    if (index < 0)
        return phase; // antes do primeiro beat: não há fase a medir

    const double previous = static_cast<double> (grid.beatTimesMs.getUnchecked (index));

    // O beat seguinte. Depois do último beat, extrapola com o último intervalo:
    // a reprodução continua, e a fase continuar a ser medida é melhor que
    // perder o alinhamento no fim da faixa.
    double next = 0.0;
    if (index + 1 < n)
        next = static_cast<double> (grid.beatTimesMs.getUnchecked (index + 1));
    else
        next = 2.0 * previous - static_cast<double> (grid.beatTimesMs.getUnchecked (index - 1));

    const double periodMs = next - previous;
    if (! (periodMs > 0.0))
        return phase;

    auto fraction = std::fmod (positionMs - previous, periodMs) / periodMs;

    // Arredondamento binário pode dar exactamente 1.0.
    if (fraction < 0.0)
        fraction += 1.0;
    else if (fraction >= 1.0)
        fraction = 0.0;

    phase.valid = true;
    phase.fraction = fraction;
    phase.periodSeconds = periodMs / 1000.0;
    return phase;
}

//==============================================================================
NearestBeat nearestBeatTo (const BeatGrid& grid, double positionSeconds)
{
    NearestBeat result;

    if (! grid.isValid() || grid.beatTimesMs.size() < 2)
        return result;

    if (! std::isfinite (positionSeconds) || positionSeconds < 0.0)
        return result;

    const double positionMs = positionSeconds * 1000.0;
    const int n = grid.beatTimesMs.size();

    // O último beat <= posição.
    int index = -1;
    for (int i = 0; i < n; ++i)
    {
        if (static_cast<double> (grid.beatTimesMs.getUnchecked (i)) <= positionMs)
            index = i;
        else
            break;
    }

    if (index < 0)
        return result; // antes do primeiro beat: não há batida para onde saltar

    const double previous = static_cast<double> (grid.beatTimesMs.getUnchecked (index));

    // O beat seguinte. Depois do último beat, extrapola com o último
    // intervalo — como em `beatPhaseAt`.
    double next = 0.0;
    if (index + 1 < n)
        next = static_cast<double> (grid.beatTimesMs.getUnchecked (index + 1));
    else
        next = 2.0 * previous - static_cast<double> (grid.beatTimesMs.getUnchecked (index - 1));

    const double periodMs = next - previous;
    if (! (periodMs > 0.0))
        return result;

    // A batida MAIS PRÓXIMA: o beat anterior ou o seguinte, o que estiver
    // mais perto. O rekordbox arredonda para a mais próxima (e não para a
    // anterior) — `SlavePlayerFunctions::0x184a850`, passo 2 do §12.2.
    //
    // Escolher a mais próxima (e não a anterior) é o que garante a
    // invariante do salto: o deslocamento nunca passa de MEIA BATIDA.
    const double toPrevious = positionMs - previous;
    const double toNext = next - positionMs;

    double targetMs;
    if (toNext < toPrevious)
        targetMs = next;
    else
        targetMs = previous;

    result.valid = true;
    result.targetSeconds = targetMs / 1000.0;
    result.deltaBeats = (targetMs - positionMs) / periodMs;
    result.periodSeconds = periodMs / 1000.0;
    return result;
}

//==============================================================================
BeatJumpTarget jumpTarget (const BeatGrid& grid,
                           double currentAudibleSeconds,
                           double beatsToAdvance)
{
    BeatJumpTarget result;

    if (! grid.isValid() || grid.beatTimesMs.size() < 2)
        return result;

    if (! std::isfinite (currentAudibleSeconds) || currentAudibleSeconds < 0.0)
        return result;

    if (! std::isfinite (beatsToAdvance) || beatsToAdvance == 0.0)
        return result;

    const double positionMs = currentAudibleSeconds * 1000.0;
    const int n = grid.beatTimesMs.size();

    // O último beat <= posição: é o beat onde o playhead está.
    int index = -1;
    for (int i = 0; i < n; ++i)
    {
        if (static_cast<double> (grid.beatTimesMs.getUnchecked (i)) <= positionMs)
            index = i;
        else
            break;
    }

    if (index < 0)
        return result; // antes do primeiro beat

    const double beat = static_cast<double> (grid.beatTimesMs.getUnchecked (index));

    // O período local: o intervalo entre este beat e o seguinte (extrapolado
    // no fim, como em `beatPhaseAt`).
    double next = 0.0;
    if (index + 1 < n)
        next = static_cast<double> (grid.beatTimesMs.getUnchecked (index + 1));
    else
        next = 2.0 * beat - static_cast<double> (grid.beatTimesMs.getUnchecked (index - 1));

    const double periodMs = next - beat;
    if (! (periodMs > 0.0))
        return result;

    // O alvo: `beatsToAdvance` batidas a partir desta, contadas nos MARCADORES.
    //
    // O floor (e não o arredondamento) é o que faz -0,5 cair no meio entre o
    // marcador anterior e este, e +0,5 no meio entre este e o seguinte.
    const auto wholeBeats = static_cast<int> (std::floor (beatsToAdvance));
    const auto remainder = beatsToAdvance - static_cast<double> (wholeBeats);

    const int targetIndex = index + wholeBeats;
    if (targetIndex < 0 || targetIndex >= n)
        return result; // fora da grade

    double targetMs = static_cast<double> (grid.beatTimesMs.getUnchecked (targetIndex));

    if (remainder != 0.0)
    {
        // A meia batida: o ponto a meio entre este marcador e o vizinho.
        const int otherIndex = targetIndex + (remainder > 0.0 ? 1 : -1);
        if (otherIndex < 0 || otherIndex >= n)
            return result;

        const auto otherMs = static_cast<double> (grid.beatTimesMs.getUnchecked (otherIndex));
        targetMs = 0.5 * (targetMs + otherMs);
    }

    result.valid = true;
    result.targetSeconds = targetMs / 1000.0;
    result.deltaBeats = (targetMs - positionMs) / periodMs;
    result.periodSeconds = periodMs / 1000.0;
    return result;
}

bool BeatGrid::isValid() const
{
    if (! std::isfinite (bpm) || bpm <= 0.0)
        return false;
    if (! std::isfinite (confidence) || confidence < 0.0 || confidence > 1.0)
        return false;
    if (beatTimesMs.isEmpty())
        return false;
    if (downbeatFlags.size() != beatTimesMs.size())
        return false;

    juce::int64 previous = -1;
    for (juce::int64 t : beatTimesMs)
    {
        if (t < 0)
            return false;
        if (previous >= 0 && t <= previous)
            return false;
        previous = t;
    }

    // downbeatShiftBeats e persistido como um byte assinado (DJBG v1): dominio
    // valido e [-127, 127]. Valores fora desse intervalo nao sobrevivem a um
    // ciclo de encode/decode, entao sao rejeitados aqui.
    if (downbeatShiftBeats < -127 || downbeatShiftBeats > 127)
        return false;

    return true;
}

namespace
{
//==============================================================================
// Divisao modular positiva: resultado sempre em [0, modulus).
juce::int64 positiveModulo (juce::int64 value, juce::int64 modulus) noexcept
{
    jassert (modulus > 0);
    auto r = value % modulus;
    if (r < 0)
        r += modulus;
    return r;
}

// Adicao com saturacao de seguranca: devolve false em overflow.
bool safeAdd (juce::int64 a, juce::int64 b, juce::int64& out) noexcept
{
    if (b > 0 && a > std::numeric_limits<juce::int64>::max() - b)
        return false;
    if (b < 0 && a < std::numeric_limits<juce::int64>::min() - b)
        return false;
    out = a + b;
    return true;
}
} // namespace

//==============================================================================
BeatGrid makeLinearGrid (const BeatGrid& detected, double bpm)
{
    if (! detected.isValid())
        return {};
    if (! std::isfinite (bpm) || bpm <= 0.0)
        return {};

    // Resolucao da ancora (Ruling 7):
    // 1. firstDownbeatMs so quando nao negativo e igual ao tempo de um beat
    //    cuja flag e true;
    // 2. senao, o primeiro beat com flag de downbeat true;
    // 3. senao, o primeiro batimento detectado.
    juce::int64 anchor = -1;
    const int n = static_cast<int> (detected.beatTimesMs.size());
    if (detected.firstDownbeatMs >= 0)
    {
        for (int i = 0; i < n; ++i)
            if (detected.beatTimesMs.getUnchecked (i) == detected.firstDownbeatMs
                && detected.downbeatFlags.getUnchecked (i))
            {
                anchor = detected.firstDownbeatMs;
                break;
            }
    }
    if (anchor < 0)
    {
        for (int i = 0; i < n; ++i)
            if (detected.downbeatFlags.getUnchecked (i))
            {
                anchor = detected.beatTimesMs.getUnchecked (i);
                break;
            }
    }
    if (anchor < 0)
        anchor = detected.beatTimesMs.getUnchecked (0);

    // Intervalo de cobertura inclusivo: [primeiro, ultimo] tempo detectado.
    const juce::int64 firstMs = detected.beatTimesMs.getUnchecked (0);
    const juce::int64 lastMs = detected.beatTimesMs.getUnchecked (n - 1);
    const double period = 60000.0 / bpm;

    // Gera todos os k inteiros cujo timestamp arredondado cai no intervalo,
    // incluindo k = 0 (a ancora). Margem de +-1 para cobrir casos de arredondamento
    // em .5; o filtro por [firstMs, lastMs] descarta excedentes.
    const juce::int64 kLo = static_cast<juce::int64> (std::floor ((static_cast<double> (firstMs) - 0.5 - static_cast<double> (anchor)) / period)) - 1;
    const juce::int64 kHi = static_cast<juce::int64> (std::ceil  ((static_cast<double> (lastMs)  + 0.5 - static_cast<double> (anchor)) / period)) + 1;

    juce::Array<juce::int64> times;
    juce::Array<bool> flags;
    juce::int64 previous = -1;
    for (juce::int64 k = kLo; k <= kHi; ++k)
    {
        const juce::int64 t = static_cast<juce::int64> (std::llround (static_cast<double> (anchor)
                                                                     + static_cast<double> (k) * period));
        if (t < firstMs || t > lastMs)
            continue;
        if (previous >= 0 && t <= previous)
            return {}; // arredondamento produziu duplicata ou nao estritamente crescente
        times.add (t);
        flags.add (positiveModulo (k, 4) == 0);
        previous = t;
    }

    if (times.isEmpty())
        return {};

    BeatGrid result;
    result.mode = BeatGridMode::linear;
    result.source = detected.source; // o caller que edita define userEdited explicitamente
    result.bpm = bpm;
    result.confidence = detected.confidence;
    result.firstDownbeatMs = anchor;
    result.gridOffsetMs = detected.gridOffsetMs;
    result.downbeatShiftBeats = detected.downbeatShiftBeats;
    result.beatTimesMs = std::move (times);
    result.downbeatFlags = std::move (flags);
    return result;
}

//==============================================================================
BeatGrid makeDynamicGrid (const BeatGrid& detected)
{
    if (! detected.isValid())
        return {};
    BeatGrid result = detected;
    result.mode = BeatGridMode::dynamic;
    return result;
}

//==============================================================================
void nudgeGrid (BeatGrid& grid, juce::int64 deltaMs)
{
    // Calcula todos os resultados em temporarios: so grava quando nenhum
    // tempo fica negativo e nao ha overflow (grade inteiramente inalterada
    // caso contrario).
    juce::Array<juce::int64> newTimes;
    newTimes.ensureStorageAllocated (grid.beatTimesMs.size());
    for (juce::int64 t : grid.beatTimesMs)
    {
        juce::int64 nt = 0;
        if (! safeAdd (t, deltaMs, nt) || nt < 0)
            return; // rejeitado: tempo negativo ou overflow
        newTimes.add (nt);
    }

    juce::int64 newFdb = 0;
    if (! safeAdd (grid.firstDownbeatMs, deltaMs, newFdb) || newFdb < 0)
        return;

    juce::int64 newOffset = 0;
    if (! safeAdd (grid.gridOffsetMs, deltaMs, newOffset))
        return; // overflow no offset: rejeita tudo

    // Aplica (todos ja validados).
    grid.beatTimesMs = std::move (newTimes);
    grid.firstDownbeatMs = newFdb;
    grid.gridOffsetMs = newOffset;
    grid.source = BeatGridSource::userEdited;
}

//==============================================================================
void shiftDownbeat (BeatGrid& grid, int beats)
{
    // Recupera a fase atual a partir do primeiro downbeat visível.
    int firstTrue = -1;
    for (int i = 0; i < grid.downbeatFlags.size(); ++i)
        if (grid.downbeatFlags.getUnchecked (i))
        { firstTrue = i; break; }
    if (firstTrue < 0)
        return; // sem downbeat: no-op

    // Domínio de downbeatShiftBeats: [-127, 127]. Fora disso, no-op total.
    const juce::int64 newShift = static_cast<juce::int64> (grid.downbeatShiftBeats) + beats;
    if (newShift < -127 || newShift > 127)
        return;

    const int p = static_cast<int> (positiveModulo (firstTrue, 4));
    const int pNew = static_cast<int> (positiveModulo (p + beats, 4));

    // Regenera flags sem alterar timestamps.
    for (int i = 0; i < grid.downbeatFlags.size(); ++i)
        grid.downbeatFlags.set (i, positiveModulo (i, 4) == pNew);

    // firstDownbeatMs = timestamp do primeiro downbeat visível após regeneração.
    for (int i = 0; i < grid.downbeatFlags.size(); ++i)
    {
        if (grid.downbeatFlags.getUnchecked (i))
        {
            grid.firstDownbeatMs = grid.beatTimesMs.getUnchecked (i);
            break;
        }
    }

    grid.downbeatShiftBeats = static_cast<int> (newShift);
    grid.source = BeatGridSource::userEdited;
}

//==============================================================================
void setDownbeat (BeatGrid& grid, juce::int64 beatTimeMs)
{
    // Escolhe o batida mais próxima (empate escolhe o anterior/indice menor).
    int targetIndex = -1;
    juce::int64 bestDiff = 0;
    for (int i = 0; i < grid.beatTimesMs.size(); ++i)
    {
        const juce::int64 t = grid.beatTimesMs.getUnchecked (i);
        const juce::int64 diff = t >= beatTimeMs ? t - beatTimeMs : beatTimeMs - t;
        if (targetIndex < 0 || diff < bestDiff)
        {
            targetIndex = i;
            bestDiff = diff;
        }
        // empate (diff == bestDiff): mantém o índice anterior (não atualiza).
    }
    if (targetIndex < 0)
        return;

    const int pNew = static_cast<int> (positiveModulo (targetIndex, 4));

    int firstTrue = -1;
    for (int i = 0; i < grid.downbeatFlags.size(); ++i)
        if (grid.downbeatFlags.getUnchecked (i))
        { firstTrue = i; break; }

    if (firstTrue >= 0)
    {
        // Equivalente a shiftDownbeat com o delta de fase entre o downbeat atual e o alvo.
        const int p = static_cast<int> (positiveModulo (firstTrue, 4));
        shiftDownbeat (grid, pNew - p);
    }
    else
    {
        // Sem downbeat atual: estabelece o alvo como fase diretamente.
        for (int i = 0; i < grid.downbeatFlags.size(); ++i)
            grid.downbeatFlags.set (i, positiveModulo (i, 4) == pNew);
        grid.firstDownbeatMs = grid.beatTimesMs.getUnchecked (targetIndex);
        // downbeatShiftBeats inalterado (não há fase anterior de onde deslocar).
    }

    grid.source = BeatGridSource::userEdited;
}

//==============================================================================
void doubleBpm (BeatGrid& grid)
{
    if (grid.mode != BeatGridMode::linear || ! grid.isValid())
        return; // Linear-only; Dynamic e no-op total
    const double newBpm = grid.bpm * 2.0;
    if (! std::isfinite (newBpm) || newBpm <= 0.0)
        return;
    const auto rebuilt = makeLinearGrid (grid, newBpm);
    if (! rebuilt.isValid())
        return;
    grid = rebuilt;
    grid.source = BeatGridSource::userEdited;
}

void halfBpm (BeatGrid& grid)
{
    if (grid.mode != BeatGridMode::linear || ! grid.isValid())
        return; // Linear-only; Dynamic e no-op total
    const double newBpm = grid.bpm / 2.0;
    if (! std::isfinite (newBpm) || newBpm <= 0.0)
        return;
    const auto rebuilt = makeLinearGrid (grid, newBpm);
    if (! rebuilt.isValid())
        return;
    grid = rebuilt;
    grid.source = BeatGridSource::userEdited;
}

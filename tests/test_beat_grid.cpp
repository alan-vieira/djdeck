#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include "BeatGrid.h"

#include <juce_core/juce_core.h>

#include <cmath>
#include <cstring>

namespace
{
//==============================================================================
// Grade de referencia do brief: BPM 128.5, offset 37 ms, downbeat shift 2,
// beats [0, 469, 938, 1406] ms e downbeats [true, false, false, false].
BeatGrid makeReferenceGrid()
{
    BeatGrid grid;
    grid.mode = BeatGridMode::linear;
    grid.source = BeatGridSource::detected;
    grid.bpm = 128.5;
    grid.confidence = 0.93;
    grid.firstDownbeatMs = 0;
    grid.gridOffsetMs = 37;
    grid.downbeatShiftBeats = 2;
    grid.beatTimesMs.addArray ({ 0, 469, 938, 1406 });
    grid.downbeatFlags.addArray ({ true, false, false, false });
    return grid;
}

void requireSameGrid (const BeatGrid& expected, const BeatGrid& actual)
{
    REQUIRE (actual.mode == expected.mode);
    REQUIRE (actual.source == expected.source);
    REQUIRE (actual.bpm == Catch::Approx (expected.bpm));
    REQUIRE (actual.confidence == Catch::Approx (expected.confidence));
    REQUIRE (actual.firstDownbeatMs == expected.firstDownbeatMs);
    REQUIRE (actual.gridOffsetMs == expected.gridOffsetMs);
    REQUIRE (actual.downbeatShiftBeats == expected.downbeatShiftBeats);

    REQUIRE (actual.beatTimesMs.size() == expected.beatTimesMs.size());
    for (int i = 0; i < expected.beatTimesMs.size(); ++i)
        REQUIRE (actual.beatTimesMs[i] == expected.beatTimesMs[i]);

    REQUIRE (actual.downbeatFlags.size() == expected.downbeatFlags.size());
    for (int i = 0; i < expected.downbeatFlags.size(); ++i)
        REQUIRE (actual.downbeatFlags[i] == expected.downbeatFlags[i]);
}
} // namespace

//==============================================================================
TEST_CASE ("BeatGrid round-trip de uma grade Linear pelo codec DJBG v1", "[BeatGrid]")
{
    const auto grid = makeReferenceGrid();
    REQUIRE (grid.isValid());

    const auto blob = encodeBeatGrid (grid);
    REQUIRE (blob.getSize() > 0);

    BeatGrid decoded{};
    REQUIRE (decodeBeatGrid (blob, decoded));
    requireSameGrid (grid, decoded);
    REQUIRE (decoded.isValid());
}

//==============================================================================
TEST_CASE ("BeatGrid round-trip de uma grade Dynamic com valores mistos", "[BeatGrid]")
{
    BeatGrid grid;
    grid.mode = BeatGridMode::dynamic;
    grid.source = BeatGridSource::userEdited;
    grid.bpm = 133.3;
    grid.confidence = 0.4;
    grid.firstDownbeatMs = 500;
    grid.gridOffsetMs = -12;
    grid.downbeatShiftBeats = -1;
    grid.beatTimesMs.addArray ({ 100, 569, 1038, 1506, 1975 });
    grid.downbeatFlags.addArray ({ false, true, false, false, false });

    REQUIRE (grid.isValid());

    const auto blob = encodeBeatGrid (grid);
    BeatGrid decoded{};
    REQUIRE (decodeBeatGrid (blob, decoded));
    requireSameGrid (grid, decoded);
    REQUIRE (decoded.isValid());
    REQUIRE (decoded.mode == BeatGridMode::dynamic);
    REQUIRE (decoded.source == BeatGridSource::userEdited);
}

//==============================================================================
TEST_CASE ("BeatGrid blob tem o cabecalho DJBG v1 no formato little-endian", "[BeatGrid]")
{
    const auto grid = makeReferenceGrid();
    const auto blob = encodeBeatGrid (grid);

    // 41 bytes de cabecalho fixo + 4 beats x (8 bytes tempo + 1 byte flag)
    REQUIRE (blob.getSize() == 41 + 4 * 8 + 4);

    const auto* data = static_cast<const juce::uint8*> (blob.getData());

    REQUIRE (std::memcmp (data, "DJBG", 4) == 0);
    REQUIRE (data[4] == 0x01);   // versao 1, little-endian
    REQUIRE (data[5] == 0x00);
    REQUIRE (static_cast<int> (data[6]) == static_cast<int> ((juce::uint8) BeatGridMode::linear | ((juce::uint8) BeatGridSource::detected << 2)));
    REQUIRE (data[7] == 0x00);   // reserved

    // firstDownbeatMs = 0, offset 8..15
    for (int i = 8; i < 16; ++i)
        REQUIRE (data[i] == 0x00);

    // gridOffsetMs = 37, offset 24..31
    REQUIRE (data[24] == 37);
    for (int i = 25; i < 32; ++i)
        REQUIRE (data[i] == 0x00);

    REQUIRE (data[32] == 2);                    // downbeatShiftBeats = 2
    REQUIRE (data[37] == 4);                    // beat count = 4

    // Primeiro beat time = 0 em offset 41..48
    for (int i = 41; i < 49; ++i)
        REQUIRE (data[i] == 0x00);

    // Primeira downbeat flag = 1, logo apos os tempos de beat
    REQUIRE (data[41 + 4 * 8] == 1);
}

//==============================================================================
TEST_CASE ("BeatGrid::isValid aceita grades validas e rejeita invalidas", "[BeatGrid]")
{
    BeatGrid valid = makeReferenceGrid();
    REQUIRE (valid.isValid());

    SECTION ("sem o construtor, BPM zero e invalido")
    {
        BeatGrid empty{};
        REQUIRE (! empty.isValid());
    }

    SECTION ("BPM negativo e invalido")
    {
        auto g = valid;
        g.bpm = -128.5;
        REQUIRE (! g.isValid());
    }

    SECTION ("BPM NaN e invalido")
    {
        auto g = valid;
        g.bpm = std::numeric_limits<double>::quiet_NaN();
        REQUIRE (! g.isValid());
    }

    SECTION ("confidencia fora de [0,1] e invalida")
    {
        auto g = valid;
        g.confidence = 1.5;
        REQUIRE (! g.isValid());
        g.confidence = -0.1;
        REQUIRE (! g.isValid());
    }

    SECTION ("lista de beats vazia e invalida")
    {
        auto g = valid;
        g.beatTimesMs.clear();
        g.downbeatFlags.clear();
        REQUIRE (! g.isValid());
    }

    SECTION ("contagem diferente de flags e invalido")
    {
        auto g = valid;
        g.downbeatFlags.add (false);
        REQUIRE (! g.isValid());
    }

    SECTION ("tempos de beat nao estritamente crescentes sao invalidos")
    {
        auto g = valid;
        g.beatTimesMs.set (1, 0); // duplica o primeiro tempo
        REQUIRE (! g.isValid());
    }

    SECTION ("tempo de beat negativo e invalido")
    {
        auto g = valid;
        g.beatTimesMs.set (0, -1);
        REQUIRE (! g.isValid());
    }
}

//==============================================================================
TEST_CASE ("BeatGrid::toMarkers converte batidas para marcadores em segundos", "[BeatGrid]")
{
    const auto grid = makeReferenceGrid();
    const auto markers = grid.toMarkers();

    REQUIRE (markers.size() == 4);
    REQUIRE (markers[0].timeSeconds == Catch::Approx (0.0));
    REQUIRE (markers[0].isDownbeat == true);
    REQUIRE (markers[1].timeSeconds == Catch::Approx (0.469));
    REQUIRE (markers[1].isDownbeat == false);
    REQUIRE (markers[2].timeSeconds == Catch::Approx (0.938));
    REQUIRE (markers[2].isDownbeat == false);
    REQUIRE (markers[3].timeSeconds == Catch::Approx (1.406));
    REQUIRE (markers[3].isDownbeat == false);
}

//==============================================================================
TEST_CASE ("BeatGrid decodificador rejeita blob com magia invalida", "[BeatGrid]")
{
    const auto validBlob = encodeBeatGrid (makeReferenceGrid());
    auto bad = validBlob;
    static_cast<juce::uint8*> (bad.getData())[0] = 'X';
    static_cast<juce::uint8*> (bad.getData())[1] = 'X';
    static_cast<juce::uint8*> (bad.getData())[2] = 'X';
    static_cast<juce::uint8*> (bad.getData())[3] = 'X';

    BeatGrid out{};
    REQUIRE (! decodeBeatGrid (bad, out));
}

//==============================================================================
TEST_CASE ("BeatGrid decodificador rejeita versoes nao suportadas", "[BeatGrid]")
{
    const auto validBlob = encodeBeatGrid (makeReferenceGrid());
    auto badVersion = validBlob;
    static_cast<juce::uint8*> (badVersion.getData())[4] = 0x02; // versao 2 (futura)
    static_cast<juce::uint8*> (badVersion.getData())[5] = 0x00;

    BeatGrid out{};
    REQUIRE (! decodeBeatGrid (badVersion, out));
}

//==============================================================================
TEST_CASE ("BeatGrid decodificador rejeita blobs truncados", "[BeatGrid]")
{
    const auto validBlob = encodeBeatGrid (makeReferenceGrid());

    for (size_t truncatedSize : { 0u, 3u, 4u, 20u, 36u, 40u, 50u })
    {
        auto truncated = validBlob;
        truncated.setSize (truncatedSize);

        BeatGrid out{};
        REQUIRE (! decodeBeatGrid (truncated, out));
    }
}

//==============================================================================
TEST_CASE ("BeatGrid decodificador rejeita comprimento inconsistente de dados", "[BeatGrid]")
{
    const auto validBlob = encodeBeatGrid (makeReferenceGrid());

    // Sobra um byte depois dos dados declarados no cabecalho.
    auto withExtra = validBlob;
    {
        const juce::uint8 extra = 0;
        withExtra.append (&extra, 1);
    }
    BeatGrid out{};
    REQUIRE (! decodeBeatGrid (withExtra, out));

    // Falta um byte de flag no final.
    auto missingFlag = validBlob;
    missingFlag.setSize (missingFlag.getSize() - 1);
    REQUIRE (! decodeBeatGrid (missingFlag, out));
}

//==============================================================================
TEST_CASE ("BeatGrid decodificador rejeita tempos de beat invalidos", "[BeatGrid]")
{
    const auto validBlob = encodeBeatGrid (makeReferenceGrid());

    SECTION ("tempo nao crescente")
    {
        auto bad = validBlob;
        // segundo beat time = 0 (nao eh estritamente maior que o primeiro)
        *reinterpret_cast<juce::int64*> (static_cast<juce::uint8*> (bad.getData()) + 41 + 8) = 0;
        BeatGrid out{};
        REQUIRE (! decodeBeatGrid (bad, out));
    }

    SECTION ("tempo negativo")
    {
        auto bad = validBlob;
        *reinterpret_cast<juce::int64*> (static_cast<juce::uint8*> (bad.getData()) + 41) = -1;
        BeatGrid out{};
        REQUIRE (! decodeBeatGrid (bad, out));
    }
}

//==============================================================================
TEST_CASE ("BeatGrid decodificador nao sobrescreve a saida em caso de falha", "[BeatGrid]")
{
    BeatGrid out{};
    out.bpm = 42.0;
    out.beatTimesMs.add (1234);
    out.downbeatFlags.add (true);

    REQUIRE (! decodeBeatGrid (juce::MemoryBlock{}, out));
    REQUIRE (! decodeBeatGrid (juce::MemoryBlock ("XXXX", 4), out));

    REQUIRE (out.bpm == Catch::Approx (42.0));
    REQUIRE (out.beatTimesMs.size() == 1);
    REQUIRE (out.beatTimesMs[0] == 1234);
    REQUIRE (out.downbeatFlags.size() == 1);
    REQUIRE (out.downbeatFlags[0] == true);
}

//==============================================================================
TEST_CASE ("BeatGrid decodificador rejeita contagem impossível que estoura o blob", "[BeatGrid]")
{
    auto hugeCount = encodeBeatGrid (makeReferenceGrid());
    auto* data = static_cast<juce::uint8*> (hugeCount.getData());
    data[37] = 0xff;
    data[38] = 0xff;
    data[39] = 0xff;
    data[40] = 0xff; // count = UINT32_MAX, mas o blob tem poucos bytes

    BeatGrid out{};
    REQUIRE (! decodeBeatGrid (hugeCount, out));
}

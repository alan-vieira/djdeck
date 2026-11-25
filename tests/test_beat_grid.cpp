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

//==============================================================================
// ============ Task 6: operacoes DJUCED (RED-GREEN) ============

namespace
{
// Helpers locais para os novos testes de operacoes DJUCED.
// Grade linear limpa: BPM 120, periodo 500 ms, downbeat no primeiro beat.
BeatGrid makeLinearReferenceGrid()
{
    BeatGrid grid;
    grid.mode = BeatGridMode::linear;
    grid.source = BeatGridSource::detected;
    grid.bpm = 120.0;
    grid.confidence = 0.9;
    grid.firstDownbeatMs = 0;
    grid.gridOffsetMs = 0;
    grid.downbeatShiftBeats = 0;
    grid.beatTimesMs.addArray ({ 0, 500, 1000, 1500, 2000 });
    grid.downbeatFlags.addArray ({ true, false, false, false, false });
    return grid;
}

// Grade com downbeat no segundo beat (primeiro beat NAO e downbeat).
BeatGrid makeOffsetDownbeatGrid()
{
    BeatGrid grid;
    grid.mode = BeatGridMode::linear;
    grid.source = BeatGridSource::detected;
    grid.bpm = 120.0;
    grid.confidence = 0.8;
    grid.firstDownbeatMs = 600;
    grid.gridOffsetMs = 0;
    grid.downbeatShiftBeats = 0;
    grid.beatTimesMs.addArray ({ 100, 600, 1100, 1600 });
    grid.downbeatFlags.addArray ({ false, true, false, false });
    return grid;
}

void requireGridUnchanged (const BeatGrid& before, const BeatGrid& after)
{
    REQUIRE (after.mode == before.mode);
    REQUIRE (after.source == before.source);
    REQUIRE (after.bpm == Catch::Approx (before.bpm));
    REQUIRE (after.confidence == Catch::Approx (before.confidence));
    REQUIRE (after.firstDownbeatMs == before.firstDownbeatMs);
    REQUIRE (after.gridOffsetMs == before.gridOffsetMs);
    REQUIRE (after.downbeatShiftBeats == before.downbeatShiftBeats);
    REQUIRE (after.beatTimesMs.size() == before.beatTimesMs.size());
    for (int i = 0; i < before.beatTimesMs.size(); ++i)
        REQUIRE (after.beatTimesMs[i] == before.beatTimesMs[i]);
    REQUIRE (after.downbeatFlags.size() == before.downbeatFlags.size());
    for (int i = 0; i < before.downbeatFlags.size(); ++i)
        REQUIRE (after.downbeatFlags[i] == before.downbeatFlags[i]);
}
} // namespace

TEST_CASE ("makeLinearGrid nao muta o detected e produz grade Linear deterministica", "[BeatGrid]")
{
    const auto detected = makeLinearReferenceGrid();
    const auto before = detected;

    const auto linear = makeLinearGrid (detected, 120.0);

    REQUIRE (linear.isValid());
    REQUIRE (linear.mode == BeatGridMode::linear);
    REQUIRE (linear.bpm == Catch::Approx (120.0));
    REQUIRE (linear.source == BeatGridSource::detected); // caller marca userEdited
    REQUIRE (linear.confidence == Catch::Approx (0.9));
    REQUIRE (linear.firstDownbeatMs == 0);
    REQUIRE (linear.gridOffsetMs == 0);
    REQUIRE (linear.downbeatShiftBeats == 0);

    // Bateria: periodo 500 ms, cobertura [0, 2000], k=0..4 -> 0,500,1000,1500,2000
    REQUIRE (linear.beatTimesMs.size() == 5);
    REQUIRE (linear.beatTimesMs[0] == 0);
    REQUIRE (linear.beatTimesMs[1] == 500);
    REQUIRE (linear.beatTimesMs[2] == 1000);
    REQUIRE (linear.beatTimesMs[3] == 1500);
    REQUIRE (linear.beatTimesMs[4] == 2000);

    // Downbates em k congruente 0 mod 4: indices 0 e 4
    REQUIRE (linear.downbeatFlags.size() == 5);
    REQUIRE (linear.downbeatFlags[0] == true);
    REQUIRE (linear.downbeatFlags[1] == false);
    REQUIRE (linear.downbeatFlags[2] == false);
    REQUIRE (linear.downbeatFlags[3] == false);
    REQUIRE (linear.downbeatFlags[4] == true);

    // detected nao foi mutado
    requireGridUnchanged (before, detected);
}

TEST_CASE ("makeLinearGrid nao presume que o primeiro beat seja downbeat", "[BeatGrid]")
{
    const auto detected = makeOffsetDownbeatGrid();
    const auto before = detected;

    // firstDownbeatMs = 600 (bate com flag[1] = true) deve ser usado como ancora,
    // mesmo nao sendo o primeiro beat.
    const auto linear = makeLinearGrid (detected, 120.0);

    REQUIRE (linear.isValid());
    REQUIRE (linear.mode == BeatGridMode::linear);
    REQUIRE (linear.firstDownbeatMs == 600); // ancora = 600, nao 100

    // Periodo 500, cobertura [100, 1600]: k=-1..2 -> 100, 600, 1100, 1600
    REQUIRE (linear.beatTimesMs.size() == 4);
    REQUIRE (linear.beatTimesMs[0] == 100);
    REQUIRE (linear.beatTimesMs[1] == 600);
    REQUIRE (linear.beatTimesMs[2] == 1100);
    REQUIRE (linear.beatTimesMs[3] == 1600);

    // Downbate em k congruente 0 mod 4 relativo a ancora (k=0 -> indice 1, time 600)
    REQUIRE (linear.downbeatFlags[0] == false);
    REQUIRE (linear.downbeatFlags[1] == true);
    REQUIRE (linear.downbeatFlags[2] == false);
    REQUIRE (linear.downbeatFlags[3] == false);

    requireGridUnchanged (before, detected);
}

TEST_CASE ("makeLinearGrid rejeita detected invalido e BPM invalido", "[BeatGrid]")
{
    BeatGrid invalid{};
    REQUIRE (! makeLinearGrid (invalid, 120.0).isValid());

    auto valid = makeLinearReferenceGrid();
    REQUIRE (! makeLinearGrid (valid, 0.0).isValid());
    REQUIRE (! makeLinearGrid (valid, -120.0).isValid());
    REQUIRE (! makeLinearGrid (valid, std::numeric_limits<double>::quiet_NaN()).isValid());
    REQUIRE (! makeLinearGrid (valid, std::numeric_limits<double>::infinity()).isValid());
}

TEST_CASE ("makeDynamicGrid preserva exatamente timestamps e flags ML", "[BeatGrid]")
{
    const auto detected = makeLinearReferenceGrid();
    const auto before = detected;

    const auto dynamic = makeDynamicGrid (detected);

    REQUIRE (dynamic.isValid());
    REQUIRE (dynamic.mode == BeatGridMode::dynamic);
    REQUIRE (dynamic.source == BeatGridSource::detected); // preservado
    REQUIRE (dynamic.bpm == detected.bpm);
    REQUIRE (dynamic.confidence == detected.confidence);
    REQUIRE (dynamic.firstDownbeatMs == detected.firstDownbeatMs);
    REQUIRE (dynamic.gridOffsetMs == detected.gridOffsetMs);
    REQUIRE (dynamic.downbeatShiftBeats == detected.downbeatShiftBeats);
    REQUIRE (dynamic.beatTimesMs.size() == detected.beatTimesMs.size());
    for (int i = 0; i < detected.beatTimesMs.size(); ++i)
        REQUIRE (dynamic.beatTimesMs[i] == detected.beatTimesMs[i]);
    REQUIRE (dynamic.downbeatFlags.size() == detected.downbeatFlags.size());
    for (int i = 0; i < detected.downbeatFlags.size(); ++i)
        REQUIRE (dynamic.downbeatFlags[i] == detected.downbeatFlags[i]);

    requireGridUnchanged (before, detected);
}

TEST_CASE ("makeDynamicGrid rejeita detected invalido", "[BeatGrid]")
{
    BeatGrid invalid{};
    REQUIRE (! makeDynamicGrid (invalid).isValid());
}

TEST_CASE ("nudgeGrid desloca todos os beats e o primeiro downbeat sem mover relativo", "[BeatGrid]")
{
    auto grid = makeLinearReferenceGrid();
    grid.source = BeatGridSource::detected;

    nudgeGrid (grid, 10);

    REQUIRE (grid.isValid());
    REQUIRE (grid.source == BeatGridSource::userEdited);
    REQUIRE (grid.beatTimesMs[0] == 10);
    REQUIRE (grid.beatTimesMs[1] == 510);
    REQUIRE (grid.beatTimesMs[2] == 1010);
    REQUIRE (grid.beatTimesMs[3] == 1510);
    REQUIRE (grid.beatTimesMs[4] == 2010);
    REQUIRE (grid.firstDownbeatMs == 10);
    REQUIRE (grid.gridOffsetMs == 10);
    // diferenca entre batidas inalterada
    REQUIRE (grid.beatTimesMs[1] - grid.beatTimesMs[0] == 500);
    REQUIRE (grid.beatTimesMs[4] - grid.beatTimesMs[0] == 2000);

    // nudge negativo valido
    nudgeGrid (grid, -10);
    REQUIRE (grid.beatTimesMs[0] == 0);
    REQUIRE (grid.beatTimesMs[4] == 2000);
    REQUIRE (grid.firstDownbeatMs == 0);
    REQUIRE (grid.gridOffsetMs == 0);
}

TEST_CASE ("nudgeGrid que tornaria um tempo negativo e rejeitado sem mutacao parcial", "[BeatGrid]")
{
    auto grid = makeLinearReferenceGrid();
    const auto before = grid;

    // -1 ms faz o primeiro beat (0) ficar negativo -> rejeitado
    nudgeGrid (grid, -1);
    requireGridUnchanged (before, grid);
    REQUIRE (grid.source == BeatGridSource::detected); // nao virou userEdited
}

TEST_CASE ("shiftDownbeat move a fase das flags sem alterar timestamps", "[BeatGrid]")
{
    auto grid = makeLinearReferenceGrid(); // downbeat no indice 0
    grid.source = BeatGridSource::detected;

    shiftDownbeat (grid, +1);
    REQUIRE (grid.source == BeatGridSource::userEdited);
    // timestamps inalterados
    REQUIRE (grid.beatTimesMs[0] == 0);
    REQUIRE (grid.beatTimesMs[4] == 2000);
    // fase deslocou: downbate agora no indice 1 (p=1)
    REQUIRE (grid.downbeatFlags[0] == false);
    REQUIRE (grid.downbeatFlags[1] == true);
    REQUIRE (grid.downbeatFlags[2] == false);
    REQUIRE (grid.downbeatFlags[3] == false);
    REQUIRE (grid.downbeatFlags[4] == false);
    REQUIRE (grid.firstDownbeatMs == 500); // primeiro downbeat visivel
    REQUIRE (grid.downbeatShiftBeats == 1);

    shiftDownbeat (grid, -1);
    // volta ao original
    REQUIRE (grid.downbeatFlags[0] == true);
    REQUIRE (grid.downbeatFlags[1] == false);
    REQUIRE (grid.firstDownbeatMs == 0);
    REQUIRE (grid.downbeatShiftBeats == 0);
    REQUIRE (grid.beatTimesMs[0] == 0);
    REQUIRE (grid.beatTimesMs[4] == 2000);
}

TEST_CASE ("shiftDownbeat fora do intervalo [-127,127] e no-op", "[BeatGrid]")
{
    auto grid = makeLinearReferenceGrid();
    grid.downbeatShiftBeats = 127;

    shiftDownbeat (grid, +1); // 127 + 1 = 128 -> fora do intervalo, no-op
    REQUIRE (grid.downbeatShiftBeats == 127);
    REQUIRE (grid.downbeatFlags[0] == true); // inalterado
    REQUIRE (grid.source == BeatGridSource::detected); // nao virou userEdited
}

TEST_CASE ("shiftDownbeat sem downbeat eh no-op", "[BeatGrid]")
{
    auto grid = makeLinearReferenceGrid();
    grid.downbeatFlags.clear();
    grid.downbeatFlags.addArray ({ false, false, false, false, false });
    REQUIRE (grid.isValid()); // flags count matches, no requirement that a downbeat exists

    const auto before = grid;
    shiftDownbeat (grid, +1);
    requireGridUnchanged (before, grid);
}

TEST_CASE ("setDownbeat escolhe o batida mais proximo e desloca a fase", "[BeatGrid]")
{
    auto grid = makeLinearReferenceGrid(); // downbeat no indice 0 (time 0)
    grid.source = BeatGridSource::detected;

    setDownbeat (grid, 1200); // mais perto do indice 2 (1000, diff 200) que do 3 (1500, diff 300)
    REQUIRE (grid.source == BeatGridSource::userEdited);
    REQUIRE (grid.beatTimesMs[0] == 0); // timestamps inalterados
    REQUIRE (grid.beatTimesMs[4] == 2000);
    // indice 2 -> pNew = 2, downbate no indice 2
    REQUIRE (grid.downbeatFlags[0] == false);
    REQUIRE (grid.downbeatFlags[1] == false);
    REQUIRE (grid.downbeatFlags[2] == true);
    REQUIRE (grid.downbeatFlags[3] == false);
    REQUIRE (grid.downbeatFlags[4] == false);
    REQUIRE (grid.firstDownbeatMs == 1000);

    setDownbeat (grid, 750); // empate entre indice 1 (500, diff 250) e 2 (1000, diff 250) -> anterior (indice 1)
    REQUIRE (grid.downbeatFlags[1] == true);
    REQUIRE (grid.downbeatFlags[2] == false);
    REQUIRE (grid.firstDownbeatMs == 500);
}

TEST_CASE ("setDownbeat marca userEdited mesmo quando alvo ja e downbeat", "[BeatGrid]")
{
    auto grid = makeLinearReferenceGrid(); // downbeat ja no indice 0
    grid.source = BeatGridSource::detected;

    setDownbeat (grid, 0); // alvo ja e downbeat
    REQUIRE (grid.source == BeatGridSource::userEdited);
    REQUIRE (grid.beatTimesMs[0] == 0); // timestamps inalterados
}

TEST_CASE ("setDownbeat sem downbeat atual estabelece o alvo como fase", "[BeatGrid]")
{
    auto grid = makeLinearReferenceGrid();
    grid.downbeatFlags.clear();
    grid.downbeatFlags.addArray ({ false, false, false, false, false });
    grid.source = BeatGridSource::detected;

    setDownbeat (grid, 1000); // indice 2
    REQUIRE (grid.source == BeatGridSource::userEdited);
    REQUIRE (grid.downbeatFlags[2] == true);
    REQUIRE (grid.beatTimesMs[0] == 0); // timestamps inalterados
}

TEST_CASE ("doubleBpm em Linear reconstrói no novo BPM preservando ancora e cobertura", "[BeatGrid]")
{
    auto grid = makeLinearReferenceGrid(); // bpm 120, beats 0..2000 de 500 em 500
    grid.source = BeatGridSource::detected;

    doubleBpm (grid);

    REQUIRE (grid.isValid());
    REQUIRE (grid.mode == BeatGridMode::linear);
    REQUIRE (grid.bpm == Catch::Approx (240.0));
    REQUIRE (grid.source == BeatGridSource::userEdited);
    REQUIRE (grid.firstDownbeatMs == 0); // ancora preservada
    // periodo 250 ms, cobertura [0, 2000]: 0, 250, 500, ..., 2000 (9 batidas)
    REQUIRE (grid.beatTimesMs.size() == 9);
    REQUIRE (grid.beatTimesMs[0] == 0);
    REQUIRE (grid.beatTimesMs[1] == 250);
    REQUIRE (grid.beatTimesMs[2] == 500);
    REQUIRE (grid.beatTimesMs[8] == 2000);
    // downbates k congruente 0 mod 4: indices 0, 4, 8
    REQUIRE (grid.downbeatFlags[0] == true);
    REQUIRE (grid.downbeatFlags[4] == true);
    REQUIRE (grid.downbeatFlags[8] == true);
}

TEST_CASE ("halfBpm em Linear reconstrói no novo BPM preservando ancora e cobertura", "[BeatGrid]")
{
    auto grid = makeLinearReferenceGrid(); // bpm 120
    grid.source = BeatGridSource::detected;

    halfBpm (grid);

    REQUIRE (grid.isValid());
    REQUIRE (grid.bpm == Catch::Approx (60.0));
    REQUIRE (grid.source == BeatGridSource::userEdited);
    REQUIRE (grid.firstDownbeatMs == 0);
    // periodo 1000 ms, cobertura [0, 2000]: 0, 1000, 2000 (3 batidas)
    REQUIRE (grid.beatTimesMs.size() == 3);
    REQUIRE (grid.beatTimesMs[0] == 0);
    REQUIRE (grid.beatTimesMs[1] == 1000);
    REQUIRE (grid.beatTimesMs[2] == 2000);
    REQUIRE (grid.downbeatFlags[0] == true);
    REQUIRE (grid.downbeatFlags[1] == false);
    REQUIRE (grid.downbeatFlags[2] == false);
}

TEST_CASE ("doubleBpm e halfBpm em Dynamic sao no-op (nao corrompem ML)", "[BeatGrid]")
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
    const auto before = grid;

    doubleBpm (grid);
    requireGridUnchanged (before, grid);
    REQUIRE (grid.mode == BeatGridMode::dynamic);
    REQUIRE (grid.source == BeatGridSource::userEdited);

    halfBpm (grid);
    requireGridUnchanged (before, grid);
}

TEST_CASE ("round-trip DJBG apos cada operacao DJUCED", "[BeatGrid]")
{
    auto grid = makeLinearReferenceGrid();
    nudgeGrid (grid, 7);
    {
        auto blob = encodeBeatGrid (grid);
        BeatGrid decoded{};
        REQUIRE (decodeBeatGrid (blob, decoded));
        requireSameGrid (grid, decoded);
    }

    shiftDownbeat (grid, +2);
    {
        auto blob = encodeBeatGrid (grid);
        BeatGrid decoded{};
        REQUIRE (decodeBeatGrid (blob, decoded));
        requireSameGrid (grid, decoded);
    }

    setDownbeat (grid, 1500);
    {
        auto blob = encodeBeatGrid (grid);
        BeatGrid decoded{};
        REQUIRE (decodeBeatGrid (blob, decoded));
        requireSameGrid (grid, decoded);
    }

    auto linear = makeLinearReferenceGrid();
    doubleBpm (linear);
    {
        auto blob = encodeBeatGrid (linear);
        BeatGrid decoded{};
        REQUIRE (decodeBeatGrid (blob, decoded));
        requireSameGrid (linear, decoded);
    }
}

//==============================================================================
// O BEAT JUMP tem de consultar a GRADE.
//
// O defeito que este teste fixa: o beat jump saltava `fraccao * 60/BPM` —
// o BPM NOMINAL. Numa grade dinamica (os marcadores reais da faixa), o BPM
// nominal nao diz onde estao as batidas: o salto aterrava ENTRE batidas.
//
// O rekordbox salta de beat em beat SOBRE A GRADE
// (`FormattedBeatGrid::getSamplePosBeyondBeats`, §3 do relatorio RE), e
// `CuePoint::isOnBeatGrid` e' a base da quantizacao.
//
// O que se fixa:
//
//   1. Um salto INTEIRO cai num MARCADOR da grade — nunca entre marcadores.
//
//   2. Um salto de MEIA batida cai a meio de dois marcadores.
//
//   3. Numa grade NAO UNIFORME (o BPM muda ao longo da faixa), o salto segue
//      os MARCADORES, nao o BPM nominal. E' a propriedade que distingue a
//      grade do BPM.
//
//   4. O salto para TRAS volta um marcador.
//
//   5. Um alvo fora da grade nao e' valido — o chamador decide o que fazer.
//==============================================================================

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include "BeatGrid.h"

#include <cmath>

using Catch::Approx;

namespace
{
    // Grade uniforme de 120 BPM: batidas a cada 500 ms.
    BeatGrid gradeUniforme (double bpm = 120.0)
    {
        BeatGrid grid;
        grid.mode = BeatGridMode::dynamic;
        grid.source = BeatGridSource::detected;
        grid.bpm = bpm;
        grid.confidence = 1.0;
        grid.firstDownbeatMs = 0;

        for (int i = 0; i < 40; ++i)
        {
            grid.beatTimesMs.add (static_cast<juce::int64> (i * 500));
            grid.downbeatFlags.add (i % 4 == 0);
        }

        return grid;
    }

    // Grade NAO UNIFORME: o tempo acelera. As batidas estao em 0, 500, 1000,
    // 1400, 1800, 2200... ms — o BPM nominal (120) NAO serve para prever
    // onde esta a batida seguinte.
    BeatGrid gradeAcelerando()
    {
        BeatGrid grid;
        grid.mode = BeatGridMode::dynamic;
        grid.source = BeatGridSource::detected;
        grid.bpm = 120.0;
        grid.confidence = 1.0;
        grid.firstDownbeatMs = 0;

        const int times[] = { 0, 500, 1000, 1400, 1800, 2200, 2600, 3000,
                              3400, 3800, 4200, 4600 };
        for (auto t : times)
        {
            grid.beatTimesMs.add (static_cast<juce::int64> (t));
            grid.downbeatFlags.add (false);
        }

        return grid;
    }
}

//==============================================================================
TEST_CASE ("BeatGrid: o beat jump inteiro cai num marcador da grade",
           "[BeatGrid][BeatJump]")
{
    const auto grid = gradeUniforme();

    // Da posicao 1,60 s (dentro do beat das 1,50 s), um salto de +1 batida
    // cai no marcador das 2,00 s — nao em 1,60 + 0,5 = 2,10 s.
    const auto t = jumpTarget (grid, 1.60, 1.0);
    REQUIRE (t.valid);
    REQUIRE (t.targetSeconds == Approx (2.0).margin (1.0e-9));

    // E para tras: de 1,60 s, -1 batida cai no marcador das 1,00 s.
    const auto b = jumpTarget (grid, 1.60, -1.0);
    REQUIRE (b.valid);
    REQUIRE (b.targetSeconds == Approx (1.0).margin (1.0e-9));
}

//==============================================================================
TEST_CASE ("BeatGrid: o beat jump de meia batida cai a meio de dois marcadores",
           "[BeatGrid][BeatJump]")
{
    const auto grid = gradeUniforme();

    // De 1,60 s, +1/2 batida: o meio entre os marcadores das 1,50 s e das
    // 2,00 s = 1,75 s.
    const auto t = jumpTarget (grid, 1.60, 0.5);
    REQUIRE (t.valid);
    REQUIRE (t.targetSeconds == Approx (1.75).margin (1.0e-9));

    // De 1,60 s, -1/2 batida: o meio entre as 1,00 s e as 1,50 s = 1,25 s.
    const auto b = jumpTarget (grid, 1.60, -0.5);
    REQUIRE (b.valid);
    REQUIRE (b.targetSeconds == Approx (1.25).margin (1.0e-9));
}

//==============================================================================
TEST_CASE ("BeatGrid: numa grade nao uniforme o salto segue os marcadores",
           "[BeatGrid][BeatJump]")
{
    const auto grid = gradeAcelerando();

    // De 1,60 s (dentro do beat das 1,40 s), +1 batida cai no marcador das
    // 1,80 s. Com o BPM NOMINAL (120 -> 0,5 s) sairia 2,10 s — que nao e' um
    // marcador, e onde nao ha nada.
    const auto t = jumpTarget (grid, 1.60, 1.0);
    REQUIRE (t.valid);
    REQUIRE (t.targetSeconds == Approx (1.80).margin (1.0e-9));

    // O alvo tem de ser um MARCADOR da grade, sempre.
    for (int i = 0; i + 1 < grid.beatTimesMs.size(); ++i)
    {
        const auto marker = static_cast<double> (grid.beatTimesMs.getUnchecked (i)) / 1000.0;
        const auto j = jumpTarget (grid, marker + 0.05, 1.0);
        REQUIRE (j.valid);
        REQUIRE (j.targetSeconds == Approx (
            static_cast<double> (grid.beatTimesMs.getUnchecked (i + 1)) / 1000.0).margin (1.0e-9));
    }
}

//==============================================================================
TEST_CASE ("BeatGrid: o beat jump de varias batidas salta varios marcadores",
           "[BeatGrid][BeatJump]")
{
    const auto grid = gradeUniforme();

    // De 1,60 s, +4 batidas: das 1,50 s para as 3,50 s.
    const auto t = jumpTarget (grid, 1.60, 4.0);
    REQUIRE (t.valid);
    REQUIRE (t.targetSeconds == Approx (3.50).margin (1.0e-9));

    // E para tras: das 1,50 s para as 500 ms (-2 batidas).
    const auto b = jumpTarget (grid, 1.60, -2.0);
    REQUIRE (b.valid);
    REQUIRE (b.targetSeconds == Approx (0.50).margin (1.0e-9));

    // -4 a partir daqui cairia ANTES do primeiro marcador: nao ha grade para
    // onde ir, e o resultado e' invalido (ver o caso "fora da grade").
    const auto antes = jumpTarget (grid, 1.60, -4.0);
    REQUIRE_FALSE (antes.valid);
}

//==============================================================================
TEST_CASE ("BeatGrid: um alvo fora da grade nao e' valido", "[BeatGrid][BeatJump]")
{
    const auto grid = gradeUniforme();

    // Da ultima batida, +4 nao tem onde cair.
    const auto t = jumpTarget (grid, 19.60, 4.0);
    REQUIRE_FALSE (t.valid);

    // Antes da primeira batida, nao ha grade nenhuma.
    const auto b = jumpTarget (grid, 0.0, -1.0);
    REQUIRE_FALSE (b.valid);

    // Sem grade, tambem nao.
    const auto sem = jumpTarget (BeatGrid(), 1.0, 1.0);
    REQUIRE_FALSE (sem.valid);
}

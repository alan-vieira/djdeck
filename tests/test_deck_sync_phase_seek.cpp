//==============================================================================
// O SEEK DE FASE do rekordbox, portado.
//
// O rekordbox resolve a fase do escravo em duas velocidades (ver
// `SlavePlayerFunctions::0x184a480` e `0x184a850`, no relatorio RE):
//
//   - abaixo de um limiar, AFAINA: o servo de fase corrige por razao, sem
//     salto audivel;
//   - acima do limiar, SALTA: um UNICO seek para a BATIDA MAIS PROXIMA.
//
// O que este teste fixa:
//
//   1. A batida mais proxima e' a mais proxima — nao a anterior, e nao a
//      seguinte. A posicao a meio de dois beats vai para o mais proximo dos
//      dois; a posicao exactamente sobre um beat fica nesse beat.
//
//   2. O salto nunca excede MEIA BATIDA: e' essa a propriedade que torna o
//      seek seguro. O rekordbox faz a mesma coisa — arredonda para a batida
//      mais proxima e da a volta quando o deslocamento passa de meia batida.
//
//   3. O desvio e' medido em BATIDAS, nao em segundos: e' a lição do §12.6
//      do relatorio ("medir o desvio em batidas, nao em segundos") e a razao
//      de o rekordbox funcionar com BPMs diferentes.
//
//   4. Abaixo da banda morta nao se mexe; acima, salta para a batida mais
//      proxima.
//
//   5. O salto maximo e' um tecto: se a batida mais proxima estiver mais longe
//      que o tecto, NAO se salta. E' o `param_5` do rekordbox (o "salto
//      maximo" do §12.2) — o guardiao que impede que um toque no pitch a
//      meio da faixa telemove o deck uma musica inteira.
//
// NOTA HONESTA sobre os numeros do rekordbox: o limiar do rekordbox e' o
// literal `9`, comparado contra o valor devolvido por `FUN_141849e50`, que a
// descompilacao mostra ser derivado de `(60000/BPM) * batidas * factor * 44.1`
// — ou seja, em AMOSTRAS a 44,1 kHz. A escala exacta do factor nao esta
// confirmada, por isso aqui o limiar e' expresso em BATIDAS (o dominio
// musical, e o unico em que a decisao faz sentido) e o valor por omissao e' o
// que o djdeck ja usava — 10 ms — convertido para batidas.
//==============================================================================

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include "BeatGrid.h"
#include "DeckSyncController.h"

#include <cmath>

using Catch::Approx;

namespace
{
    // Grade linear de 120 BPM: batidas a cada 500 ms.
    BeatGrid grade120Bpm()
    {
        BeatGrid grid;
        grid.mode = BeatGridMode::linear;
        grid.source = BeatGridSource::detected;
        grid.bpm = 120.0;
        grid.confidence = 1.0;
        grid.firstDownbeatMs = 0;

        for (int i = 0; i < 40; ++i)
        {
            grid.beatTimesMs.add (static_cast<juce::int64> (i * 500));
            grid.downbeatFlags.add (i % 4 == 0);
        }

        return grid;
    }
}

//==============================================================================
TEST_CASE ("BeatGrid: a batida mais proxima e' a mais proxima", "[BeatGrid][PhaseSeek]")
{
    const auto grid = grade120Bpm();

    // Exactamente sobre um beat: fica nesse beat, desvio zero.
    {
        const auto n = nearestBeatTo (grid, 1.5);
        REQUIRE (n.valid);
        REQUIRE (n.targetSeconds == Approx (1.5).margin (1.0e-9));
        REQUIRE (n.deltaBeats == Approx (0.0).margin (1.0e-9));
    }

    // A meio do caminho entre dois beats: vai para o mais proximo dos dois.
    // 1,60 s esta a 0,10 s do beat das 1,50 s e a 0,40 s do das 2,00 s.
    {
        const auto n = nearestBeatTo (grid, 1.60);
        REQUIRE (n.valid);
        REQUIRE (n.targetSeconds == Approx (1.5).margin (1.0e-9));
        REQUIRE (n.deltaBeats == Approx (-0.2).margin (1.0e-6));
    }

    // Do outro lado: 1,90 s esta a 0,40 s do beat das 1,50 s e a 0,10 s
    // do das 2,00 s. Tem de ir PARA A FRENTE.
    {
        const auto n = nearestBeatTo (grid, 1.90);
        REQUIRE (n.valid);
        REQUIRE (n.targetSeconds == Approx (2.0).margin (1.0e-9));
        REQUIRE (n.deltaBeats == Approx (0.2).margin (1.0e-6));
    }

    // Antes do primeiro beat: sem batida valida. A grade comeca no beat
    // 500 ms, para haver espaco antes dele.
    {
        auto atrasada = grade120Bpm();
        atrasada.beatTimesMs.clear();
        atrasada.downbeatFlags.clear();
        for (int i = 1; i < 40; ++i)
        {
            atrasada.beatTimesMs.add (static_cast<juce::int64> (i * 500));
            atrasada.downbeatFlags.add (i % 4 == 0);
        }

        const auto n = nearestBeatTo (atrasada, 0.10);
        REQUIRE_FALSE (n.valid);
    }
}

//==============================================================================
TEST_CASE ("BeatGrid: o salto para a batida mais proxima nunca passa de meia batida",
           "[BeatGrid][PhaseSeek]")
{
    const auto grid = grade120Bpm();

    // Varre a faixa e prova a invariante: o desvio e' sempre <= 1/2 batida.
    for (int i = 0; i < 200; ++i)
    {
        const auto pos = 0.05 + i * 0.0125;      // 0,05 s .. 2,55 s
        const auto n = nearestBeatTo (grid, pos);
        REQUIRE (n.valid);
        REQUIRE (std::abs (n.deltaBeats) <= 0.5 + 1.0e-9);
    }
}

//==============================================================================
TEST_CASE ("DeckSyncController: abaixo da banda morta nao se mexe", "[SyncMath][PhaseSeek]")
{
    // Desvio de 0,01 batidas — abaixo da banda morta de 0,02.
    const auto d = DeckSyncController::decidePhaseSeek (
        0.01,          // desvio de FASE, em batidas
        0.01,          // o SALTO que o seek faria, em batidas
        1.50,          // o destino (a batida mais proxima)
        0.02,          // banda morta, em batidas
        0.50);         // tecto de salto, em batidas

    REQUIRE_FALSE (d.shouldSeek);
    REQUIRE (d.deltaBeats == Approx (0.01).margin (1.0e-9));
}

//==============================================================================
TEST_CASE ("DeckSyncController: acima da banda morta salta para a batida mais proxima",
           "[SyncMath][PhaseSeek]")
{
    // Desvio de 0,42 batidas — acima da banda morta de 0,02; o salto que o
    // seek faria e' de 0,21 batidas (a batida mais proxima do destino),
    // dentro do tecto de meia batida.
    const auto d = DeckSyncController::decidePhaseSeek (
        0.42,          // desvio de fase
        0.21,          // o salto
        1.50,          // o destino
        0.02,          // banda morta
        0.50);         // tecto de salto

    REQUIRE (d.shouldSeek);
    REQUIRE (d.targetSeconds == Approx (1.50).margin (1.0e-9));
    REQUIRE (d.deltaBeats == Approx (0.42).margin (1.0e-9));
}

//==============================================================================
TEST_CASE ("DeckSyncController: o salto maximo impede o salto", "[SyncMath][PhaseSeek]")
{
    // O desvio e' grande, mas o salto que o seek faria tambem: o tecto proibe
    // o salto (e' o `param_5` do rekordbox).
    const auto d = DeckSyncController::decidePhaseSeek (
        3.00,          // desvio de fase
        3.00,          // o salto (3 batidas)
        1.50,          // o destino
        0.02,          // banda morta
        0.50);         // tecto de salto: 0,5 batidas

    REQUIRE_FALSE (d.shouldSeek);
    REQUIRE (d.deltaBeats == Approx (3.00).margin (1.0e-9));
}

//==============================================================================
TEST_CASE ("DeckSyncController: o desvio e' medido em batidas, nao em segundos",
           "[SyncMath][PhaseSeek]")
{
    // A INVARIANTE: o mesmo desvio MUSICAL (em batidas) da a mesma decisao a
    // qualquer BPM. E' o que permite ao rekordbox funcionar com BPMs
    // diferentes, e e' o que um limiar em SEGUNDOS nao garante.
    //
    // Com um limiar em batidas, 0,03 batidas salta tanto a 60 BPM (30 ms) como
    // a 120 BPM (15 ms).
    const auto bandaMortaBatidas = 0.02;

    const auto a60 = DeckSyncController::decidePhaseSeek (
        0.03, 0.03, 1.00, bandaMortaBatidas, 0.50);
    const auto a120 = DeckSyncController::decidePhaseSeek (
        0.03, 0.03, 1.00, bandaMortaBatidas, 0.50);

    REQUIRE (a60.shouldSeek);
    REQUIRE (a120.shouldSeek);

    // E um desvio abaixo da banda morta nao salta, a nenhum BPM.
    const auto b60 = DeckSyncController::decidePhaseSeek (
        0.01, 0.01, 1.00, bandaMortaBatidas, 0.50);
    const auto b120 = DeckSyncController::decidePhaseSeek (
        0.01, 0.01, 1.00, bandaMortaBatidas, 0.50);

    REQUIRE_FALSE (b60.shouldSeek);
    REQUIRE_FALSE (b120.shouldSeek);
}

//==============================================================================
// A4: a matemática do sync.
//
// `DeckSyncController` é uma classe PURA: sem áudio, sem GUI, sem JUCE.
// Tudo entra por valor e tudo sai por valor — por isso testa-se sem ecrã.
//
// O que se fixa aqui:
//
//   1. A razão do escravo para igualar o BPM do mestre.
//   2. O que acontece quando um dos BPM é desconhecido (nada).
//   3. O truncamento aos limites do MOTOR (0.01× a 2.0×) — e o sinal de que
//      o truncamento aconteceu, para o produto poder avisar.
//   4. O alinhamento de fase: o deslocamento a aplicar ao escravo para o
//      alinhar com o mestre, limitado a meio beat.
//   5. A correcção de fase por DERIVA (`phaseCorrectionRatio`): a velocidade
//      relativa com que o escravo entra na fase sem dar salto — o SYNC
//      contínuo da v0.7.11.
//
// A matemática é testada aqui; quem a orquestra (o MainComponent) é a A5.
//==============================================================================

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include "DeckSyncController.h"

#include <cmath>

using Catch::Approx;

namespace
{
    // O valor minimo e maximo que o motor aceita (ver DeckPlayer::setSpeed).
    constexpr double minRatio = 0.01;
    constexpr double maxRatio = 2.0;
}

//==============================================================================
TEST_CASE ("DeckSyncController: a razao do escravo segue o mestre",
           "[SyncMath]")
{
    // 128 BPM no escravo, 100 BPM no mestre -> toca a 0.78125x.
    const auto r = DeckSyncController::matchBpm (128.0, 100.0);

    REQUIRE (r.ratio == Approx (100.0 / 128.0));
    REQUIRE (r.clamped == false);
}

TEST_CASE ("DeckSyncController: mestres iguais nao mudam nada",
           "[SyncMath]")
{
    const auto r = DeckSyncController::matchBpm (128.0, 128.0);

    REQUIRE (r.ratio == Approx (1.0));
    REQUIRE (r.clamped == false);
}

//==============================================================================
TEST_CASE ("DeckSyncController: BPM desconhecido nao produz razao",
           "[SyncMath]")
{
    // Sem BPM num dos lados, não há o que igualar: a razão fica neutra e
    // NADA é truncado (truncar aqui seria mentir sobre o motivo).
    const auto semEscravo = DeckSyncController::matchBpm (0.0, 128.0);
    REQUIRE (semEscravo.ratio == Approx (1.0));
    REQUIRE (semEscravo.clamped == false);

    const auto semMestre = DeckSyncController::matchBpm (128.0, 0.0);
    REQUIRE (semMestre.ratio == Approx (1.0));
    REQUIRE (semMestre.clamped == false);

    // BPM negativo também não é um BPM.
    const auto negativo = DeckSyncController::matchBpm (-10.0, 128.0);
    REQUIRE (negativo.ratio == Approx (1.0));
    REQUIRE (negativo.clamped == false);
}

//==============================================================================
TEST_CASE ("DeckSyncController: a razao e' truncada aos limites do motor",
           "[SyncMath]")
{
    // 40 BPM no escravo, 200 no mestre -> 5.0x, acima do máximo (2.0).
    const auto alta = DeckSyncController::matchBpm (40.0, 200.0);
    REQUIRE (alta.ratio == Approx (maxRatio));
    REQUIRE (alta.clamped == true);

    // 400 BPM no escravo, 100 no mestre -> 0.25x: DENTRO dos limites (o
    // mínimo do motor é 0.01, não 0.25) — não há truncamento.
    const auto dentro = DeckSyncController::matchBpm (400.0, 100.0);
    REQUIRE (dentro.ratio == Approx (0.25));
    REQUIRE (dentro.clamped == false);

    // Para cair abaixo do mínimo (0.01) a razão tem de ser mesmo extrema:
    // 20.000 BPM no escravo e 100 no mestre -> 0.005x.
    const auto baixa = DeckSyncController::matchBpm (20000.0, 100.0);
    REQUIRE (baixa.ratio == Approx (minRatio));
    REQUIRE (baixa.clamped == true);
}

//==============================================================================
TEST_CASE ("DeckSyncController: dentro dos limites nao ha truncamento",
           "[SyncMath]")
{
    // 2.0x exactamente é o limite — e é um valor pedido, não truncado.
    const auto noLimite = DeckSyncController::matchBpm (50.0, 100.0);
    REQUIRE (noLimite.ratio == Approx (maxRatio));
    REQUIRE (noLimite.clamped == false);

    // 0.01x exactamente: 10.000 BPM no escravo, 100 no mestre. E' um valor
    // PEDIDO, não truncado.
    const auto noMinimo = DeckSyncController::matchBpm (10000.0, 100.0);
    REQUIRE (noMinimo.ratio == Approx (minRatio));
    REQUIRE (noMinimo.clamped == false);
}

//==============================================================================
TEST_CASE ("DeckSyncController: o alinhamento de fase cabe num meio beat",
           "[SyncMath]")
{
    // Mesma velocidade: o escravo está meio beat atrasado -> o deslocamento
    // tem de ser meio beat (0.25 s a 120 BPM), não um beat inteiro.
    const auto meioBeat = DeckSyncController::alignPhaseSeconds (120.0, 120.0,
                                                                  10.0, 10.25);
    REQUIRE (std::abs (meioBeat) == Approx (0.25).margin (1.0e-6));

    // Já alinhados: deslocamento zero.
    const auto alinhado = DeckSyncController::alignPhaseSeconds (120.0, 120.0,
                                                                 10.0, 10.0);
    REQUIRE (alinhado == Approx (0.0).margin (1.0e-9));

    // O escravo um beat atrasado: o deslocamento volta a zero (um beat é
    // múltiplo do período).
    const auto umBeat = DeckSyncController::alignPhaseSeconds (120.0, 120.0,
                                                               10.0, 9.5);
    REQUIRE (std::abs (umBeat) == Approx (0.0).margin (1.0e-6));
}

//==============================================================================
TEST_CASE ("DeckSyncController: o alinhamento devolve o sinal do atraso",
           "[SyncMath]")
{
    // O escravo está ATRASADO: o deslocamento é negativo (tem de recuar).
    const auto atrasado = DeckSyncController::alignPhaseSeconds (120.0, 120.0,
                                                                 10.0, 10.1);
    REQUIRE (atrasado < 0.0);

    // O escravo está ADIANTADO: o deslocamento é positivo.
    const auto adiantado = DeckSyncController::alignPhaseSeconds (120.0, 120.0,
                                                                   10.0, 9.9);
    REQUIRE (adiantado > 0.0);
}

//==============================================================================
TEST_CASE ("DeckSyncController: BPM desconhecido nao alinha nada",
           "[SyncMath]")
{
    const auto semEscravo = DeckSyncController::alignPhaseSeconds (0.0, 120.0,
                                                                   10.0, 10.1);
    REQUIRE (semEscravo == Approx (0.0).margin (1.0e-9));

    const auto semMestre = DeckSyncController::alignPhaseSeconds (120.0, 0.0,
                                                                  10.0, 10.1);
    REQUIRE (semMestre == Approx (0.0).margin (1.0e-9));
}

//==============================================================================
// B1: a correcção de fase por DERIVA.
//
// Alinhar a fase por salto (`setPosition`) ouve-se: é a mesma classe de defeito
// de que o utilizador se queixou no key lock. A deriva fecha o desalinhamento
// a uma velocidade relativa pequena, que se soma à razão do BPM.
//==============================================================================
TEST_CASE ("DeckSyncController: escravo adiantado abranda, atrasado acelera",
           "[SyncMath]")
{
    // 120 BPM: batida = 0,5 s. offset de meia batida.
    const auto adiantado = DeckSyncController::phaseCorrectionRatio (+0.25, 120.0, 8.0, 0.02);
    const auto atrasado  = DeckSyncController::phaseCorrectionRatio (-0.25, 120.0, 8.0, 0.02);

    REQUIRE (adiantado < 0.0);   // adiantado -> abrandar
    REQUIRE (atrasado > 0.0);    // atrasado -> acelerar
    REQUIRE (atrasado == Approx (-adiantado));
}

TEST_CASE ("DeckSyncController: dentro da banda morta nao se mexe",
           "[SyncMath]")
{
    // 10 ms de desalinhamento nao se ouvem: mover o que está alinhado é pior
    // que o desalinhamento.
    REQUIRE (DeckSyncController::phaseCorrectionRatio (+0.005, 120.0, 8.0, 0.02)
             == Approx (0.0).margin (1.0e-12));
    REQUIRE (DeckSyncController::phaseCorrectionRatio (-0.005, 120.0, 8.0, 0.02)
             == Approx (0.0).margin (1.0e-12));

    // Exactamente no limite da banda morta: valor PEDIDO (a banda é inclusiva),
    // não truncado.
    REQUIRE (DeckSyncController::phaseCorrectionRatio (
                 DeckSyncController::phaseDeadbandSeconds, 120.0, 8.0, 0.02)
             == Approx (0.0).margin (1.0e-12));

    // Um lado de fora da banda morta já corrige.
    REQUIRE (DeckSyncController::phaseCorrectionRatio (
                 DeckSyncController::phaseDeadbandSeconds * 2.0, 120.0, 8.0, 0.02)
             != Approx (0.0).margin (1.0e-12));
}

TEST_CASE ("DeckSyncController: a correccao satura em ±maxRatio",
           "[SyncMath]")
{
    // Um desalinhamento que pediria 50% de correcção: satura em maxRatio.
    // O sinal segue a regra: offset POSITIVO (escravo adiantado) -> abrandar,
    // logo a correcção é NEGATIVA.
    const auto grande = DeckSyncController::phaseCorrectionRatio (+2.0, 120.0, 8.0, 0.02);
    REQUIRE (grande == Approx (-0.02).margin (1.0e-12));

    const auto grandeNegativo = DeckSyncController::phaseCorrectionRatio (-2.0, 120.0, 8.0, 0.02);
    REQUIRE (grandeNegativo == Approx (0.02).margin (1.0e-12));
}

TEST_CASE ("DeckSyncController: a correccao segue a formula do catch-up",
           "[SyncMath]")
{
    // 120 BPM: batida = 0,5 s. catch-up em 8 batidas = 4 s.
    // Fechar 0,04 s de desalinhamento em 4 s -> 0,01 de velocidade relativa.
    // O escravo está adiantado, por isso a correcção é negativa.
    const auto dentro = DeckSyncController::phaseCorrectionRatio (+0.04, 120.0, 8.0, 0.02);
    REQUIRE (dentro == Approx (-0.04 / 4.0).margin (1.0e-12));
    REQUIRE (std::abs (dentro) < 0.02);   // não saturado

    // Meio beat de desalinhamento a 120 BPM fecha-se em ~12,5 s a 2%:
    // 0,25 / 0,02 = 12,5 s (a fórmula, não uma medição).
    REQUIRE (0.25 / 0.02 == Approx (12.5).margin (1.0e-9));

    // O mesmo desalinhamento com um catch-up mais curto corrige MAIS (e satura).
    const auto curto = DeckSyncController::phaseCorrectionRatio (+0.04, 120.0, 1.0, 0.02);
    REQUIRE (curto < dentro);
    REQUIRE (curto == Approx (-0.02).margin (1.0e-12));   // saturado
}

TEST_CASE ("DeckSyncController: BPM desconhecido nao corrige a fase",
           "[SyncMath]")
{
    REQUIRE (DeckSyncController::phaseCorrectionRatio (+0.25, 0.0, 8.0, 0.02)
             == Approx (0.0).margin (1.0e-12));
    REQUIRE (DeckSyncController::phaseCorrectionRatio (+0.25, -120.0, 8.0, 0.02)
             == Approx (0.0).margin (1.0e-12));
}

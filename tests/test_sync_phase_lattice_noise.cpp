#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include "DeckSyncController.h"

#include <juce_core/juce_core.h>

using Catch::Approx;

//==============================================================================
// O SERVO E O RUIDO DA REDE DE MARCADORES.
//
// Os marcadores da grade vem da rede Beat This a 50 fps: um frame a cada
// 20 ms. A posicao audivel, essa, e' continua. A fraccao de batida medida
// contra um marcador quantificado carrega, por isso, um erro de serra:
//
//     fracção_medida = fraccao_verdadeira + (marcador - batida_verdadeira)/período
//
// onde o desvio do marcador salta +-10 ms (meia rede) a CADA batida. Em
// fracção de batida, a 126 BPM, isso vale +-2,1% — o DOBRO da banda morta
// do servo (1%).
//
// Consequência medida por esta simulação: com os dois decks PERFEITAMENTE
// alinhados (BPMs efectivos iguais, fase igual, zero erro real), o servo
// fica activo na maior parte dos ticks e a razão é reescrita sem parar —
// o "escravo ajusta a grade toda hora" do relato.
//==============================================================================

namespace
{
// O período, em segundos, de um BPM.
double periodOf (double bpm) { return 60.0 / bpm; }

// O marcador da grade: a batida real, quantificada na rede de 20 ms (o que
// `mlToBeatGrid` grava — frames inteiros a 50 fps).
double latticeMarker (double trueBeatSeconds, double lattice)
{
    return std::round (trueBeatSeconds / lattice) * lattice;
}

// A fracção medida por `beatPhaseAt` contra o marcador quantificado.
double measuredFraction (double audibleSeconds, double trueBeatSeconds,
                         double period, double lattice)
{
    const auto marker = latticeMarker (trueBeatSeconds, lattice);
    auto fraction = (audibleSeconds - marker) / period;
    fraction -= std::floor (fraction);        // wrap para [0,1)
    return fraction;
}
} // namespace

//==============================================================================
// O cenario do relato: sync ligado, BPMs efectivos iguais, fase alinhada.
// NÃO deve haver correcção nenhuma — e hoje há.
//
// O modelo tem de reproduzir o que a realidade impõe: as DUAS grades vêm de
// analises de faixas DIFERENTES, e por isso caem em fases diferentes da rede
// de 20 ms. O sync alinha-as em fase (os beats verdadeiros coincidem no tempo
// musical), mas os MARCADORES de cada uma assentam na rede de forma
// independente — e a fraccao medida de cada deck carrega o seu próprio desvio
// de arredondamento.
TEST_CASE ("Servo: com fase alinhada e BPMs iguais, o ruido da rede nao pode "
           "activar o servo",
           "[SyncMath][servo][ruido]")
{
    constexpr double bpm = 126.40;                       // o par da captura
    const auto period = periodOf (bpm);
    constexpr double lattice = 0.020;                     // 20 ms = 50 fps
    constexpr double tick = 1.0 / 60.0;                   // timer a 60 Hz

    // Fraction de batida avancada por tick (BPMs iguais nos dois decks).
    const auto advance = tick / period;

    // O mestre tem os beats ASSENTADOS na rede (desvio de arredondamento 0).
    // O escravo tem os beats 10 ms fora dela — como uma analise real, cujos
    // tempos de batida nao caem em multiplos de 20 ms por acaso.
    constexpr double slaveLatticePhase = 0.010;           // 10 ms = meia rede

    int ticksWithServoActive = 0;
    const int totalTicks = 60 * 20;                       // 20 s
    double largestFactor = 1.0;

    for (int t = 0; t < totalTicks; ++t)
    {
        // O instante musical — igual nos dois decks (o sync alinhou-os).
        const auto musicalTime = t * tick;

        // A batida ACTUAL de cada deck: a ultima batida real passada.
        const auto beatIndex = std::floor (musicalTime / period);

        // Batidas verdadeiras. O mestre na rede; o escravo deslocado 10 ms.
        const auto masterBeatTrue = beatIndex * period;
        const auto slaveBeatTrue  = beatIndex * period + slaveLatticePhase;

        const auto masterFraction = measuredFraction (musicalTime, masterBeatTrue, period, lattice);
        const auto slaveFraction  = measuredFraction (musicalTime, slaveBeatTrue, period, lattice);

        // O chamador passa o ruído: meia rede sobre o período local.
        const auto noiseBeats = 0.020 / period;   // rede completa

        const auto servo = DeckSyncController::phaseServoFactor (
                               masterFraction, slaveFraction, noiseBeats);

        if (servo.active)
            ++ticksWithServoActive;
        largestFactor = juce::jmax (largestFactor, servo.factor);
    }

    INFO ("servo activo em " << ticksWithServoActive << " de " << totalTicks
         << " ticks; maior factor " << largestFactor);

    // O relato: fica a ajustar toda hora. Com a fase alinhada, o servo deve
    // estar QUASE sempre inactivo — a banda morta cobre o ruido da rede.
    //
    // O limiar e' zero: com o ruido a subir a banda, NAO deve haver um unico
    // tick com o servo activo.
    REQUIRE (ticksWithServoActive == 0);
    REQUIRE (largestFactor == Approx (1.0));
}

//==============================================================================
// E o controlo que impede o fix preguiçoso: com a banda levantada, um erro
// REAL de fase ainda tem de ser corrigido. Se este falhar, a correcção
// "desligou" o servo em vez de o ensurdecer ao ruido.
TEST_CASE ("Servo: com a banda levantada, um erro real ainda fecha",
           "[SyncMath][servo][ruido]")
{
    constexpr double bpm = 126.40;
    const auto period = periodOf (bpm);
    constexpr double lattice = 0.020;
    constexpr double halfLattice = 0.010;
    const auto noiseBeats = 0.020 / period;   // rede completa

    // Meia batida de atraso REAL — muito acima do ruido de 2,1%.
    const auto servo = DeckSyncController::phaseServoFactor (0.0, 0.5, noiseBeats);
    REQUIRE (servo.active);

    // E o sentido correcto: atrasado (escravo adiantado) → factor < 1, para
    // o escravo abrandar.
    REQUIRE (servo.factor < 1.0);
    REQUIRE (servo.factor >= DeckSyncController::phaseServoMinFactor);
}

//==============================================================================
// O controlo: o MESMO cenario com os marcadores EXACTOS (sem rede) nao activa
// o servo. Se este falhar, o problema e' do cenario, nao do servo.
TEST_CASE ("Servo: sem quantificacao, fase alinhada nao activa nada",
           "[SyncMath][servo][ruido]")
{
    constexpr double bpm = 126.40;
    const auto period = periodOf (bpm);
    constexpr double tick = 1.0 / 60.0;
    const auto advance = tick / period;

    int ticksWithServoActive = 0;
    const int totalTicks = 60 * 20;

    for (int t = 0; t < totalTicks; ++t)
    {
        const auto musicalTime = t * tick;
        const auto beatIndex = std::floor (musicalTime / period);

        // Marcadores EXACTOS: sem rede, a fraccao medida e' a verdadeira.
        const auto masterFraction = (musicalTime - beatIndex * period) / period;
        const auto slaveFraction = (musicalTime - beatIndex * period) / period;

        const auto servo = DeckSyncController::phaseServoFactor (masterFraction, slaveFraction);
        if (servo.active)
            ++ticksWithServoActive;
    }

    REQUIRE (ticksWithServoActive == 0);
}


//==============================================================================
// A prova que impede o fix preguiçoso: com a banda levantada pelo ruído, o
// servo ainda FECHA um erro real de fase. Se este falhar, a correcção
// "desligou" o servo em vez de o ensurdecer ao fantasma.
//
// A simulacao é a mesma do teste de convergência (60 Hz, o escravo começa meio
// beat atrasado), com o ruído da rede a entrar na medição.
TEST_CASE ("Servo: com ruido de rede, ainda recupera a fase e nao oscila",
           "[SyncMath][servo][ruido]")
{
    constexpr double bpm = 126.40;
    const auto period = periodOf (bpm);
    constexpr double lattice = 0.020;
    constexpr double tick = 1.0 / 60.0;
    const auto avancamento = tick / period;

    // O erro REAL com que o escravo comeca: meio beat atrasado.
    auto masterFraction = 0.0;
    auto slaveFraction  = 0.5;

    // O ruído que o chamador passa: rede completa sobre o período.
    const auto noiseBeats = lattice / period;

    auto segundoDaConvergencia = -1.0;
    auto erroAposConvergencia  = 0.0;

    for (int tickIndex = 0; tickIndex < 60 * 90; ++tickIndex)   // 90 s
    {
        const auto servo = DeckSyncController::phaseServoFactor (
                               masterFraction, slaveFraction, noiseBeats);

        masterFraction += avancamento;
        slaveFraction  += avancamento * servo.factor;

        if (masterFraction >= 1.0) masterFraction -= 1.0;
        if (slaveFraction  >= 1.0) slaveFraction  -= 1.0;

        auto erro = slaveFraction - masterFraction;
        while (erro >  0.5) erro -= 1.0;
        while (erro < -0.5) erro += 1.0;

        if (segundoDaConvergencia >= 0.0)
            erroAposConvergencia = std::max (erroAposConvergencia, std::abs (erro));
        else if (std::abs (erro) <= DeckSyncController::phaseServoDeadband + noiseBeats)
            segundoDaConvergencia = tickIndex * tick;
    }

    INFO ("convergiu em " << segundoDaConvergencia << " s; erro max depois "
         << erroAposConvergencia);

    // Fecha a fase...
    REQUIRE (segundoDaConvergencia >= 0.0);

    // ...e fica dentro da banda (a que now inclui o ruído), sem oscilar.
    REQUIRE (erroAposConvergencia <= DeckSyncController::phaseServoDeadband + noiseBeats + 1.0e-9);
}

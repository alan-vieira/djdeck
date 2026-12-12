#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include <vector>

#include "BeatTimesFilter.h"

#include <juce_core/juce_core.h>

using Catch::Approx;

//==============================================================================
// O filtro dos marcadores de batida.
//
// RED primeiro: sem o filtro (o codigo de producao copiava os marcadores
// crus para a grade), as sub-batidas sobreviviam e a grade media lixo. Os
// casos abaixo reproduzem as assinaturas medidas na biblioteca real do
// utilizador (intervalos de 80 a 220 ms entre batidas reais).
//==============================================================================

namespace
{
juce::Array<double> toBeats (const std::vector<double>& v)
{
    juce::Array<double> a;
    for (double x : v)
        a.add (x);
    return a;
}

std::vector<double> toVector (const juce::Array<double>& a)
{
    std::vector<double> v;
    for (int i = 0; i < a.size(); ++i)
        v.push_back (a[i]);
    return v;
}
} // namespace

//==============================================================================
TEST_CASE ("Filtro: marcadores no meio da batida sao descartados",
           "[BeatGrid][marcadores]")
{
    // 5 batidas reais a 460 ms; o detector dispara a mais em cada uma, a 80 e
    // 140 ms depois. A sub-batida cai no MEIO da batida: nao e batida.
    const auto beats = toBeats ({ 1.00, 1.46, 1.54, 1.92, 2.06, 2.38, 2.52, 2.84, 2.98 });

    const auto out = filterBeatTimes (beats, 0.460);

    // Sobrevivem as 5 batidas reais; as 4 sub-batidas caem fora.
    REQUIRE (out.size() == 5);
    REQUIRE (out[0] == Approx (1.00));
    REQUIRE (out[1] == Approx (1.46));
    REQUIRE (out[2] == Approx (1.92));
    REQUIRE (out[3] == Approx (2.38));
    REQUIRE (out[4] == Approx (2.84));
}

//==============================================================================
TEST_CASE ("Filtro: um intervalo grande sobrevive e não deita fora o resto",
           "[BeatGrid][marcadores]")
{
    // 1,6 s entre duas batidas reais (~3,5 x o periodo): faltaram batidas.
    // O marcador seguinte e' REAL e tem de sobreviver — e os que vêm depois
    // dele tambem. Um filtro que exigisse multiplo exacto do periodo cortava
    // AQUI e deitava fora toda a metade final da faixa (foi o defeito que
    // esta regra corrigiu: medido em biblioteca real, um intervalo de 1300 ms
    // num periodo de 420 ms deitaria fora 500 marcadores bons).
    const auto beats = toBeats ({ 1.00, 1.46, 3.06, 3.52, 3.98 });

    const auto out = filterBeatTimes (beats, 0.460);

    REQUIRE (out.size() == 5);            // todos reais, nenhum inventado
    REQUIRE (out[0] == Approx (1.00));
    REQUIRE (out[1] == Approx (1.46));
    REQUIRE (out[2] == Approx (3.06));
    REQUIRE (out[3] == Approx (3.52));
    REQUIRE (out[4] == Approx (3.98));
}

//==============================================================================
TEST_CASE ("Filtro: multiplos da batida sobrevivem (batida a mais a valer)",
           "[BeatGrid][marcadores]")
{
    // Duas batidas a mais seguidas (2 x 460 = 920 ms de intervalo): ambas
    // assentam na grade e sobrevivem — nao sao lixo, sao silencio real.
    const auto beats = toBeats ({ 1.00, 1.46, 2.38, 3.30, 3.76 });

    const auto out = filterBeatTimes (beats, 0.460);

    REQUIRE (out.size() == 5);          // nenhum cai: todos sao multiplos
    REQUIRE (out[3] == Approx (3.30));
    REQUIRE (out[4] == Approx (3.76));
}

//==============================================================================
TEST_CASE ("Filtro: o primeiro marcador sobrevive sempre",
           "[BeatGrid][marcadores]")
{
    const auto beats = toBeats ({ 2.50, 2.96, 3.10, 3.42, 3.88 });
    const auto out = filterBeatTimes (beats, 0.460);

    REQUIRE (out.size() >= 1);
    REQUIRE (out[0] == Approx (2.50));
}

//==============================================================================
TEST_CASE ("Filtro: grade limpa nao e alterada (idempotencia)",
           "[BeatGrid][marcadores]")
{
    const auto beats = toBeats ({ 1.00, 1.46, 1.92, 2.38, 2.84, 3.30, 3.76, 4.22 });

    const auto out = filterBeatTimes (beats, 0.460);

    REQUIRE (out.size() == beats.size());
    for (int i = 0; i < out.size(); ++i)
        REQUIRE (out[i] == Approx (beats[i]));
}

//==============================================================================
TEST_CASE ("Filtro: sem periodo valido, nada e filtrado",
           "[BeatGrid][marcadores]")
{
    const auto beats = toBeats ({ 1.00, 1.46, 1.54, 1.92 });

    // NaN em runtime (1.0/0.0 e avaliado em tempo de compilacao: C2124).
    const double notANumber = std::nan ("");
    REQUIRE (filterBeatTimes (beats, 0.0).size() == beats.size());
    REQUIRE (filterBeatTimes (beats, -1.0).size() == beats.size());
    REQUIRE (filterBeatTimes (beats, notANumber).size() == beats.size());

    // Sequencia curta: devolve tal qual.
    const auto two = toBeats ({ 1.00, 1.46 });
    REQUIRE (filterBeatTimes (two, 0.460).size() == 2);
}

//==============================================================================
TEST_CASE ("Filtro: a tolerancia nunca e menor que 30 ms",
           "[BeatGrid][marcadores]")
{
    // Periodo CURTO (3 sub-batidaspor segundo nao existem em musica, mas o
    // contrato e' o mesmo): 5% de 100 ms = 5 ms, e a tolerancia sobe para os
    // 30 ms da receita. Um marcador a 25 ms da batida real ainda e sub-batida.
    const auto beats = toBeats ({ 1.000, 1.100, 1.125, 1.200, 1.225, 1.300 });

    const auto out = filterBeatTimes (beats, 0.100);

    REQUIRE (out[0] == Approx (1.000));
    REQUIRE (out[1] == Approx (1.100));
    REQUIRE (out[2] == Approx (1.200));
    REQUIRE (out[3] == Approx (1.300));
    REQUIRE (out.size() == 4);
}

//==============================================================================
TEST_CASE ("Filtro: assinatura real de It's My Life",
           "[BeatGrid][marcadores]")
{
    // O pior caso medido: 580 marcadores, 114 lixo, desvio de 32,7 s no fim.
    // Periodo do nucleo = 463,1 ms (129,575 BPM).
    const double period = 0.4631;

    // Padrao repetido: batidas a 460/480 com sub-batidas a 80/120/140.
    std::vector<double> raw;
    double t = 0.0;
    for (int i = 0; i < 20; ++i)
    {
        raw.push_back (t);                 // batida real
        if (i % 3 == 0) raw.push_back (t + 0.080);   // sub-batida
        if (i % 4 == 0) raw.push_back (t + 0.140);   // sub-batida
        t += (i % 2 == 0) ? 0.460 : 0.480;
    }

    const auto out = filterBeatTimes (toBeats (raw), period);

    // 20 batidas reais sobrevivem; as 14 sub-batidas caem.
    REQUIRE (out.size() == 20);
    // E a sequencia sobrevivente so' tem intervalos de UMA batida: nada
    // abaixo de meia batida (era a assinatura do lixo — 80 a 220 ms) e nada
    // acima de uma e meia (aqui nao houve batidas em falta).
    for (int i = 1; i < out.size(); ++i)
    {
        const double gap = out[i] - out[i - 1];
        REQUIRE (gap >= 0.5 * period);
        REQUIRE (gap <= 1.5 * period);
    }
}

//==============================================================================
TEST_CASE ("Filtro sem periodo explicito: deriva o nucleo e filtra",
           "[BeatGrid][marcadores]")
{
    // Os mesmos dados, sem dizer o periodo: a funcao deriva-o pelo nucleo
    // (o criterio do TempoEstimator) e filtra com ele. As sub-batidas tem de
    // ser MINORIA para o nucleo valer — como na biblioteca real (465 de 579).
    std::vector<double> raw;
    double t = 1.0;
    for (int i = 0; i < 30; ++i)
    {
        raw.push_back (t);
        if (i % 10 == 0) raw.push_back (t + 0.080);   // 3 sub-batidas em 30
        t += 0.4631;
    }

    const auto out = filterBeatTimes (toBeats (raw));

    // 30 batidas reais sobrevivem; as 3 sub-batidas caem.
    REQUIRE (out.size() == 30);
    for (int i = 1; i < out.size(); ++i)
    {
        const double gap = out[i] - out[i - 1];
        REQUIRE (gap >= 0.5 * 0.4631);      // nada de sub-batida
        REQUIRE (gap <= 1.5 * 0.4631);      // uma batida cada
    }
}

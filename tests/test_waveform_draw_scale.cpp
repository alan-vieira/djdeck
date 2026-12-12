#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include <vector>

#include "WaveformDrawScale.h"

#include <juce_core/juce_core.h>

using Catch::Approx;

//==============================================================================
// A escala do desenho: o tempo que se VE, em vez do tempo do FICHEIRO.
//
// RED primeiro. O defeito que estes casos provam: com o sync ligado e BPMs
// diferentes, as duas grades do djdeck nunca coincidem, porque a escala do
// desenho nao ouve a taxa do motor.
//==============================================================================

namespace
{
// Dois decks, BPMs diferentes, o mesmo instante musical.
// Mestre: 120 BPM, taxa 1.0.
// Escravo: 130 BPM nativo, taxa do sync = 120/130 (para o BPM efectivo bater).
constexpr double masterBpm = 120.0;
constexpr double slaveBpm = 130.0;
constexpr double masterRate = 1.0;
constexpr double slaveRate = masterBpm / slaveBpm;
} // namespace

//==============================================================================
TEST_CASE ("Escala: sem pitch, a janela e a mesma de sempre (regressao)",
           "[Waveform][escala]")
{
    const auto scale = computeWaveformDrawScale (100.0, 30.0, 1.0, 1200.0);

    REQUIRE (scale.rate == Approx (1.0));
    REQUIRE (scale.fileWindow == Approx (30.0));
    REQUIRE (scale.startTime == Approx (85.0));
    REQUIRE (scale.endTime == Approx (115.0));
    REQUIRE (scale.pxPerSecond == Approx (1200.0 / 30.0));
}

//==============================================================================
TEST_CASE ("Escala: a taxa multiplica a janela de FICHEIRO",
           "[Waveform][escala]")
{
    // O escravo toca a 120/130 da velocidade do seu FICHEIRO (para o BPM
    // efectivo bater com o mestre). Em 30 s musicais percorre, por isso,
    // 30 x (120/130) = 27,69 s do ficheiro.
    const auto scale = computeWaveformDrawScale (100.0, 30.0, slaveRate, 1200.0);

    REQUIRE (scale.rate == Approx (slaveRate));
    REQUIRE (scale.fileWindow == Approx (30.0 * slaveRate));   // 27,69 s de ficheiro
    REQUIRE (scale.startTime == Approx (100.0 - scale.fileWindow * 0.5));
    REQUIRE (scale.pxPerSecond == Approx (1200.0 / scale.fileWindow));

    // E o inverso: uma taxa ACIMA de 1 percorre mais ficheiro no mesmo tempo
    // musical (60 s de ficheiro em 30 s musicais).
    const auto faster = computeWaveformDrawScale (100.0, 30.0, 2.0, 1200.0);
    REQUIRE (faster.fileWindow == Approx (60.0));
    REQUIRE (faster.startTime == Approx (70.0));
    REQUIRE (faster.pxPerSecond == Approx (1200.0 / 60.0));
}

//==============================================================================
// O coracao do problema: dois decks com BPMs diferentes e o sync ligado.
// As marcas da grade tem de cair nas MESMAS colunas — o encaixe que o
// utilizador espera ver ("como dentes").
TEST_CASE ("Escala: com BPMs efectivos iguais, as grades caem nas mesmas colunas",
           "[Waveform][escala][sync]")
{
    constexpr double width = 1200.0;
    constexpr double windowSeconds = 30.0;

    // Os dois decks estao em cima do beat (fracao 0): foi o que o seek de fase
    // do sync fez. A partir daqui, o beat k fica em 100 + k x (60/120) no
    // ficheiro do mestre e em 100 + k x (60/120) x taxa no ficheiro do escravo —
    // o mesmo instante MUSICAL nos dois, que e' o que o desenho tem de mostrar.
    constexpr double masterPos = 100.0;
    constexpr double slavePos = 100.0;

    const auto masterScale = computeWaveformDrawScale (masterPos, windowSeconds, masterRate, width);
    const auto slaveScale = computeWaveformDrawScale (slavePos, windowSeconds, slaveRate, width);

    // Espacamento do mestre no ficheiro: 60/120 = 0,5 s.
    const double masterPeriodFile = 60.0 / masterBpm;

    for (int beat = 0; beat < 8; ++beat)
    {
        // O instante musical e o mesmo: beat x 0,5 s.
        const double musicalOffset = beat * masterPeriodFile;

        // Em ficheiro: o mestre a taxa 1, o escravo comprimido pela sua taxa.
        const double masterFileTime = masterPos + musicalOffset * masterRate;
        const double slaveFileTime = slavePos + musicalOffset * slaveRate;

        const auto masterX = masterScale.xForFileTime (masterFileTime);
        const auto slaveX = slaveScale.xForFileTime (slaveFileTime);

        // A tolerancia e' sub-pixel: a conta e' fechada, a assercao e' exacta.
        INFO ("beat " << beat << ": master " << masterX << " vs escravo " << slaveX);
        REQUIRE (masterX == Approx (slaveX).margin (0.001));
    }
}

//==============================================================================
// O inverso, que prova que o caso acima nao e um acaso de numeros redondos:
// com a taxa errada (a alvo em vez da rampada, por exemplo) as grades deslizam.
// O inverso, e o RED desta correccao: o desenho de HOJE ignora a taxa (age
// como taxa = 1). Os beats do escravo estao no ficheiro ao ritmo do seu BPM
// nativo (130), mais juntos, e a escala sem taxa mantem-nos assim — as grades
// deslizam uma contra a outra, e o deslize cresce com o tempo.
TEST_CASE ("Escala: sem taxa no desenho, as grades deslizam — o defeito de hoje",
           "[Waveform][escala][sync]")
{
    constexpr double width = 1200.0;
    constexpr double windowSeconds = 30.0;

    // O mestre, taxa 1 (nao muda nada).
    const auto masterScale = computeWaveformDrawScale (100.0, windowSeconds, masterRate, width);

    // O escravo desenhado COMO HOJE: taxa ausente (1), posicao de ficheiro
    // real. Os seus beats, no ficheiro, estao a 60/130 de distancia.
    const auto asToday = computeWaveformDrawScale (100.0, windowSeconds, 1.0, width);

    const double masterPeriod = 60.0 / masterBpm;   // 0,5 s
    const double slavePeriod = 60.0 / slaveBpm;     // 0,4615 s

    // O beat k, no ficheiro de cada um (o mesmo instante musical — o sync
    // alinhou-os em fase).
    double worst = 0.0;
    for (int beat = 0; beat < 60; ++beat)
    {
        const double musicalOffset = beat * masterPeriod;   // o mestre dita o tempo
        const double mFile = 100.0 + musicalOffset * masterRate;
        const double sFile = 100.0 + musicalOffset * slaveRate;
        const double mX = masterScale.xForFileTime (mFile);
        const double sX = asToday.xForFileTime (sFile);
        worst = juce::jmax (worst, std::abs (mX - sX));
    }

    // Ao fim de 30 s musicais o deslize e' de ~46 px: nao ha como nao ver.
    REQUIRE (worst > 20.0);

    // E com a taxa certa, o mesmo par fecha exactamente (o controlo).
    const auto withRate = computeWaveformDrawScale (100.0, windowSeconds, slaveRate, width);
    double best = 0.0;
    for (int beat = 0; beat < 60; ++beat)
    {
        const double musicalOffset = beat * masterPeriod;
        const double mFile = 100.0 + musicalOffset;
        const double sFile = 100.0 + musicalOffset * slaveRate;
        best = juce::jmax (best, std::abs (masterScale.xForFileTime (mFile)
                                          - withRate.xForFileTime (sFile)));
    }
    REQUIRE (best < 0.001);
}

//==============================================================================
TEST_CASE ("Escala: entradas invalidas nao geram escala",
           "[Waveform][escala]")
{
    const auto zeroWidth = computeWaveformDrawScale (100.0, 30.0, 1.0, 0.0);
    REQUIRE (! zeroWidth.isValid());

    const auto zeroWindow = computeWaveformDrawScale (100.0, 0.0, 1.0, 1200.0);
    REQUIRE (! zeroWindow.isValid());

    // Taxa nao-finita ou <= 0: cai em 1 (identidade) em vez de escalas absurdas.
    const auto nanRate = computeWaveformDrawScale (100.0, 30.0, std::nan (""), 1200.0);
    REQUIRE (nanRate.rate == Approx (1.0));
    REQUIRE (nanRate.fileWindow == Approx (30.0));

    const auto zeroRate = computeWaveformDrawScale (100.0, 30.0, 0.0, 1200.0);
    REQUIRE (zeroRate.rate == Approx (1.0));

    const auto negRate = computeWaveformDrawScale (100.0, 30.0, -2.0, 1200.0);
    REQUIRE (negRate.rate == Approx (1.0));
}

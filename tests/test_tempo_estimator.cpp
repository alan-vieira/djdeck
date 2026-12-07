#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include <juce_core/juce_core.h>

#include <cmath>

#include "TempoEstimator.h"

namespace
{
constexpr double fps = 50.0;
constexpr double quantumSeconds = 1.0 / fps;

double quantise (double seconds)
{
    return std::round (seconds * fps) / fps;
}

juce::Array<double> quantisedBeats (double bpm, int count, double phaseSeconds = 0.0)
{
    juce::Array<double> result;
    const auto period = 60.0 / bpm;

    for (int i = 0; i < count; ++i)
        result.add (quantise (phaseSeconds + period * static_cast<double> (i)));

    return result;
}

juce::Array<double> beatsFromIntervals (const juce::Array<double>& intervals)
{
    juce::Array<double> result;
    result.add (0.0);

    for (double interval : intervals)
        result.add (result.getLast() + interval);

    return result;
}

juce::Array<double> repeatedIntervals (double intervalSeconds, int count)
{
    juce::Array<double> result;
    for (int i = 0; i < count; ++i)
        result.add (intervalSeconds);
    return result;
}
} // namespace

TEST_CASE ("TempoEstimator mede BPM sintetico sem quantizacao de histograma",
           "[TempoEstimator][synthetic]")
{
    const juce::Array<double> bpmTargets {
        60.0, 70.0, 90.0, 120.0, 128.0, 140.0, 150.0, 175.0, 180.0
    };

    for (double target : bpmTargets)
    {
        CAPTURE (target);

        const auto beats = quantisedBeats (target, 240);
        const auto estimate = estimateTempo (beats);

        REQUIRE (estimate.valid);
        REQUIRE (estimate.bpm > 0.0);
        REQUIRE (estimate.confidence >= 0.0);
        REQUIRE (estimate.confidence <= 1.0);
        REQUIRE (std::abs (estimate.bpm - target) / target < 0.002);
    }
}

TEST_CASE ("TempoEstimator rejeita batida em falta sem trocar de nivel",
           "[TempoEstimator][defects]")
{
    const auto complete = quantisedBeats (128.0, 120);
    juce::Array<double> withMissingBeat = complete;
    withMissingBeat.remove (40);

    const auto estimate = estimateTempo (withMissingBeat);

    REQUIRE (estimate.valid);
    REQUIRE (std::abs (estimate.bpm - 128.0) / 128.0 < 0.002);
}

TEST_CASE ("TempoEstimator rejeita subdivisao extra sem trocar de nivel",
           "[TempoEstimator][defects]")
{
    auto beats = quantisedBeats (128.0, 120);
    const auto insertedAt = beats[40] + (60.0 / 128.0) * 0.5;
    // Assinatura do JUCE: insert (int indice, ElementType valor). O indice
    // 41 mantem a ordem porque o ponto medio quantizado cai ligeiramente
    // depois da metade real do intervalo de 440 ms (18,76 -> 19,00 -> 19,22).
    beats.insert (41, quantise (insertedAt));

    const auto estimate = estimateTempo (beats);

    REQUIRE (estimate.valid);
    REQUIRE (std::abs (estimate.bpm - 128.0) / 128.0 < 0.002);
}

TEST_CASE ("TempoEstimator rejeita gap longo sem contaminar o periodo",
           "[TempoEstimator][defects]")
{
    juce::Array<double> intervals = repeatedIntervals (60.0 / 124.766, 80);
    intervals.add (29.86);
    intervals.addArray (repeatedIntervals (60.0 / 124.766, 80));

    const auto estimate = estimateTempo (beatsFromIntervals (intervals));

    REQUIRE (estimate.valid);
    REQUIRE (std::abs (estimate.bpm - 124.766) / 124.766 < 0.002);
}

TEST_CASE ("TempoEstimator marca entradas invalidas", "[TempoEstimator][invalid]")
{
    REQUIRE_FALSE (estimateTempo ({}).valid);
    REQUIRE_FALSE (estimateTempo ({ 1.0 }).valid);

    juce::Array<double> duplicateOrBackwards { 0.0, 0.5, 0.5, 0.25 };
    REQUIRE_FALSE (estimateTempo (duplicateOrBackwards).valid);
}

TEST_CASE ("TempoEstimator expoe alternativas harmonicas sem alterar o BPM escolhido",
           "[TempoEstimator][diagnostics]")
{
    const auto estimate = estimateTempo (quantisedBeats (128.0, 120));

    REQUIRE (estimate.valid);
    REQUIRE (estimate.alternatives.size() == 2);
    REQUIRE (estimate.alternatives[0] == Catch::Approx (64.0).margin (0.05));
    REQUIRE (estimate.alternatives[1] == Catch::Approx (256.0).margin (0.20));
    REQUIRE (estimate.octaveAmbiguity >= 0.0);
    REQUIRE (estimate.octaveAmbiguity <= 1.0);
}

TEST_CASE ("TempoEstimator reproduz as tres faixas de referencia",
           "[TempoEstimator][reference]")
{
    {
        // Pump Up The Jam: 349 x 480 ms, 58 x 500 ms, 38 x 460 ms.
        juce::Array<double> intervals = repeatedIntervals (0.48, 349);
        intervals.addArray (repeatedIntervals (0.50, 58));
        intervals.addArray (repeatedIntervals (0.46, 38));

        const auto estimate = estimateTempo (beatsFromIntervals (intervals));
        REQUIRE (estimate.valid);
        REQUIRE (estimate.bpm == Catch::Approx (124.766355).margin (0.001));
    }

    {
        // Out Of Control: core 629 x 460 ms, 254 x 440 ms, 17 x 480 ms;
        // one 80 ms extra beat and one 8.64 s gap are deliberately present.
        juce::Array<double> intervals = repeatedIntervals (0.46, 629);
        intervals.addArray (repeatedIntervals (0.44, 254));
        intervals.addArray (repeatedIntervals (0.48, 17));
        intervals.add (0.08);
        intervals.add (8.64);

        const auto estimate = estimateTempo (beatsFromIntervals (intervals));
        REQUIRE (estimate.valid);
        REQUIRE (estimate.bpm == Catch::Approx (131.945463).margin (0.001));
    }

    {
        // Hey Boy Hey Girl: 330 x 480 ms, 213 x 460 ms, 4 x 500 ms,
        // plus a 29.86 s gap.
        juce::Array<double> intervals = repeatedIntervals (0.48, 330);
        intervals.addArray (repeatedIntervals (0.46, 213));
        intervals.addArray (repeatedIntervals (0.50, 4));
        intervals.add (29.86);

        const auto estimate = estimateTempo (beatsFromIntervals (intervals));
        REQUIRE (estimate.valid);
        REQUIRE (estimate.bpm == Catch::Approx (127.022215).margin (0.001));
    }
}

#include "TempoEstimator.h"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace
{
double medianOf (juce::Array<double> values)
{
    if (values.isEmpty())
        return 0.0;

    std::sort (values.begin(), values.end(), [] (double a, double b) { return a < b; });
    const auto middle = values.size() / 2;

    if ((values.size() & 1u) != 0u)
        return values[middle];

    return (values[middle - 1] + values[middle]) * 0.5;
}

double clamp01 (double value) noexcept
{
    return juce::jlimit (0.0, 1.0, value);
}
} // namespace

TempoEstimate estimateTempo (const juce::Array<double>& beatTimes,
                             const juce::Array<double>& downbeatTimes)
{
    juce::ignoreUnused (downbeatTimes);

    TempoEstimate estimate;

    if (beatTimes.size() < 2)
        return estimate;

    for (int i = 0; i < beatTimes.size(); ++i)
    {
        const auto time = beatTimes[(size_t) i];
        if (! std::isfinite (time) || time < 0.0)
            return estimate;

        if (i > 0 && time <= beatTimes[(size_t) (i - 1)])
            return estimate;
    }

    juce::Array<double> intervals;
    intervals.ensureStorageAllocated (beatTimes.size() - 1);

    for (int i = 1; i < beatTimes.size(); ++i)
        intervals.add (beatTimes[(size_t) i] - beatTimes[(size_t) (i - 1)]);

    const auto medianInterval = medianOf (intervals);
    if (! std::isfinite (medianInterval) || medianInterval <= 0.0)
        return estimate;

    const auto tolerance = juce::jmax (0.030, 0.05 * medianInterval);

    juce::Array<double> core;
    core.ensureStorageAllocated (intervals.size());

    for (double interval : intervals)
        if (std::abs (interval - medianInterval) <= tolerance)
            core.add (interval);

    if (core.isEmpty() || static_cast<int> (core.size() * 2) <= intervals.size())
        return estimate;

    const auto period = std::accumulate (core.begin(), core.end(), 0.0)
                        / static_cast<double> (core.size());

    if (! std::isfinite (period) || period <= 0.0)
        return estimate;

    const auto bpm = 60.0 / period;
    if (! std::isfinite (bpm) || bpm <= 0.0)
        return estimate;

    juce::Array<double> deviations;
    deviations.ensureStorageAllocated (core.size());
    for (double interval : core)
        deviations.add (std::abs (interval - period));

    const auto residual = medianOf (deviations);
    const auto coverage = static_cast<double> (core.size())
                          / static_cast<double> (intervals.size());
    const auto residualQuality = clamp01 (1.0 - 2.0 * residual / period);
    const auto confidence = clamp01 (coverage * residualQuality);

    estimate.bpm = bpm;
    estimate.confidence = confidence;
    estimate.alternatives.add (bpm * 0.5);
    estimate.alternatives.add (bpm * 2.0);

    auto supportForPeriod = [&] (double candidatePeriod)
    {
        const auto candidateTolerance = juce::jmax (0.030, 0.05 * candidatePeriod);
        int supported = 0;
        for (double interval : intervals)
            if (std::abs (interval - candidatePeriod) <= candidateTolerance)
                ++supported;

        return static_cast<double> (supported) / static_cast<double> (intervals.size());
    };

    estimate.octaveAmbiguity = clamp01 (juce::jmax (supportForPeriod (period * 0.5),
                                                    supportForPeriod (period * 2.0)));
    estimate.valid = true;
    return estimate;
}

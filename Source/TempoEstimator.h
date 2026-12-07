#pragma once

#include <juce_core/juce_core.h>

//==============================================================================
// Estimador puro de BPM/periodo a partir de timestamps de batidas.
//
// Nao depende de ONNX, audio, ficheiros, base de dados ou GUI. O periodo
// observado e a fonte da verdade; harmonicamente equivalentes sao apenas
// alternativas diagnosticas, nunca substituem o valor derivado dos timestamps.
struct TempoEstimate
{
    double bpm = 0.0;
    double confidence = 0.0;
    juce::Array<double> alternatives;
    double octaveAmbiguity = 0.0;
    bool valid = false;
};

TempoEstimate estimateTempo (const juce::Array<double>& beatTimes,
                             const juce::Array<double>& downbeatTimes = {});

#pragma once

//==============================================================================
// Resultado da analise de uma faixa (Task 7). Backend-only: nao depende de
// nenhum cabeçalho de UI. Os campos keyClassical/keyCamelot/keyConfidence
// sao preenchidos pela Task 7b.
#include <juce_core/juce_core.h>

#include "BeatGrid.h"

//==============================================================================
struct AnalysisResult
{
    juce::int64 trackId = -1;
    juce::String filePath;
    juce::String contentHash;       // SHA-256 dos bytes do arquivo
    double bpm = 0.0;
    double bpmConfidence = 0.0;
    juce::String bpmSource;         // "beat_this_ml" | "fallback_dsp"
    BeatGrid beatGrid;              // detectada (Dynamic); pode ser invalida no fallback DSP
    juce::String keyClassical;      // preenchido pela Task 7b
    juce::String keyCamelot;        // preenchido pela Task 7b
    double keyConfidence = 0.0;     // preenchido pela Task 7b
    juce::MemoryBlock waveformPeaks; // formato JUCE "jatm"
    int waveformSamplesPerPoint = 1024;
    int waveformNumChannels = 0;
    int waveformSampleRate = 0;
    juce::int64 waveformTotalSamples = 0;
    bool cancelled = false;
    juce::String error;
};

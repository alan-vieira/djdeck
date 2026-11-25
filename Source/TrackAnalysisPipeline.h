#pragma once

//==============================================================================
// Pipeline de analise offline de UMA decodificacao (Task 7).
//
// Decodifica o payload de audio exatamente uma vez, sequencialmente, sem
// seek/reopen. O hash dos bytes (FileHash) e uma leitura separada dos bytes,
// nao uma segunda decodificacao. Nenhum PCM integral da faixa e retido em
// memoria: apenas o bloco atual, buffers tecnicos do frontend/ML e, para o
// fallback DSP, os primeiros 30 s de mono.
//
// Backend-only: nao aciona inferencia/DSP na message thread, nao persiste,
// nao UI.
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_core/juce_core.h>

#include <atomic>
#include <functional>

#include "AnalysisResult.h"
#include "BeatThisDetector.h"

//==============================================================================
class TrackAnalysisPipeline
{
public:
    explicit TrackAnalysisPipeline (juce::AudioFormatManager& formatManager);
    ~TrackAnalysisPipeline();

    // Observador opcional para modulos futuros (Task 7b). Recebe o mesmo
    // mono decodificado uma unica vez; nunca recebe o reader.
    using BlockObserver = std::function<void (const juce::AudioBuffer<float>& mono,
                                              juce::int64 startSample)>;
    void addBlockObserver (BlockObserver observer);

    // Analisa `file` com uma unica decodificacao sequencial.
    //
    // beatDetector pode ser null/nao pronto: nesse caso usa o fallback DSP
    // (BpmDetector::estimateFromMono) sobre os primeiros 30 s de mono ja
    // decodificados, sem reabrir o arquivo. O fallback fornece apenas BPM;
    // o beatGrid fica invalido (nao inventa timestamps de batida).
    AnalysisResult analyse (const juce::File& file,
                            juce::int64 trackId,
                            BeatThisDetector* beatDetector,
                            const std::atomic<bool>* shouldCancel = nullptr);

private:
    juce::AudioFormatManager& formatManager;

    juce::Array<BlockObserver> observers;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TrackAnalysisPipeline)
};

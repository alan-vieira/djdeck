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
    // O `sampleRate` e' a taxa NATIVA do ficheiro. Um modulo que precise de
    // outra taxa (o detector de tom precisa dos 44.100 Hz do modelo) tem de a
    // saber para reamostrar: passar uma taxa fixa era o que fazia uma faixa a
    // 48 kHz sair com o tom deslocado em +1,47 semitons.
    using BlockObserver = std::function<void (const juce::AudioBuffer<float>& mono,
                                              juce::int64 startSample,
                                              double sampleRate)>;
    void addBlockObserver (BlockObserver observer);

    // Fabrica opcional para criacao de readers. Quando definida, e usada
    // em analyse() para abrir o reader do ficheiro, permitindo que testes
    // observem a travessia (contagem de reads, ordem, ausencia de
    // readMaxLevels()). Quando nao definida, o pipeline usa o
    // formatManager como hoje — a assinatura de analyse() nao muda e o
    // comportamento por default e identico.
    using ReaderFactory = std::function<std::shared_ptr<juce::AudioFormatReader> (const juce::File&)>;
    void setReaderFactory (ReaderFactory factory);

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
    ReaderFactory readerFactory;   // vazia -> usa formatManager.createReaderFor

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TrackAnalysisPipeline)
};

#pragma once

#include <juce_core/juce_core.h>

#include "BeatThisFeatureExtractor.h"

#include <cstdint>
#include <vector>

//==============================================================================
// Resultado da deteccao de batidas (Task 5).
struct BeatDetection
{
    juce::Array<double> beatTimes;      // segundos a partir do inicio do ficheiro
    juce::Array<double> downbeatTimes;  // segundos a partir do inicio do ficheiro
    double bpm = 0.0;
    double confidence = 0.0;
    bool valid = false;
};

//==============================================================================
// Detector de batidas baseado no modelo ONNX Beat This! small0.
//
// Contrato (task-5-brief.md, Rulings 1-6):
//  - o construtor le o manifesto adjacente (manifest.json ao lado do .onnx),
//    valida SHA-256/tamanho do ficheiro com a API Windows CNG BCrypt e cria
//    uma sessao ONNX Runtime single-thread (determinista);
//  - falha claramente se nao for Windows x64/MSVC, se o manifesto estiver
//    faltando/mal formado, se o hash/tamanho nao baterem ou se a assinatura
//    tensor do modelo nao coincidir com o manifesto;
//  - detect() recebe o array de frames do frontend (Task 4), faz inferencia
//    por chunks (1500 frames, borda 6, keep_first) e aplica o
//    pós-processamento minimal upstream (pico local +-3, logit > 0,
//    deduplicacao width=1 via media, conversao /50 fps, downbeat no beat mais
//    proximo, duplicatas removidas) mais a camada BPM/confianca propria do
//    projeto (intervalos de beat, aliases x2 e /2, pico de histograma
//    logaritmico, penalizacao de ambiguidade de oitava).
class BeatThisDetector
{
public:
    explicit BeatThisDetector (const juce::File& modelFile);
    ~BeatThisDetector();

    bool isReady() const noexcept { return ready; }

    BeatDetection detect (const juce::Array<BeatThisFeatureExtractor::Frame>& frames);

private:
    juce::File modelFile;
    bool ready = false;

    // Assinatura tensor declarada no manifesto (lida em loadManifest). Usada
    // em validateSessionSignature() para vincular a sessao ORT ao contrato do
    // manifesto, rejeitando manifestos com assinatura nao-canonica ou modelos
    // cuja assinatura nao bate com o manifesto.
    std::string manifestInputName;
    std::vector<int64_t> manifestInputShape;
    std::string manifestOutputBeatName;
    std::string manifestOutputDownbeatName;

    // ONNX Runtime (opaco: onnxruntime_c_api.h so e incluido no .cpp para nao
    // arrastar a dependencia ORT para consumidores do cabecalho).
    struct Impl;
    Impl* impl = nullptr;

    bool loadManifest();
    bool validateModelFile() const;
    bool createSession();
    bool validateSessionSignature() const;

    void runInference (const juce::Array<BeatThisFeatureExtractor::Frame>& frames,
                       juce::Array<double>& beatLogits,
                       juce::Array<double>& downbeatLogits) const;

    static void postprocessMinimal (const juce::Array<double>& beatLogits,
                                    const juce::Array<double>& downbeatLogits,
                                    juce::Array<double>& beatTimes,
                                    juce::Array<double>& downbeatTimes);
    static void computeBpmConfidence (const juce::Array<double>& beatTimes,
                                      double& bpm, double& confidence);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BeatThisDetector)
};

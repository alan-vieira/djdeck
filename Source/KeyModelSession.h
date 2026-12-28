#pragma once

//==============================================================================
// Sessao ONNX do KeyNet, carregada UMA vez e compartilhada.
//
// Nao usar juce::AudioFormatManager nem qualquer coisa do JUCE aqui: a sessao
// e um objeto ONNX Runtime (Ort::Session), que e thread-safe para inferencia
// concorrente, mas o preprocessamento NAO e — cada job precisa do seu proprio
// buffer de CQT.
//
// O modelo de entrada e o espectrograma CQT log-magnitude
// [1, 1, 105, T] (ver Ruling 2 do Controller: CQT implementado em C++,
// CNN KeyNet exportado para ONNX). A saida e [1, 24] logitos -> softmax ->
// 24 probabilidades.
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_core/juce_core.h>

#include <atomic>
#include <memory>
#include <string>

// Ponte opaco para a sessao ONNX Runtime (ort_bridge.c): declara o tipo
// OrtBridgeSessionH e os prototipos de criacao/liberacao/inferencia.
#include "ort_bridge.h"

class KeyModelSession
{
public:
    // Carrega o modelo embutido ao lado do executavel (openkeyscan3.onnx +
    // openkeyscan3_manifest.json). Chamar uma vez; e thread-safe.
    static KeyModelSession& get();

    bool isReady() const noexcept;

    // D8 (plano de correcoes 2026-12-28, Onda 3): "disponivel" = os ficheiros
    // (modelo + manifesto) existem ao lado do executavel, INDEPENDENTEMENTE
    // de a sessao ter sido carregada. "carregado/pronto" continua a ser
    // isReady() (true depois da primeira loadModel). O gate de teste salta
    // apenas quando !isAvailable(): um modelo que existe mas falha ao carregar
    // e' uma falha real, nao um skip de ambiente.
    bool isAvailable() const noexcept;
    juce::String getLastError() const noexcept;

    //===== teste: desliga a carga do modelo para exercitar o caminho "sem modelo" =====
    // Sem este seam o caminho "sem modelo ONNX" so e alcancavel num ambiente
    // onde o .onnx nao esteja ao lado do executavel — ou seja, praticamente
    // nunca em dev, porque o POST_BUILD do CMake copia o modelo para la.
    static void setModelEnabledForTest (bool enabled) noexcept;

    // Roda a inferencia sobre um espectrograma CQT ja calculado.
    // `cqt` deve ter nBins canais (105) e nFrames amostras por canal, ou seja,
    // cqt.getSample (bin, frame) = magnitude log do bin na frequência e frame.
    // Devolve 24 probabilidades em probabilitiesOut (ja com softmax aplicado).
    bool detect (const juce::AudioBuffer<float>& cqt,
                 juce::Array<float>& probabilitiesOut) const;

    int numBins() const noexcept { return nBins; }
    int numClasses() const noexcept { return numClasses_; }

private:
    KeyModelSession() = default;
    ~KeyModelSession();

    KeyModelSession (const KeyModelSession&) = delete;
    KeyModelSession& operator= (const KeyModelSession&) = delete;

    // Carrega o modelo na primeira vez que e necessario (lazy, thread-safe
    // porque get() e um magic static e loadModel e idempotente).
    bool loadModel() const;

    mutable juce::String lastError;
    mutable bool ready = false;
    mutable OrtBridgeSessionH session = nullptr;

    static constexpr int nBins = 105;
    static constexpr int numClasses_ = 24;
};

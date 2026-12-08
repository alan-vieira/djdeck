#pragma once

//==============================================================================
// Deteccao de tom (key) offline — KeyNet via ONNX Runtime (Task 7b).
//
// O algoritmo:
//   1. O sinal mono a 44.100 Hz e dividido em janelas de no maximo 60 s com
//      50% de sobreposicao (mais uma janela final curta para a cauda).
//   2. Cada janela e transformada num espectrograma CQT log-magnitude
//      [105 bins x T frames] implementado em C++ sobre juce::dsp::FFT,
//      espelhando o contrato do upstream (fmin=65 Hz, n_bins=105,
//      bins_per_octave=24, hop_length=8820, log1p(abs(cqt))).
//   3. O CQT e alimentado ao KeyNet exportado para ONNX
//      (modelo openkeyscan3.onnx, input [1,1,105,T], output [1,24] logitos),
//      produzindo 24 probabilidades por janela.
//   4. As janelas sao agregadas por media ponderada pelo numero de samples
//      validos de cada janela.
//   5. O argmax e mapeado para notacao classica ("C major") e Camelot ("8B")
//      usando a tabela de 24 classes do upstream (dataset.py::CAMELOT_MAPPING).
//
// Sem dependencias de UI. Nao retem o PCM integral da faixa: apenas a janela
// atual e buffers tecnicos do CQT.
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_core/juce_core.h>
#include <juce_dsp/juce_dsp.h>

#include <atomic>
#include <vector>

//==============================================================================
struct KeyAnalysisResult
{
    juce::String classical;    // "C major", "A minor"
    juce::String camelot;      // "8B", "8A"
    float confidence = 0.0f;   // softmax do argmax
    float margin = 0.0f;       // top1 - top2
    bool ambiguous = false;    // margem pequena -> "tom incerto"
};

//==============================================================================
class KeyAnalyzer
{
public:
    KeyAnalyzer() = default;

    // Analisa a faixa inteira (mono a 44.100 Hz) em janelas sobrepostas e
    // devolve o resultado agregado. Nao retem o PCM integral: processa uma
    // janela de cada vez.
    static KeyAnalysisResult analyse (const juce::AudioBuffer<float>& mono44100);

    // Interface streaming: alimenta blocos mono a 44.100 Hz; quando se
    // acumula uma janela cheia esta e processada. finish() processa a cauda
    // restante e devolve o resultado agregado.
    bool initialise (double inputSampleRate);
    void reset();
    void pushSamples (const float* mono, int numSamples);
    KeyAnalysisResult finish();

    // Converte o indice 0..23 da rede na notacao classica e no Camelot.
    // A ordem de 24 entradas vem do treino do upstream (dataset.py) e nao
    // deve ser inventada: copiada verbatim para o C++.
    static juce::String classIndexToClassical (int index);
    static juce::String classIndexToCamelot (int index);

    // Parametros do contrato do modelo (nao inventar — vêm do upstream).
    static constexpr int sampleRate = 44100;
    static constexpr int nBins = 105;
    static constexpr int binsPerOctave = 24;
    static constexpr double fmin = 65.0;
    static constexpr int hopLength = 8820;
    static constexpr int maxWindowSeconds = 60;
    static constexpr double overlap = 0.5;

    //===== teste: o mono JA reamostrado (a 44.100 Hz) =====
    // O conteudo e' o mesmo que vai para as janelas do CQT: permite verificar
    // a taxa e a continuidade da reamostragem sem depender do modelo ONNX.
    const std::vector<float>& resampledMonoForTest() const { return monoBuffer; }

    //===== teste: injecao direta de resultados de janela (sem modelo ONNX) ====
    // Injeta um resultado de janela ja calculado, para testar a agregacao
    // ponderada sem depender do modelo. validSamples e o peso da janela.
    void addWindowForTest (const juce::Array<float>& probabilities, int validSamples);

    // Agrega as janelas injetadas (public para testes unitarios).
    KeyAnalysisResult aggregateForTest();

private:
    // Limiar de ambiguidade: margem (top1 - top2) abaixo disso = incerto.
    static constexpr float ambiguousMargin = 0.15f;

    //===== streaming state =====
    double inputSampleRate = 0.0;
    bool initialised = false;

    // Buffer de acumulacao de amostras mono (resampled se necessario).
    // std::vector (e nao juce::AudioBuffer) porque o buffer precisa de CRESCER
    // conforme chegam blocos: juce::AudioBuffer::copyFrom nao redimensiona, e
    // escrever num canal de tamanho zero corrompe o heap.
    std::vector<float> monoBuffer;
    int monoBufferSamples = 0;   // amostras validas em monoBuffer

    //===== reamostragem (a taxa do modelo e' 44.100 Hz) =====
    // O estado do interpolador e a contagem total ATRAVESSAM os blocos: o
    // resultado e' identico ao de processar o ficheiro inteiro de uma vez.
    // Reamostrar bloco a bloco (o defeito anterior) punha uma descontinuidade
    // em cada fronteira do bloco.
    // O padrao e' o do frontend do Beat This
    // (`BeatThisFeatureExtractor::resamplePending`).
    juce::Interpolators::Lagrange resampler;
    // `resampleInput` e' um std::vector (nao um juce::AudioBuffer) por uma
    // razao de correccao: `AudioBuffer::setSize` com keepExistingContent=false
    // REALOCA sem copiar, e a compactacao do prefixo ja consumido destruia o
    // resto — o reamostrador passava a ler lixo. std::vector::resize preserva.
    std::vector<float> resampleInput;   // amostras brutas por consumir
    size_t resampleInputOffset = 0;     // quantas ja foram consumidas
    int64_t totalInputsFed = 0;         // amostras brutas entregues
    int64_t totalResampled = 0;         // amostras a 44.100 Hz produzidas

    // Resultados parciais das janelas já processadas.
    struct WindowResult
    {
        juce::Array<float> probabilities; // 24 valores
        int validSamples = 0;             // samples validos da janela (peso)
    };
    juce::Array<WindowResult> windows;

    //===== CQT =====
    // Calcula o espectrograma CQT log-magnitude de uma janela de audio mono.
    // Devolve um AudioBuffer com nBins canais e nFrames amostras por canal:
    // cqt.getSample (bin, frame) = log1p(|CQT(bin, frame)|).
    juce::AudioBuffer<float> computeCqt (const float* audio, int numSamples) const;

    // Processa uma janela ja armazenada em `window` (mono, 44.1 kHz),
    // calcula CQT, roda o KeyNet e agrega o resultado.
    void processWindow (const juce::AudioBuffer<float>& window);

    // Agrega os resultados parciais por media ponderada pelos samples validos.
    KeyAnalysisResult aggregate() const;

    // Utilitarios de FFT (juce::dsp::FFT e construída por ordem).
    // Reamostra o suficiente para produzir `nOutDesired` amostras a 44.100 Hz.
    int resamplePending (int nOutDesired);

    int nextPowerOfTwo (int value) const noexcept;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KeyAnalyzer)
};

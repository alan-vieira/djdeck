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
#include <complex>
#include <vector>

//==============================================================================
// A base de wavelets do CQT — o contrato que o modelo recebeu no treino.
//
// O upstream (rekordcloud/openkeyscan-analyzer, `preprocess_data.py`) treina
// sobre:
//     cqt  = librosa.cqt (y, sr=44100, hop_length=8820, n_bins=105,
//                        bins_per_octave=24, fmin=65)
//     spec = np.log1p(np.abs(cqt))
//
// O CQT do librosa NAO e' uma FFT interpolada: e' uma projeccao de cada frame
// sobre uma base de wavelets de comprimento VARIAVEL (um por bin), construida
// assim (do codigo do librosa 1.0.1 — `filters.wavelet` + `__vqt_filter_fft` +
// a resposta em `vqt`/`__cqt_response`):
//
//   freqs_k = fmin * 2^(k/bpo)
//   alpha   = (2^(2/bpo) - 1) / (2^(2/bpo) + 1)      # banda relativa
//   Q       = filter_scale / alpha                    # = 1/alpha
//   len_k   = Q * sr / f_k                            # comprimento do wavelet
//   w_k     = exp(1j*2*pi*f_k*n/sr) * hann(len_k)     # n = -len_k//2 .. len_k//2
//   w_k    /= sum(|w_k|)                              # norma L1
//   N       = 2^ceil(log2(max(len)))   (>= 2^(1+ceil(log2(hop))))
//   w_k     centre-padded para N  ;  w_k *= len_k / N
//   W_k     = FFT(w_k, N)[..., :N/2+1]
//
// e por frame (janela RECTANGULAR — o Hann ja' esta' dentro dos wavelets):
//   frame    = y[f*hop - N/2 : f*hop + N/2]    (zero a mais nas pontas)
//   resposta = FFT(frame) @ W.H  ;  resposta /= sqrt(len_k)
//
// medido contra o librosa 1.0.1: correlacao 0,99997 dos espectros log, e o
// modelo nao distingue os dois (top-5 dos logits identico, max |logits| 0,057).
//
// O que havia aqui antes: uma janela de Hann de 131072 amostras, uma FFT por
// frame, e INTERPOLACAO LINEAR da magnitude na frequencia central de cada bin.
// A correlacao com o librosa era 0,278 e a escala media 37x maior (0,067 ->
// 2,496): o modelo recebia uma entrada fora do que foi treinado.
//==============================================================================
struct CqtParams
{
    double sampleRate    = 44100.0;
    int    nBins         = 105;
    int    binsPerOctave = 24;
    double fmin          = 65.0;
    int    hopLength     = 8820;
    double filterScale   = 1.0;      // resolucao das janelas (vem do upstream)
};

struct CqtBasis
{
    int nBins = 0;
    int nFft  = 0;
    std::vector<double> freqs;      // frequencia central de cada bin
    std::vector<double> lengths;    // comprimento de cada wavelet

    // A projeccao so' precisa das bandas de frequencia em que cada wavelet tem
    // energia: somar zeros nao muda o resultado, e corta o trabalho por ordens
    // de grandeza (a base completa seria 105 x 32768 complexos).
    std::vector<int> bandStart;     // primeiro bin de rFFT usado
    std::vector<int> bandCount;     // quantos bins
    std::vector<int> bandOffset;    // deslocamento em `bands`
    std::vector<std::complex<float>> bands;
};

// Constroi a base a partir dos parametros. Devolve false se os parametros nao
// derem uma base valida.
bool buildCqtBasis (const CqtParams& params, CqtBasis& basis);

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

    //===== teste: o espectrograma CQT de um bloco a 44.100 Hz =====
    // Devolve [nBins, nFrames] com log1p(|CQT|). Nao depende do modelo ONNX:
    // permite verificar a transformada contra os valores do upstream
    // (librosa.cqt nos parametros de `preprocess_data.py`).
    juce::AudioBuffer<float> cqtForTest (const float* mono44100, int numSamples);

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
    // A base de wavelets (construida uma vez em reset() — e' grande).
    CqtBasis cqtBasis;
    bool cqtBasisValid = false;

    // Calcula o espectrograma CQT log-magnitude de uma janela de audio mono.
    // Devolve um AudioBuffer com nBins canais e nFrames amostras por canal:
    // cqt.getSample (bin, frame) = log1p(|CQT(bin, frame)|).
    //
    // O contrato do modelo e' o do upstream do librosa (ver o comentario do
    // CqtBasis): nesta taxa e com estes numeros, N = 32768 e o numero de
    // frames e' 1 + numSamples/hopLength.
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

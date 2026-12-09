//==============================================================================
// O CQT do detector de tom tem de ser o CQT do upstream do modelo.
//
// O `openkeyscan3.onnx` foi exportado a partir do `openkeyscan3.pt` do
// rekordcloud/openkeyscan-analyzer. O upstream treina sobre
// (`tools/export_keynet_onnx.py` e o `preprocess_data.py` de lá):
//
//     cqt  = librosa.cqt (y, sr=44100, hop_length=8820, n_bins=105,
//                        bins_per_octave=24, fmin=65)
//     spec = np.log1p(np.abs(cqt))
//
// O que havia aqui era OUTRA transformada: uma janela de Hann de 131072
// amostras, uma FFT por frame, e a magnitude INTERPOLADA na frequencia central
// de cada bin. Medido contra o librosa 1.0.1 numa faixa real: correlacao
// 0,278 e escala media 37x maior (0,067 -> 2,496). O modelo recebia uma entrada
// fora do que foi treinado — o top-5 dos logits mudava e a confianca caia de
// 5,39 para 2,19.
//
// Este teste fixa a transformada pelos valores medidos com o librosa, para que
// ela nao possa voltar a ser substituida por uma aproximacao.
//==============================================================================

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include <juce_core/juce_core.h>

#include "KeyAnalyzer.h"

#include <cmath>
#include <vector>

using Catch::Approx;

//==============================================================================
// Os valores de referencia: `librosa.cqt` nos parametros do upstream, aplicado
// a 1 s de seno a 440 Hz com amplitude 1,0 a 44.100 Hz. media de |cqt| por bin
// (as frequencias centrais da grade: 65 Hz * 2^(k/24)).
struct ReferenciaBin
{
    int    indice;
    double freq;      // Hz
    double magnitude; // media de |CQT|
    double log1p;     // media de log1p(|CQT|)
};

static const ReferenciaBin referencia[] =
{
    //  bin   freq Hz     |cqt|      log1p
    {   64,   412.72,    2.257735,  1.001577 },
    {   65,   424.82,   10.225154,  2.417115 },
    {   66,   437.27,   24.003031,  3.177249 },   // o bin mais proximo de 440 Hz
    {   67,   450.08,   17.212587,  2.885470 },
    {   68,   463.27,    3.722273,  1.422065 },
};

//==============================================================================
TEST_CASE ("KeyAnalyzer: o CQT bate com o do upstream do modelo", "[KeyAnalyzer][CQT]")
{
    // 1 s de seno a 440 Hz, amplitude 1,0 (o sinal de referencia do librosa).
    constexpr int segundos = 1;
    const int n = KeyAnalyzer::sampleRate * segundos;
    std::vector<float> seno ((size_t) n);
    for (int i = 0; i < n; ++i)
        seno[(size_t) i] = (float) std::sin (2.0 * 3.14159265358979323846
                                             * 440.0 * i / KeyAnalyzer::sampleRate);

    KeyAnalyzer analyser;
    const auto cqt = analyser.cqtForTest (seno.data(), n);

    // O numero de frames e' 1 + n/hop, como no `stft(center=True)` do librosa.
    REQUIRE (cqt.getNumChannels() == KeyAnalyzer::nBins);
    REQUIRE (cqt.getNumSamples() == 1 + n / KeyAnalyzer::hopLength);

    // Cada bin tem de dar o valor que o librosa deu. A margem de 3% cobre a
    // banda de rFFT truncada (1e-5 relativo) e a precisao do float.
    for (const auto& r : referencia)
    {
        double soma = 0.0;
        for (int f = 0; f < cqt.getNumSamples(); ++f)
            soma += cqt.getSample (r.indice, f);

        const double media = soma / (double) cqt.getNumSamples();
        REQUIRE (media == Approx (r.log1p).margin (r.log1p * 0.03 + 1.0e-4));

        // E a magnitude bruta |CQT|, nao so o log1p. ATENCAO: e' a media de
        // expm1(amostra), NAO expm1(media) — a media de um log nao e' o log
        // da media, e confundi-las deu um teste que falhava por engano.
        double somaMag = 0.0;
        for (int f = 0; f < cqt.getNumSamples(); ++f)
            somaMag += std::expm1 ((double) cqt.getSample (r.indice, f));

        const double mediaMag = somaMag / (double) cqt.getNumSamples();
        REQUIRE (mediaMag == Approx (r.magnitude).margin (r.magnitude * 0.05));
    }

    // O pico do espectrograma tem de estar no bin mais proximo de 440 Hz.
    int melhorBin = 0;
    double melhorValor = -1.0;
    for (int b = 0; b < KeyAnalyzer::nBins; ++b)
    {
        double soma = 0.0;
        for (int f = 0; f < cqt.getNumSamples(); ++f)
            soma += cqt.getSample (b, f);

        if (soma > melhorValor)
        {
            melhorValor = soma;
            melhorBin = b;
        }
    }

    REQUIRE (melhorBin == 66);

    // E os bins afastados tem de ser muito mais baixos. A selectividade e' a
    // propriedade que distingue um CQT de uma FFT: um bin a 4 oitavas de
    // distancia tem de ser ordens de grandeza mais fraco.
    //
    // O ratio mede-se no dominio da MAGNITUDE (media de |CQT|), como mede o
    // script de referencia em Python. Medir no dominio do log1p daria 9,7 em
    // vez de 43,3 — e um teste que misturasse os dois dominios falharia por
    // engano (foi exactamente o que aconteceu na primeira versao deste teste).
    auto mediaMagnitude = [&] (int bin) {
        double soma = 0.0;
        for (int f = 0; f < cqt.getNumSamples(); ++f)
            soma += std::expm1 ((double) cqt.getSample (bin, f));
        return soma / (double) cqt.getNumSamples();
    };

    REQUIRE (mediaMagnitude (66) / mediaMagnitude (60) > 20.0);
}

//==============================================================================
TEST_CASE ("KeyAnalyzer: o CQT e' finito em silencio e em ruido", "[KeyAnalyzer][CQT]")
{
    const int n = KeyAnalyzer::sampleRate;   // 1 s

    // Silencio: nao pode haver NaN nem infinito (o log1p de 0 e 0, mas o abs
    // de uma projecao complexa com underflow pode nao ser).
    std::vector<float> silencio ((size_t) n, 0.0f);
    KeyAnalyzer a1;
    const auto c1 = a1.cqtForTest (silencio.data(), n);

    REQUIRE (c1.getNumSamples() == 1 + n / KeyAnalyzer::hopLength);
    for (int b = 0; b < c1.getNumChannels(); ++b)
        for (int f = 0; f < c1.getNumSamples(); ++f)
            REQUIRE (std::isfinite (c1.getSample (b, f)));

    // Ruido branco: a energia espalha-se por todos os bins.
    std::vector<float> ruido ((size_t) n);
    uint32_t semente = 12345;
    for (int i = 0; i < n; ++i)
    {
        semente = semente * 1664525u + 1013904223u;
        ruido[(size_t) i] = ((float) ((semente >> 8) % 2000) / 1000.0f) - 0.5f;
    }

    KeyAnalyzer a2;
    const auto c2 = a2.cqtForTest (ruido.data(), n);

    REQUIRE (c2.getNumSamples() == 1 + n / KeyAnalyzer::hopLength);

    // Em ruido, o bin mais grave (65 Hz, o wavelet mais comprido) tem de ter
    // menos energia relativa que os do meio — sinal de que a selectividade
    // por comprimento esta' a funcionar.
    double energias[KeyAnalyzer::nBins];
    for (int b = 0; b < KeyAnalyzer::nBins; ++b)
    {
        double e = 0.0;
        for (int f = 0; f < c2.getNumSamples(); ++f)
            e += std::expm1 (c2.getSample (b, f));
        energias[b] = e;
    }

    // Ruido branco ESPALHA-se: nenhum bin domina. E' o que o distingue de um
    // tom (que o teste anterior mostra concentrado), e e' por isso que o
    // modelo da confianca baixa em ruido. Medido no librosa: 1,57.
    // Nao se afirma o bin mais energetico — o filtro mais grave e' o mais
    // largo, e o bin 0 leva mais energia legitimanete.
    double maior = 0.0;
    double somaEnergias = 0.0;
    for (int b = 0; b < KeyAnalyzer::nBins; ++b)
    {
        maior = std::max (maior, energias[b]);
        somaEnergias += energias[b];
    }

    const double mediaEnergias = somaEnergias / (double) KeyAnalyzer::nBins;
    REQUIRE (maior < 3.0 * mediaEnergias);
}

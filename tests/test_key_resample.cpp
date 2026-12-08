//==============================================================================
// A TAXA DE AMOSTRAGEM do detector de tom.
//
// O modelo (openkeyscan3) foi treinado sobre um CQT a 44.100 Hz. A faixa
// pode estar noutra taxa, e o rekordbox passa 44.100 e 48.000 tal e qual
// (§13.7 do relatório RE) — o detector tem de fazer a conversão.
//
// O defeito que este teste fixa: o `KeyAnalyzer` era inicializado a 44.100 Hz
// FIXO, e o reamostrador interno (que só dispara quando a taxa declarada
// difere de 44.100) nunca arrancava. O mono a 48 kHz era analisado como se
// fosse a 44.100 Hz: o tom saía deslocado em +8,84% de frequência = +1,47
// semitons.
//
// O que se fixa:
//
//   1. Uma faixa a 48 kHz é reamostrada para 44.100 Hz e a sua frequência
//      sobrevive intacta (440 Hz continuam a ser 440 Hz).
//
//   2. O reamostrador é CONTÍNUO entre blocos: o mesmo sinal em 1 bloco e em
//      997 amostras dá o mesmo resultado. Reamostrar bloco a bloco punha uma
//      descontinuidade em cada fronteira.
//
//   3. A 44.100 Hz não há reamostragem — as amostras passam intactas.
//
//   4. O pipeline entrega ao observador a taxa NATIVA do ficheiro. Era a
//      ligação que faltava: com 44.100 Hz fixo, o reamostrador nunca
//      arrancava, por mais bem escrito que estivesse.
//==============================================================================

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_core/juce_core.h>

#include "KeyAnalyzer.h"
#include "TrackAnalysisPipeline.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <vector>

using Catch::Approx;

namespace
{
    // `seconds` segundos de seno a `frequency`, amostrados a `rate`.
    std::vector<float> tom (double rate, double seconds = 1.0, double frequency = 440.0)
    {
        const auto n = static_cast<int> (rate * seconds);
        std::vector<float> s (static_cast<size_t> (n));
        for (int i = 0; i < n; ++i)
            s[static_cast<size_t> (i)] = static_cast<float> (
                0.3 * std::sin (2.0 * juce::MathConstants<double>::pi * frequency * i / rate));
        return s;
    }

    // A frequencia medida por cruzamentos de zero ascendentes.
    double medirFrequencia (const std::vector<float>& s, double rate)
    {
        if (s.size() < 64)
            return 0.0;

        const auto margin = s.size() / 10;
        int crossings = 0;
        for (size_t i = margin; i + 1 < s.size() - margin; ++i)
            if (s[i] <= 0.0f && s[i + 1] > 0.0f)
                ++crossings;

        const double seconds = static_cast<double> (s.size() - 2 * margin) / rate;
        return seconds > 0.0 ? static_cast<double> (crossings) / seconds : 0.0;
    }

    std::unique_ptr<juce::AudioFormatManager> createFormatManager()
    {
        auto fm = std::make_unique<juce::AudioFormatManager>();
        fm->registerBasicFormats();
        return fm;
    }

    // Um WAV de cliques a `rate`, para o teste de ligacao.
    juce::File writeClickWav (double bpm, double seconds, double sampleRate)
    {
        const auto tmpDir = juce::File::getSpecialLocation (juce::File::tempDirectory);
        const auto file = tmpDir.getChildFile ("djdeck_keyrate_"
                                                + juce::String (juce::jmax (1, (int) (sampleRate / 1000.0)))
                                                + "_" + juce::String ((int) (bpm * 10.0)) + ".wav");
        if (file.existsAsFile())
            file.deleteFile();

        std::unique_ptr<juce::OutputStream> fileStream (file.createOutputStream());
        juce::AudioFormatWriterOptions options;
        options = options.withSampleRate (sampleRate).withNumChannels (1).withBitsPerSample (16);
        std::unique_ptr<juce::AudioFormatWriter> writer (
            createFormatManager()->getDefaultFormat()->createWriterFor (fileStream, options));

        if (writer == nullptr)
            return {};

        const int total = (int) (sampleRate * seconds);
        const double period = 60.0 / bpm;
        juce::AudioBuffer<float> buffer (1, 4096);

        int written = 0;
        while (written < total)
        {
            const int n = juce::jmin (4096, total - written);
            for (int i = 0; i < n; ++i)
            {
                const double t = (double) (written + i) / sampleRate;
                const double phase = std::fmod (t, period) / period;
                buffer.setSample (0, i, phase < 0.02 ? 0.8f : 0.0f);
            }

            writer->writeFromAudioSampleBuffer (buffer, 0, n);
            written += n;
        }

        writer = nullptr;
        return file;
    }
}

//==============================================================================
TEST_CASE ("KeyAnalyzer: uma faixa a 48 kHz e reamostrada e a frequencia sobrevive",
           "[KeyAnalyzer][Resample]")
{
    const auto entrada = tom (48000.0);

    KeyAnalyzer analyser;
    REQUIRE (analyser.initialise (48000.0));
    analyser.pushSamples (entrada.data(), static_cast<int> (entrada.size()));

    const auto& saida = analyser.resampledMonoForTest();

    // 1 s a 48 kHz -> 44.100 amostras (o LOOKAHEAD do interpolador pode
    // deixar as ultimas para a chamada seguinte).
    REQUIRE (saida.size() >= 44100 - 32);
    REQUIRE (saida.size() <= 44100);

    // A frequencia tem de sobreviver intacta. Antes da correccao, o mono a
    // 48 kHz era analisado como se fosse a 44.100 Hz: +8,84% de frequencia,
    // ou seja +1,47 semitons no tom.
    REQUIRE (medirFrequencia (saida, 44100.0) == Approx (440.0).margin (5.0));
}

//==============================================================================
TEST_CASE ("KeyAnalyzer: o reamostrador e' continuo entre blocos", "[KeyAnalyzer][Resample]")
{
    const auto entrada = tom (48000.0);

    // De uma vez.
    KeyAnalyzer umaVez;
    REQUIRE (umaVez.initialise (48000.0));
    umaVez.pushSamples (entrada.data(), static_cast<int> (entrada.size()));
    const auto& a = umaVez.resampledMonoForTest();

    // Em blocos de 997.
    KeyAnalyzer porBlocos;
    REQUIRE (porBlocos.initialise (48000.0));
    constexpr int bloco = 997;
    for (size_t i = 0; i < entrada.size(); i += static_cast<size_t> (bloco))
    {
        const auto n = std::min (static_cast<size_t> (bloco), entrada.size() - i);
        porBlocos.pushSamples (entrada.data() + i, static_cast<int> (n));
    }
    const auto& b = porBlocos.resampledMonoForTest();

    // O mesmo numero de amostras e O MESMO sinal. Reamostrar bloco a bloco
    // (o defeito anterior) punha uma descontinuidade em cada fronteira.
    REQUIRE (a.size() == b.size());
    REQUIRE (a.size() > 0);

    size_t primeiroDivergente = 0;
    double maxDiff = 0.0;
    for (size_t i = 0; i < a.size(); ++i)
    {
        const double d = std::fabs ((double) b[i] - (double) a[i]);
        if (d > maxDiff)
            maxDiff = d;
        if (d > 1.0e-6 && primeiroDivergente == 0)
            primeiroDivergente = i;
    }

    INFO ("primeira divergencia no indice " << primeiroDivergente << " de " << a.size()
          << "; divergencia maxima " << maxDiff
          << "; fronteira do primeiro bloco em " << (size_t) (997.0 * 44100.0 / 48000.0));

    for (size_t i = 0; i < a.size(); ++i)
        REQUIRE (b[i] == Approx (a[i]).margin (1.0e-6));
}

//==============================================================================
TEST_CASE ("KeyAnalyzer: a 44,1 kHz passa sem reamostragem", "[KeyAnalyzer][Resample]")
{
    const auto entrada = tom (44100.0, 0.25);

    KeyAnalyzer analyser;
    REQUIRE (analyser.initialise (44100.0));
    analyser.pushSamples (entrada.data(), static_cast<int> (entrada.size()));

    const auto& saida = analyser.resampledMonoForTest();
    REQUIRE (saida.size() == entrada.size());
    for (size_t i = 0; i < saida.size(); ++i)
        REQUIRE (saida[i] == entrada[i]);   // passa intacto, byte a byte
}

//==============================================================================
TEST_CASE ("Pipeline: o observador recebe a taxa NATIVA do ficheiro",
           "[KeyAnalyzer][Resample]")
{
    const auto file = writeClickWav (128.0, 1.0, 48000.0);
    REQUIRE (file.existsAsFile());

    auto formatManager = createFormatManager();
    TrackAnalysisPipeline pipeline (*formatManager);

    double taxaVista = 0.0;
    int blocos = 0;
    pipeline.addBlockObserver ([&] (const juce::AudioBuffer<float>&, juce::int64, double rate)
    {
        if (taxaVista == 0.0)
            taxaVista = rate;
        ++blocos;
    });

    pipeline.analyse (file, 1, nullptr, nullptr);

    REQUIRE (taxaVista == Approx (48000.0));
    REQUIRE (blocos > 0);

    // E a 44.100 Hz, a taxa nativa e' 44.100.
    const auto file44 = writeClickWav (128.0, 1.0, 44100.0);
    REQUIRE (file44.existsAsFile());

    TrackAnalysisPipeline pipeline44 (*formatManager);
    double taxaVista44 = 0.0;
    pipeline44.addBlockObserver ([&] (const juce::AudioBuffer<float>&, juce::int64, double rate)
    {
        if (taxaVista44 == 0.0)
            taxaVista44 = rate;
    });

    pipeline44.analyse (file44, 2, nullptr, nullptr);
    REQUIRE (taxaVista44 == Approx (44100.0));

    file.deleteFile();
    file44.deleteFile();
}

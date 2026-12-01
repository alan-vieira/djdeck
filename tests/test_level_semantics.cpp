//==============================================================================
// Testes de nivel do deck (D1).
//
// D1: o codigo e os comentarios diziam "RMS", mas a medicao era de PICO —
// `juce::AudioBuffer::getMagnitude()` devolve o valor absoluto MAXIMO do
// trecho, nao a raiz da media quadratica. A documentacao do layout
// (docs/DOCUMENTACAO_LAYOUT_UI.md, secao 5.7) repetia o mesmo erro.
//
// O medidor e de PICO por decisao: e o que o DJ precisa ver (o pico que
// clipa o sinal) e e o que o LED de clip assume (`incoming > -0.1f`).
// Estes testes fixam essa semantica para que ninguem a mude em silencio.
//
// Escritos ANTES do codigo de producao (RED -> GREEN).
//==============================================================================
#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include "DeckPlayer.h"

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_core/juce_core.h>

#include <cmath>

using Catch::Approx;

namespace
{
juce::AudioFormatManager& formatManager()
{
    static juce::AudioFormatManager fm;
    static bool registered = false;
    if (! registered)
    {
        fm.registerBasicFormats();
        registered = true;
    }
    return fm;
}

// WAV MONO com uma senoide de amplitude `amplitude` — o pico e `amplitude`
// e o RMS e amplitude/sqrt(2). A distincao entre os dois e o que o teste
// mede.
juce::File writeSineWav (float amplitude, double seconds = 1.0, double sampleRate = 44100.0)
{
    const int n = (int) (sampleRate * seconds);

    juce::AudioBuffer<float> buffer (1, n);
    for (int i = 0; i < n; ++i)
    {
        const float v = amplitude * std::sin (2.0f * juce::MathConstants<float>::pi * 1000.0f * (float) i / (float) sampleRate);
        buffer.setSample (0, i, v);
    }

    auto file = juce::File::getSpecialLocation (juce::File::tempDirectory)
                    .getChildFile ("djdeck_d1_nivel.wav");
    if (file.existsAsFile())
        file.deleteFile();

    juce::WavAudioFormat wav;
    juce::AudioFormatWriterOptions options;
    options = options.withSampleRate (sampleRate).withNumChannels (1).withBitsPerSample (16);

    std::unique_ptr<juce::OutputStream> stream { file.createOutputStream().release() };
    REQUIRE (stream != nullptr);

    auto writer = wav.createWriterFor (stream, options);
    REQUIRE (writer != nullptr);
    REQUIRE (writer->writeFromAudioSampleBuffer (buffer, 0, n));
    writer.reset();

    return file;
}

// Le o nivel publicado pelo DeckPlayer depois de alguns blocos.
float publishedLevelDb (DeckPlayer& player, int blockSize = 512, int blocks = 12)
{
    juce::AudioBuffer<float> buffer (2, blockSize);

    for (int b = 0; b < blocks; ++b)
    {
        buffer.clear();
        juce::AudioSourceChannelInfo info { &buffer, 0, blockSize };
        player.getNextAudioBlock (info);
    }

    return player.getLevelDb (0);
}
}

//==============================================================================
TEST_CASE ("D1: o nivel publicado e o PICO do bloco, nao o RMS", "[debt][D1]")
{
    const float amplitude = 0.5f;   // -6,02 dBFS de pico; RMS seria -9,03 dBFS
    const auto wav = writeSineWav (amplitude);
    REQUIRE (wav.existsAsFile());

    DeckPlayer player { formatManager() };
    player.prepareToPlay (512, 44100.0);
    // O deck arranca com o ganho a 0,5 (o fader do mixer nao esta em unity):
    // sem o fixar, a medicao seria 6 dB abaixo do sinal e o teste mediria o
    // ganho, nao a semantica do medidor.
    player.setGain (1.0f);
    player.loadURL (juce::URL (wav));
    player.start();

    const auto level = publishedLevelDb (player);

    // Pico: 20*log10(0,5) = -6,02 dB. RMS: 20*log10(0,5/sqrt(2)) = -9,03 dB.
    // O teste aceita +-0,5 dB de margem (o bloco pode nao apanhar o maximo
    // exato da senoide).
    REQUIRE (level == Approx (-6.02f).margin (0.5f));

    // E explicitamente: o valor NAO pode ser o RMS (-9,03 dB).
    REQUIRE (level > -7.5f);

    player.stop();
    wav.deleteFile();
}

//==============================================================================
TEST_CASE ("D1: o nivel publicado acompanha a amplitude do sinal", "[debt][D1]")
{
    const auto wav = writeSineWav (0.25f);   // -12,04 dBFS de pico
    REQUIRE (wav.existsAsFile());

    DeckPlayer player { formatManager() };
    player.prepareToPlay (512, 44100.0);
    player.setGain (1.0f);
    player.loadURL (juce::URL (wav));
    player.start();

    const auto level = publishedLevelDb (player);

    // Metade da amplitude -> 6 dB menos. Com RMS a conta seria a mesma
    // (a escala e a mesma), por isso este caso fixa a ESCALA, enquanto o
    // caso anterior fixa a SEMANTICA (pico vs RMS).
    REQUIRE (level == Approx (-12.04f).margin (0.5f));

    player.stop();
    wav.deleteFile();
}

//==============================================================================
TEST_CASE ("D1: silencio publica o piso de -100 dB", "[debt][D1]")
{
    DeckPlayer player { formatManager() };
    player.prepareToPlay (512, 44100.0);

    // Sem faixa carregada: o buffer fica em silencio.
    const auto level = publishedLevelDb (player);

    REQUIRE (level <= -60.0f);
}


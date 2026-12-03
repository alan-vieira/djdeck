//==============================================================================
// A troca de motor (key lock <-> vinyl) nao pode dar um tranco.
//
// O que acontece (medido, nao suposto):
//
//   Em key lock, o motor de tempo (Signalsmith) tem uma LATENCIA: o que sai
//   do motor é o audio que entrou ha ~13 ms. O transporte, por isso, esta
//   ~13 ms à frente do que se ouve.
//
//   Ao trocar de motor, o buffer do motor é descartado. O outro motor
//   (resampling) le do transporte na posicao ACTUAL — logo, o audio salta
//   ~13 ms PARA A FRENTE: um tranco audivel.
//
// A correcção: ao comutar, o transporte anda exactamente o que a latencia do
// motor mudou. Entra no key lock -> o transporte avanca L; sai -> recua L.
// Assim a posicao audivel nao muda e a troca nao se ouve.
//
// O teste mede a DESCONTINUIDIDADE (o maior salto entre samples vizinhos)
// ao voltar ao vinyl, e compara-a com a descontinuidade de regime (o mesmo
// motor, sem troca). Um tranco aparece como um salto grande; uma troca
// correcta fica dentro da variacao normal do sinal.
//==============================================================================

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include "DeckPlayer.h"

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_audio_formats/juce_audio_formats.h>

#include <cmath>
#include <vector>

using Catch::Approx;

namespace
{
    constexpr double sampleRate = 44100.0;
    constexpr int blockSize = 512;

    // WAV com uma senoide — o ficheiro e' APAGADO antes de escrever (o
    // `juce::File::createOutputStream()` nao trunca).
    juce::File sineWav (double lengthSeconds, double frequency)
    {
        auto file = juce::File::getSpecialLocation (juce::File::tempDirectory)
                        .getChildFile ("djdeck_modeswitch_sine.wav");

        const int n = static_cast<int> (sampleRate * lengthSeconds);

        juce::AudioBuffer<float> buffer (2, n);
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < n; ++i)
                buffer.setSample (ch, i,
                                  static_cast<float> (0.5 * std::sin (2.0 * juce::MathConstants<double>::pi
                                                                     * frequency * i / sampleRate)));

        juce::WavAudioFormat wav;
        juce::AudioFormatWriterOptions options;
        options = options.withSampleRate (sampleRate).withNumChannels (2).withBitsPerSample (16);

        if (file.existsAsFile())
            file.deleteFile();

        std::unique_ptr<juce::OutputStream> stream { file.createOutputStream().release() };
        auto writer = wav.createWriterFor (stream, options);

        if (writer != nullptr)
        {
            writer->writeFromAudioSampleBuffer (buffer, 0, n);
            writer = nullptr;
        }

        stream.reset();

        return file;
    }

    // O maior salto entre samples vizinhos de uma serie.
    double maxDelta (const std::vector<float>& samples)
    {
        double worst = 0.0;
        for (size_t i = 1; i < samples.size(); ++i)
            worst = juce::jmax (worst, (double) std::abs (samples[i] - samples[i - 1]));
        return worst;
    }

    // Puxa `blocks` blocos e devolve os samples do canal 0.
    std::vector<float> pull (DeckPlayer& player, int blocks)
    {
        juce::AudioBuffer<float> buffer (2, blockSize);
        juce::AudioSourceChannelInfo info (&buffer, 0, blockSize);

        std::vector<float> samples;
        samples.reserve (static_cast<size_t> (blocks * blockSize));

        for (int b = 0; b < blocks; ++b)
        {
            player.getNextAudioBlock (info);
            samples.insert (samples.end(),
                            buffer.getReadPointer (0),
                            buffer.getReadPointer (0) + blockSize);
        }

        return samples;
    }
}

//==============================================================================
TEST_CASE ("DeckPlayer: comutar de key lock para vinyl nao da um tranco",
           "[KeyLock][ModeSwitch]")
{
    const auto wav = sineWav (5.0, 220.0);
    REQUIRE (wav.existsAsFile());

    juce::AudioFormatManager formatManager;
    formatManager.registerBasicFormats();

    DeckPlayer player { formatManager };
    player.prepareToPlay (blockSize, sampleRate);
    player.loadURL (juce::URL (wav));
    REQUIRE (player.getLengthInSeconds() > 1.0);

    player.setSpeed (1.0);
    player.start();

    // ---- Regime: vinyl, sem troca. A descontinuidade de referencia. ----
    const auto regime = pull (player, 20);
    REQUIRE (regime.size() > 1000);
    const auto deltaRegime = maxDelta (regime);
    REQUIRE (deltaRegime > 0.0);

    // ---- Entra no key lock: o motor tem de arrancar sem tranco. ----
    player.setSpeedMode (DeckPlayer::SpeedMode::keyLock);
    const auto aoEntrar = pull (player, 10);
    const auto emKeyLock = pull (player, 40);

    // O motor tem de estar a produzir audio (nao silencio).
    double peak = 0.0;
    for (auto s : emKeyLock)
        peak = juce::jmax (peak, (double) std::abs (s));
    REQUIRE (peak > 0.05);

    // Comparacao DENTRO do key lock: o arranque (com o motor a arrancar e o
    // pre-roll a encher) contra o regime do mesmo motor. O motor de tempo
    // tem artifacts proprios (o STFT), por isso a comparacao tem de ser
    // com ele, nao com o vinyl.
    const auto deltaArranque = maxDelta (aoEntrar);
    const auto deltaRegimeKeyLock = maxDelta (emKeyLock);
    INFO ("delta arranque key lock = " << deltaArranque
         << ", delta regime key lock = " << deltaRegimeKeyLock);
    REQUIRE (deltaArranque < deltaRegimeKeyLock * 2.0);

    // ---- Volta ao vinyl: aqui é que o tranco aparecia. ----
    player.setSpeedMode (DeckPlayer::SpeedMode::vinyl);
    const auto depois = pull (player, 20);

    const auto deltaDepois = maxDelta (depois);

    // O salto maximo depois da troca tem de ser da ordem do salto de regime.
    // Sem a correcao, o transporte salta ~13 ms de audio: o salto medido
    // seria varias vezes o de regime (a senoide muda de fase num salto de
    // 13 ms e o conteudo e' praticamente diferente).
    INFO ("delta de regime = " << deltaRegime << ", delta depois da troca = " << deltaDepois);
    REQUIRE (deltaDepois < deltaRegime * 2.0);

    // E a posicao audivel nao pode ter saltado (o desenho do deck).
    const auto posAntes = player.getAudiblePositionInSeconds();
    player.setSpeedMode (DeckPlayer::SpeedMode::keyLock);
    pull (player, 20);
    const auto posEmKeyLock = player.getAudiblePositionInSeconds();
    player.setSpeedMode (DeckPlayer::SpeedMode::vinyl);
    const auto posDepois = player.getAudiblePositionInSeconds();

    INFO ("posicao audivel: key lock = " << posEmKeyLock << ", depois = " << posDepois);
    REQUIRE (posDepois == Approx (posEmKeyLock).margin (0.05));

    player.stop();
    wav.deleteFile();
}
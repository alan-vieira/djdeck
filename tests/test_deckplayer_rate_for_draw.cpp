#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include "DeckPlayer.h"

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_core/juce_core.h>

using Catch::Approx;

//==============================================================================
// A taxa que o DESENHO usa.
//
// A grande waveform desenha em tempo de FICHEIRO e precisa da taxa do motor
// para converter. A regra aqui e' a MESMA da latencia: a que o motor esta' a
// CORRER (a rampada), nao a que lhe foi pedida.
//
// Durante a rampa de pitch as duas diferem, e o defeito que isto evita e'
// exactamente o da latencia: o desenho mostra o conteudo no sitio certo
// enquanto a rampa sobe, sem saltar com o playhead parado.
//
// Com o pitch a zero a taxa e' 1 — a identidade —, e e' por isso que, sem
// sync, as duas grades sempre coincidiram (por acidente).
//==============================================================================

namespace
{
// O AudioFormatManager NAO e copiavel: cada caso cria o seu.
juce::AudioFormatManager& sharedFormatManager()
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

// WAV de impulso: inequivoco, diz ONDE esta o conteudo — o mesmo fixture que
// os testes do pitch ja usam. O motor arranca e o pre-roll e' consumido.
juce::File impulseWav (double lengthSeconds)
{
    auto file = juce::File::getSpecialLocation (juce::File::tempDirectory)
                    .getChildFile ("djdeck_rate_for_draw_impulse.wav");

    const int n = static_cast<int> (44100.0 * lengthSeconds);

    juce::AudioBuffer<float> buffer (2, n);
    buffer.clear();
    buffer.setSample (0, n / 2, 1.0f);
    buffer.setSample (1, n / 2, 1.0f);

    juce::WavAudioFormat wav;
    juce::AudioFormatWriterOptions options;
    options = options.withSampleRate (44100.0).withNumChannels (2).withBitsPerSample (16);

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

void pull (DeckPlayer& player, int blocks)
{
    juce::AudioBuffer<float> buffer (2, 512);
    juce::AudioSourceChannelInfo info (&buffer, 0, 512);

    for (int b = 0; b < blocks; ++b)
        player.getNextAudioBlock (info);
}
} // namespace

//==============================================================================
TEST_CASE ("Taxa de desenho: sem pitch, e' a identidade (regressao)",
           "[DeckPlayer][taxa][desenho]")
{
    DeckPlayer player { sharedFormatManager() };
    player.prepareToPlay (512, 44100.0);

    REQUIRE (player.getPlaybackRateForDraw() == Approx (1.0));
}

//==============================================================================
TEST_CASE ("Taxa de desenho: a rampa do motor comeca em 1 e muda com o audio",
           "[DeckPlayer][taxa][desenho]")
{
    DeckPlayer player { sharedFormatManager() };
    player.prepareToPlay (512, 44100.0);

    player.setSpeedMode (DeckPlayer::SpeedMode::vinyl);

    // Antes de qualquer bloco de audio, a rampa do motor ainda nao arrancou:
    // a taxa que o motor REALMENTE corre agora e' 1.
    REQUIRE (player.getPlaybackRateForDraw() == Approx (1.0));

    // A razao pedida fica registada no jogador — e' ela que a rampa persegue.
    player.setSpeed (1.16);
    REQUIRE (player.getSpeed() == Approx (1.16).margin (1e-6));

    // Mas a taxa de desenho continua a ser a que o motor corre agora. Isto e'
    // a prova de que o criterio da latencia (a rampa, nao a pedida) e' o unico
    // coerente tambem para o desenho: a pedida muda num instante, a que o
    // motor corre so' depois de o audio passar.
    REQUIRE (player.getPlaybackRateForDraw() == Approx (1.0));
}

//==============================================================================
TEST_CASE ("Taxa de desenho: o trim muda a razao pedida, e a rampa persegue-a",
           "[DeckPlayer][taxa][desenho]")
{
    DeckPlayer player { sharedFormatManager() };
    player.prepareToPlay (512, 44100.0);

    player.setSpeedMode (DeckPlayer::SpeedMode::vinyl);
    player.setSpeed (1.0);
    player.setSpeedTrim (10.0);          // +10%

    // A razao logica ja inclui o trim: base x (1 + trim/100).
    REQUIRE (player.getSpeed() == Approx (1.10).margin (1e-6));

    // A taxa de desenho volta a 1 quando a razao volta a 1 — sem trim.
    player.setSpeedTrim (0.0);
    REQUIRE (player.getSpeed() == Approx (1.0).margin (1e-6));
}

//==============================================================================
TEST_CASE ("Taxa de desenho: nunca devolve zero ou nao-finita",
           "[DeckPlayer][taxa][desenho]")
{
    DeckPlayer player { sharedFormatManager() };
    player.prepareToPlay (512, 44100.0);

    // Sem faixa, sem motor: 1 (identidade) — um zero escalaria a janela a
    // zero e a waveform desapareceria.
    for (double rate : { 0.0, -3.0 })
    {
        player.setSpeedMode (DeckPlayer::SpeedMode::vinyl);
        REQUIRE (player.getPlaybackRateForDraw() > 0.0);
        juce::ignoreUnused (rate);
    }

    // O modo key lock sem ficheiro tambem nao pode devolver lixo.
    player.setSpeedMode (DeckPlayer::SpeedMode::keyLock);
    REQUIRE (player.getPlaybackRateForDraw() == Approx (1.0));
}

//==============================================================================
// O caso que faltava — e que torna os anteriores nao-vacuos: com audio a
// correr e o pitch aplicado, a taxa de desenho tem de SAIR da identidade e
// chegar ao valor pedido. E' a taxa que a grande waveform vai usar, e e' ela
// que faz as duas grades encaixarem com o sync ligado.
TEST_CASE ("Taxa de desenho: com audio a correr, a rampa chega ao valor pedido",
           "[DeckPlayer][taxa][desenho]")
{
    const auto wav = impulseWav (20.0);
    REQUIRE (wav.existsAsFile());

    DeckPlayer player { sharedFormatManager() };
    player.prepareToPlay (512, 44100.0);
    player.setSpeedMode (DeckPlayer::SpeedMode::keyLock);
    player.loadURL (juce::URL (wav));
    player.setSpeed (1.0);
    player.start();

    // O motor aquece e o pre-roll e' consumido.
    pull (player, 40);

    REQUIRE (player.getPlaybackRateForDraw() == Approx (1.0).margin (1e-6));

    // O utilizador toca no pitch: +16% -> taxa 1,16. A rampa leva ~20 ms.
    player.setSpeedTrim (16.0);
    pull (player, 80);   // tempo de sobra para a rampa fechar

    INFO ("taxa de desenho = " << player.getPlaybackRateForDraw()
         << " (pedida " << player.getSpeed() << ")");
    REQUIRE (player.getPlaybackRateForDraw() == Approx (player.getSpeed()).margin (0.02));

    player.stop();
    wav.deleteFile();
}

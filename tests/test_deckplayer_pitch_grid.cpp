//==============================================================================
// O PITCH e a GRADE de batidas.
//
// O que se fixa aqui:
//
//   1. A posicao AUDIVEL (o que o deck mostra, e o que o sync mede) nao pode
//      SALTAR quando o utilizador toca no pitch.
//
//   2. A FASE do deck dentro da SUA grade — a mesma medida que o sync usa
//      (`beatPhaseAt`) — nao pode SALTAR quando o utilizador toca no pitch.
//
// A CAUSA (medida, nao suposta):
//
//   A latencia do motor de tempo DEPENDE da taxa:
//
//       latencia(R) = inputLatency + R * outputLatency
//
//   (MEDIDO a 44100, split=true: inputLatency = 2646, outputLatency = 3969.)
//
//       R = 1,00 -> 6615 samples = 150,0 ms
//       R = 1,16 -> 7250 samples = 164,4 ms
//
//   A diferenca e' 635 samples = 14,4 ms de FICHEIRO.
//
//   O MOTOR nao salta: a taxa e' rampada (20 ms) e o atraso do motor e' um
//   buffer de SAIDA de tamanho fixo — em samples de ficheiro so cresce
//   porque a taxa consome mais ficheiro por sample de saida.
//
//   O que salta e' a CONTA. `getAudiblePositionInSeconds()` desconta a
//   latencia calculada com a taxa ALVO (`currentSpeed`), que muda de
//   repente. A posicao reportada recua 14,4 ms no instante em que o pitch
//   muda — enquanto o conteudo continua exactamente onde estava.
//
//   E o que se ve e o que se ouve:
//
//     - o playhead recua no waveform, e a GRADE parece deslizar;
//     - a fase do sync (medida na posicao reportada) ganha um erro de
//       14,4 ms — que o servo NAO fecha, porque um erro de POSICAO nao se
//       fecha com velocidade (ver `DeckSyncController`).
//
// A CORRECAO: a latencia que se desconta tem de ser a do motor no INSTANTE
// (a taxa ACTUAL, a que a rampa vai buscando), e nao a da taxa que o motor
// vai ter daqui a 20 ms.
//==============================================================================

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include "DeckPlayer.h"
#include "BeatGrid.h"

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_audio_formats/juce_audio_formats.h>

#include <cmath>

using Catch::Approx;

namespace
{
    constexpr double sampleRate = 44100.0;
    constexpr int blockSize = 512;

    // WAV de IMPULSO: inequivoco, diz ONDE esta o conteudo.
    juce::File impulseWav (double lengthSeconds)
    {
        auto file = juce::File::getSpecialLocation (juce::File::tempDirectory)
                        .getChildFile ("djdeck_pitchgrid_impulse.wav");

        const int n = static_cast<int> (sampleRate * lengthSeconds);

        juce::AudioBuffer<float> buffer (2, n);
        buffer.clear();
        buffer.setSample (0, n / 2, 1.0f);
        buffer.setSample (1, n / 2, 1.0f);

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

    // Puxa `blocks` blocos: o motor aquece e o pre-roll e' consumido.
    void pull (DeckPlayer& player, int blocks)
    {
        juce::AudioBuffer<float> buffer (2, blockSize);
        juce::AudioSourceChannelInfo info (&buffer, 0, blockSize);

        for (int b = 0; b < blocks; ++b)
            player.getNextAudioBlock (info);
    }

    // Grade linear de 120 BPM (uma batida a cada 500 ms), em ms.
    BeatGrid grade120Bpm()
    {
        BeatGrid grid;
        grid.mode = BeatGridMode::linear;
        grid.source = BeatGridSource::detected;
        grid.bpm = 120.0;
        grid.confidence = 1.0;
        grid.firstDownbeatMs = 0;

        for (int i = 0; i < 40; ++i)
        {
            grid.beatTimesMs.add (static_cast<juce::int64> (i * 500));
            grid.downbeatFlags.add (i % 4 == 0);
        }

        return grid;
    }
}

//==============================================================================
TEST_CASE ("DeckPlayer: o pitch nao desloca a posicao audivel",
           "[KeyLock][Pitch][Grid]")
{
    const auto wav = impulseWav (20.0);
    REQUIRE (wav.existsAsFile());

    juce::AudioFormatManager formatManager;
    formatManager.registerBasicFormats();

    DeckPlayer player { formatManager };
    player.prepareToPlay (blockSize, sampleRate);
    player.setSpeedMode (DeckPlayer::SpeedMode::keyLock);
    player.loadURL (juce::URL (wav));
    player.setSpeed (1.0);
    player.start();

    // O motor aquece e o pre-roll e' consumido: a partir daqui a latencia do
    // motor esta em vigor.
    pull (player, 40);

    const auto antes = player.getAudiblePositionInSeconds();

    // O utilizador toca no pitch: +16% -> taxa 1,16.
    player.setSpeedTrim (16.0);

    const auto depois = player.getAudiblePositionInSeconds();

    INFO ("antes = " << antes << " s; depois = " << depois
         << " s; salto = " << ((depois - antes) * 1000.0) << " ms");

    // O conteudo nao saltou (o motor rampou a taxa), logo o que se REPORTA
    // nao pode saltar. Tolerancia de 1 ms.
    REQUIRE (std::abs (depois - antes) < 0.001);

    player.stop();
    wav.deleteFile();
}

//==============================================================================
TEST_CASE ("DeckPlayer: o pitch nao desloca a fase dentro da grade",
           "[KeyLock][Pitch][Grid]")
{
    const auto wav = impulseWav (20.0);
    REQUIRE (wav.existsAsFile());

    juce::AudioFormatManager formatManager;
    formatManager.registerBasicFormats();

    DeckPlayer player { formatManager };
    player.prepareToPlay (blockSize, sampleRate);
    player.setSpeedMode (DeckPlayer::SpeedMode::keyLock);
    player.loadURL (juce::URL (wav));
    player.setSpeed (1.0);
    player.start();

    pull (player, 40);

    const auto grid = grade120Bpm();

    const auto faseAntes = beatPhaseAt (grid, player.getAudiblePositionInSeconds());
    REQUIRE (faseAntes.valid);

    player.setSpeedTrim (16.0);

    const auto faseDepois = beatPhaseAt (grid, player.getAudiblePositionInSeconds());
    REQUIRE (faseDepois.valid);

    const auto salto = std::abs (faseDepois.fraction - faseAntes.fraction);

    INFO ("fase antes = " << faseAntes.fraction << "; depois = " << faseDepois.fraction
         << "; salto = " << (salto * 100.0) << "% de batida");

    // 14,4 ms num beat de 500 ms sao 2,9% de batida. A fase nao pode
    // saltar isso: e' a medida que o sync usa para alinhar os decks.
    REQUIRE (salto < 0.01);

    player.stop();
    wav.deleteFile();
}

//==============================================================================
// O CONTROLO: sem mudar o pitch, a posicao audivel tambem nao se mexe entre
// duas leituras seguidas. Se este teste falhar, o problema esta' na medicao
// e nao no pitch.
TEST_CASE ("DeckPlayer: sem pitch, a posicao audivel nao se mexe",
           "[KeyLock][Pitch][Grid][Controlo]")
{
    const auto wav = impulseWav (20.0);
    REQUIRE (wav.existsAsFile());

    juce::AudioFormatManager formatManager;
    formatManager.registerBasicFormats();

    DeckPlayer player { formatManager };
    player.prepareToPlay (blockSize, sampleRate);
    player.setSpeedMode (DeckPlayer::SpeedMode::keyLock);
    player.loadURL (juce::URL (wav));
    player.setSpeed (1.0);
    player.start();

    pull (player, 40);

    const auto antes = player.getAudiblePositionInSeconds();
    const auto depois = player.getAudiblePositionInSeconds();

    REQUIRE (std::abs (depois - antes) < 0.001);

    player.stop();
    wav.deleteFile();
}

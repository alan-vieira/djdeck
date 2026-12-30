#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include "DeckPlayer.h"

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_core/juce_core.h>

#include <atomic>
#include <cmath>
#include <thread>

using Catch::Approx;

//==============================================================================
// T4 (plano de testes 2026-12-28) — estresse de concorrencia GUI-write /
// audio-read no DeckPlayer.
//
// O que isto guarda:
//   (a) a licao do M13 — o ganho era escrito sem atomic e a thread de audio
//       lia-o em getNextAudioBlock (corrida de dados eliminada com
//       juce::Atomic<float> pendingGain);
//   (b) o contrato do WIP da rampa one-pole do filtro/EQ (commit do filtro
//       exponencial): a thread de GUI publica alvos nos atomicos
//       pendingGain/pendingEqLowDb/pendingEqMidDb/pendingEqHighDb/
//       pendingFilterAmount, e a thread de audio le-os um passo por bloco em
//       updateFilterCoefficientsIfNeeded. Martelar esses setters enquanto os
//       blocos correm e' exatamente o caminho novo sob pressao.
//
// O que o ASan do MSVC APANHA e o que NAO apanha (facto MEDIDO no T2, ver
// tools/run_sanitizers.ps1): o MSVC nao tem TSan nem UBSan no Windows — o
// unico sanitizador disponivel e o ASan (/fsanitize=address), que apanha OOB
// (classe D7) e UAF (classe A1). Corridas de dados em escalares NAO sao
// apanhadas por nenhum sanitizador MSVC. Por isso este teste e um GUARD de
// "sem crash / saida finita / encerramento limpo", nao um detector de racas.
//
// Contrato de threads (DeckPlayer.h):
//   - atomicos (thread-safe por contrato): pendingGain, pendingEq*Db,
//     pendingFilterAmount, speedMode, levelDb[].
//   - double SIMPLES (nao atomicos): baseSpeed, trimPercent (o pitch). O
//     setSpeedTrim escreve trimPercent; e um escalar benigno (sem tearing em
//     x64) e entra por mandato do plano ("ganho/pitch/EQ"). O guard aqui e
//     "nao rebenta" — nao ha como o ASan provar a ausencia de raca.
//
// Determinismo: varredura fixa (sem aleatoriedade). O timing da concorrencia e
// nao-determinista por natureza (e o proposito de um stress), mas as assercoes
// sao sobre invariantes (saida finita, sem crash, shutdown limpo), nao sobre
// timing — logo o teste nao e flaky.
//==============================================================================

namespace
{
// O AudioFormatManager NAO e copiavel: cada suite cria o seu (padrao dos
// testes de DeckPlayer existentes).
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

// WAV de impulso (mesmo fixture dos testes de pitch/rate): da conteudo real
// ao motor para o caminho de audio correr a serio durante o stress.
juce::File impulseWav (double lengthSeconds)
{
    auto file = juce::File::getSpecialLocation (juce::File::tempDirectory)
                    .getChildFile ("djdeck_audio_stress_impulse.wav");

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

// A thread de GUI martela os controlos numa varredura deterministica enquanto
// a main puxa blocos de audio. Corre ate guiStop ficar true.
void hammerControls (DeckPlayer& player, std::atomic<bool>& guiStop)
{
    int i = 0;
    while (! guiStop.load (std::memory_order_relaxed))
    {
        const double t = static_cast<double> (i % 2000) / 2000.0;   // 0..1
        player.setGain (t);                                          // 0..1
        player.setEqLowDb (-12.0 + 24.0 * t);                        // -12..+12 dB
        player.setEqMidDb (-12.0 + 24.0 * (1.0 - t));
        player.setEqHighDb (6.0 * std::sin (t * 6.28318530718));
        player.setFilterAmount (2.0 * t - 1.0);                      // -1..+1
        player.setSpeedTrim (32.0 * t - 16.0);                       // -16..+16 %
        ++i;
        if ((i & 255) == 0)
            std::this_thread::yield();   // cede o nucleo para nao faminta a main
    }
}

// Puxa `blocks` blocos de 512 amostras e conta as amostras NAO-finitas da
// saida (NaN/Inf de um motor instavel sob stress seriam a falha).
int pullAndCountNonFinite (DeckPlayer& player, int blocks)
{
    juce::AudioBuffer<float> buffer (2, 512);
    juce::AudioSourceChannelInfo info (&buffer, 0, 512);

    int nonFinite = 0;
    for (int b = 0; b < blocks; ++b)
    {
        player.getNextAudioBlock (info);
        for (int ch = 0; ch < 2; ++ch)
        {
            const auto* data = buffer.getReadPointer (ch);
            for (int s = 0; s < 512; ++s)
                if (! std::isfinite (data[s]))
                    ++nonFinite;
        }
    }
    return nonFinite;
}

// Aquece o motor + consome o pre-roll (como os outros testes de key lock),
// para o stress comecar com o motor ja a correr a serio.
void warmUp (DeckPlayer& player)
{
    juce::AudioBuffer<float> buf (2, 512);
    juce::AudioSourceChannelInfo info (&buf, 0, 512);
    for (int b = 0; b < 40; ++b)
        player.getNextAudioBlock (info);
}
} // namespace

//==============================================================================
TEST_CASE ("T4 stress: GUI martela ganho/EQ/filtro/pitch em key lock enquanto o audio puxa blocos — saida finita, sem crash",
           "[DeckPlayer][stress]")
{
    const auto wav = impulseWav (20.0);
    REQUIRE (wav.existsAsFile());

    DeckPlayer player { sharedFormatManager() };
    player.prepareToPlay (512, 44100.0);
    player.setSpeedMode (DeckPlayer::SpeedMode::keyLock);
    player.loadURL (juce::URL (wav));
    player.setSpeed (1.0);
    player.start();
    warmUp (player);

    std::atomic<bool> guiStop { false };
    std::thread gui { [&] { hammerControls (player, guiStop); } };

    const int nonFinite = pullAndCountNonFinite (player, 800);

    guiStop.store (true);
    gui.join();

    INFO ("amostras nao-finitas na saida = " << nonFinite);
    REQUIRE (nonFinite == 0);
    REQUIRE (std::isfinite (player.getGain()));

    // Encerramento limpo: stop + releaseResources nao podem dar UAF — e' a
    // classe A1 que o ASan apanha, e o motor key lock e' o que mais aloca.
    player.stop();
    player.releaseResources();

    wav.deleteFile();
}

//==============================================================================
TEST_CASE ("T4 stress: a mesma martiada em modo vinyl (sem time-stretch, resampler direto) — saida finita, sem crash",
           "[DeckPlayer][stress]")
{
    const auto wav = impulseWav (20.0);
    REQUIRE (wav.existsAsFile());

    DeckPlayer player { sharedFormatManager() };
    player.prepareToPlay (512, 44100.0);
    player.setSpeedMode (DeckPlayer::SpeedMode::vinyl);
    player.loadURL (juce::URL (wav));
    player.setSpeed (1.0);
    player.start();
    warmUp (player);

    std::atomic<bool> guiStop { false };
    std::thread gui { [&] { hammerControls (player, guiStop); } };

    const int nonFinite = pullAndCountNonFinite (player, 800);

    guiStop.store (true);
    gui.join();

    INFO ("amostras nao-finitas na saida = " << nonFinite);
    REQUIRE (nonFinite == 0);
    REQUIRE (std::isfinite (player.getGain()));

    player.stop();
    player.releaseResources();

    wav.deleteFile();
}
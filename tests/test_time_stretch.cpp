//==============================================================================
// A1: o contrato do motor de time-stretch.
//
// O motor e' o wrapper do Signalsmith Stretch 1.4.0: uma `juce::AudioSource`
// que devolve EXACTAMENTE o numero de samples que lhe pedem, consumindo
// `taxa × pedido` samples da fonte.
//
// O contrato verificado aqui e' deliberadamente minimo — a prova de QUALIDADE
// (pitch intacto, latencia) vive em `tests/test_time_stretch_quality.cpp`, na
// etapa A2. Aqui testa-se a forma da API; la mede-se o comportamento.
//
// Sem alocacao no callback: os buffers nascem em prepareToPlay().
//==============================================================================

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include "TimeStretchAudioSource.h"

#include <cmath>

using Catch::Approx;

namespace
{
    // Fonte artificial: 1.0 constante, 44100 Hz, mono promovido a stereo.
    class ConstantSource : public juce::AudioSource
    {
    public:
        void prepareToPlay (int, double) override {}
        void releaseResources() override {}
        void getNextAudioBlock (const juce::AudioSourceChannelInfo& info) override
        {
            for (int ch = 0; ch < info.buffer->getNumChannels(); ++ch)
                info.buffer->clear (ch, info.startSample, info.numSamples);
        }
    };
}

//==============================================================================
TEST_CASE ("TimeStretchAudioSource produz exatamente o numero de samples pedido",
           "[TimeStretch]")
{
    ConstantSource source;
    TimeStretchAudioSource stretch (source);

    stretch.prepareToPlay (512, 44100.0);

    juce::AudioBuffer<float> buffer (2, 512);
    juce::AudioSourceChannelInfo info (&buffer, 0, 512);

    for (int i = 0; i < 8; ++i)
    {
        stretch.getNextAudioBlock (info);
        REQUIRE (buffer.getNumSamples() == 512);
    }
}

//==============================================================================
TEST_CASE ("TimeStretchAudioSource aceita e devolve a razao",
           "[TimeStretch]")
{
    ConstantSource source;
    TimeStretchAudioSource stretch (source);
    stretch.prepareToPlay (512, 44100.0);

    stretch.setPlaybackRate (1.16);
    REQUIRE (stretch.getPlaybackRate() == Approx (1.16));

    stretch.setPlaybackRate (0.5);
    REQUIRE (stretch.getPlaybackRate() == Approx (0.5));

    stretch.setPlaybackRate (1.0);
    REQUIRE (stretch.getPlaybackRate() == Approx (1.0));
}

//==============================================================================
TEST_CASE ("TimeStretchAudioSource reporta latencia que depende da taxa",
           "[TimeStretch]")
{
    ConstantSource source;
    TimeStretchAudioSource stretch (source);
    stretch.prepareToPlay (512, 44100.0);

    REQUIRE (stretch.getInputLatencySamples() > 0);
    REQUIRE (stretch.getOutputLatencySamples() > 0);

    // A latencia no dominio do ARQUIVO depende da taxa:
    //   latencia(R) = inputLatency + R * outputLatency
    // (MEDIDO a 44100 Hz, split=true: inputLatency = 2646, outputLatency = 3969.)
    //
    // O VALOR numerico e' verificado por impulso na etapa A2
    // (tests/test_time_stretch_quality.cpp); aqui so se verifica a forma da
    // conta — um accessor fixo passaria este teste e falharia o de A2.
    const auto inLat = stretch.getInputLatencySamples();
    const auto outLat = stretch.getOutputLatencySamples();

    REQUIRE (stretch.getLatencyInFileSamples (1.0) == inLat + outLat);

    REQUIRE (stretch.getLatencyInFileSamples (1.16)
             == inLat + (int) std::lround (1.16 * outLat));

    REQUIRE (stretch.getLatencyInFileSamples (0.86)
             == inLat + (int) std::lround (0.86 * outLat));
}

//==============================================================================
TEST_CASE ("TimeStretchAudioSource aceita um reset para seek",
           "[TimeStretch]")
{
    ConstantSource source;
    TimeStretchAudioSource stretch (source);
    stretch.prepareToPlay (512, 44100.0);

    // Nao pode rebentar nem bloquear: o reset e' pedido para o proximo bloco.
    stretch.resetForSeek();

    juce::AudioBuffer<float> buffer (2, 512);
    juce::AudioSourceChannelInfo info (&buffer, 0, 512);
    stretch.getNextAudioBlock (info);

    REQUIRE (buffer.getNumSamples() == 512);
}
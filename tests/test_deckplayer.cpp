#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include "DeckPlayer.h"

using Catch::Approx;

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_core/juce_core.h>

static juce::AudioFormatManager& formatManager()
{
    static juce::AudioFormatManager fm;
    static bool registered = false;
    if (!registered)
    {
        fm.registerBasicFormats();
        registered = true;
    }
    return fm;
}

TEST_CASE("DeckPlayer::setGain / getGain - fader de canal", "[DeckPlayer]")
{
    DeckPlayer player(formatManager());

    player.setGain(0.5);
    REQUIRE(player.getGain() == Approx(0.5));

    player.setGain(1.0);
    REQUIRE(player.getGain() == Approx(1.0));

    player.setGain(0.0);
    REQUIRE(player.getGain() == Approx(0.0));

    // Clamp: valores fora de 0..1 sao limitados
    player.setGain(-5.0);
    REQUIRE(player.getGain() == Approx(0.0));

    player.setGain(2.0);
    REQUIRE(player.getGain() == Approx(1.0));
}

TEST_CASE("DeckPlayer::setChannelGain - ganho de canal (usado pelo MIXING)", "[DeckPlayer]")
{
    DeckPlayer player(formatManager());

    player.setChannelGain(0.3);
    REQUIRE(player.getGain() == Approx(0.3));

    player.setChannelGain(0.0);
    REQUIRE(player.getGain() == Approx(0.0));

    player.setChannelGain(1.0);
    REQUIRE(player.getGain() == Approx(1.0));
}

TEST_CASE("DeckPlayer::setTrimDb - gain de entrada em dB", "[DeckPlayer]")
{
    DeckPlayer player(formatManager());

    player.setTrimDb(0.0);
    REQUIRE(player.getTrimDb() == Approx(0.0));

    player.setTrimDb(6.0);
    REQUIRE(player.getTrimDb() == Approx(6.0));

    player.setTrimDb(-6.0);
    REQUIRE(player.getTrimDb() == Approx(-6.0));

    // Clamp: +12 dB e -12 dB sao os limites
    player.setTrimDb(20.0);
    REQUIRE(player.getTrimDb() == Approx(12.0));

    player.setTrimDb(-20.0);
    REQUIRE(player.getTrimDb() == Approx(-12.0));
}

TEST_CASE("DeckPlayer::setCrossfadeGain / getCrossfadeGain", "[DeckPlayer]")
{
    DeckPlayer player(formatManager());

    player.setCrossfadeGain(0.0);
    REQUIRE(player.getCrossfadeGain() == Approx(0.0));

    player.setCrossfadeGain(0.5);
    REQUIRE(player.getCrossfadeGain() == Approx(0.5));

    player.setCrossfadeGain(1.0);
    REQUIRE(player.getCrossfadeGain() == Approx(1.0));

    // Clamp
    player.setCrossfadeGain(-1.0);
    REQUIRE(player.getCrossfadeGain() == Approx(0.0));

    player.setCrossfadeGain(2.0);
    REQUIRE(player.getCrossfadeGain() == Approx(1.0));
}

TEST_CASE("DeckPlayer::setCue / isCue - estado PFL", "[DeckPlayer]")
{
    DeckPlayer player(formatManager());

    REQUIRE_FALSE(player.isCue());

    player.setCue(true);
    REQUIRE(player.isCue());

    player.setCue(false);
    REQUIRE_FALSE(player.isCue());
}

TEST_CASE("DeckPlayer::setSpeed / getSpeed - variacao de pitch", "[DeckPlayer]")
{
    DeckPlayer player(formatManager());

    player.setSpeed(1.0);
    REQUIRE(player.getSpeed() == Approx(1.0));

    player.setSpeed(0.5);
    REQUIRE(player.getSpeed() == Approx(0.5));

    // O player clampar em 0.01x .. 2.0x (0.01 evita ratio zero no
    // ResamplingAudioSource). O slider de pitch do deck expoe +-16%, que
    // mapeia para 0.84x .. 1.16x — bem dentro dessa faixa.
    player.setSpeed(3.0);  // acima do limite superior -> clamp em 2.0
    REQUIRE(player.getSpeed() == Approx(2.0));

    // Clamp abaixo do limite inferior
    player.setSpeed(0.001);
    REQUIRE(player.getSpeed() == Approx(0.01));

    // Clamp acima do limite superior
    player.setSpeed(10.0);
    REQUIRE(player.getSpeed() == Approx(2.0));

    // O pitch do deck (+-16%) deve passar sem clamp
    player.setSpeed(1.16);
    REQUIRE(player.getSpeed() == Approx(1.16));

    player.setSpeed(0.84);
    REQUIRE(player.getSpeed() == Approx(0.84));
}

TEST_CASE("DeckPlayer::setBpm / getBpm - BPM armazenado no player", "[DeckPlayer]")
{
    DeckPlayer player(formatManager());

    // Sem faixa carregada, BPM e zero.
    REQUIRE(player.getBpm() == Approx(0.0));

    // BPM lido da tag da faixa.
    player.setBpm(128.0);
    REQUIRE(player.getBpm() == Approx(128.0));

    // Outro valor.
    player.setBpm(90.5);
    REQUIRE(player.getBpm() == Approx(90.5));
}

TEST_CASE("DeckPlayer::setPositionRelative / getPositionRelative", "[DeckPlayer]")
{
    DeckPlayer player(formatManager());

    // Sem arquivo carregado, comprimento e zero -> posicao relativa e zero
    REQUIRE(player.getPositionRelative() == Approx(0.0));

    // Definir posicao relativa nao falha sem arquivo
    player.setPositionRelative(0.5);
    // Como nao ha arquivo, getLengthInSeconds() e 0, e a posicao permanece 0
    REQUIRE(player.getPositionRelative() == Approx(0.0));
}

//==============================================================================
// Task 9b: posicao AUDIVEL — a unica fonte de tempo para waveform, VU, jog
// e header.
//
// O getCurrentPosition() do transporte devolve o READ HEAD, que adianta em
// relacao ao audio audivel. Usar isso para desenhar o waveform faz a onda
// "adiantar" ~11-13 ms (medido) em relacao ao som — acima da tolerancia
// perceptual de fase (~10-20 ms) em musica pop.
//
// NOTA: os testes que medem o lead de verdade, a coerencia entre as DUAS
// waveforms e a coerencia com o VU vivem em tests/test_deck_sync.cpp (o
// arquivo DESIGNADO deste modulo de sincronizacao). Aqui ficam apenas as
// propriedades basicas que nao precisam de um arquivo carregado.

TEST_CASE("DeckPlayer::getEngineLatencySeconds - sem Key Lock e so o lead", "[DeckPlayer][Task9b]")
{
    DeckPlayer player(formatManager());

    // Sem o motor de time-stretch (Key Lock ainda nao implementado), a
    // latencia do motor e ZERO: so conta o lead do transporte.
    player.setSpeed(1.0);
    REQUIRE(player.getEngineLatencySeconds() == Approx(player.getTransportLeadSeconds()).margin(1e-9));

    player.setSpeed(1.16);
    REQUIRE(player.getEngineLatencySeconds() == Approx(player.getTransportLeadSeconds()).margin(1e-9));
}

TEST_CASE("DeckPlayer::getAudiblePositionInSeconds - posicao audivel atrasada do lead", "[DeckPlayer][Task9b]")
{
    DeckPlayer player(formatManager());

    // Sem faixa carregada, o transporte esta em 0 e a posicao audivel
    // NAO pode ser negativa (seria antes do inicio do arquivo).
    player.setSpeed(1.0);
    REQUIRE(player.getAudiblePositionInSeconds() >= Approx(0.0));

    // A posicao audivel e SEMPRE atrasada em relacao ao read head.
    // Com o player parado, o read head e 0 e a audivel tambem (clampada).
    REQUIRE(player.getPositionInSeconds() >= player.getAudiblePositionInSeconds());
}

TEST_CASE("DeckPlayer::getAudiblePositionRelative - mesma base da audivel", "[DeckPlayer][Task9b]")
{
    DeckPlayer player(formatManager());

    // Sem arquivo, comprimento e zero -> posicao relativa e zero.
    player.setSpeed(1.0);
    REQUIRE(player.getAudiblePositionRelative() == Approx(0.0));
}

TEST_CASE("DeckPlayer::applyGain combina trim x channelGain x crossfadeGain", "[DeckPlayer]")
{
    DeckPlayer player(formatManager());

    // Valores neutros: trim 0 dB (=1.0 linear), channelGain 1.0, crossfadeGain 1.0
    player.setTrimDb(0.0);
    player.setChannelGain(1.0);
    player.setCrossfadeGain(1.0);
    // applyGain e chamado internamente pelos setters; so verificamos que nao trava
    // e que os getters refletem os valores definidos.
    REQUIRE(player.getTrimDb() == Approx(0.0));
    REQUIRE(player.getGain() == Approx(1.0));
    REQUIRE(player.getCrossfadeGain() == Approx(1.0));
}

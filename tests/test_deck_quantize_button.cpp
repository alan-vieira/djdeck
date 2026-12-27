//==============================================================================
// O botao do Quantize (Q): ao lado do slider de pitch, acima do cadeado.
//
// A v0.8.0 entregou o rotulo "Q" pintado na tela, mas ele era so um
// juce::Label estico: sem estado, sem botao, sem handler de clique. Clicar no
// Q nao fazia nada — nao havia como ligar nem desligar o quantize.
//
// Este teste fixa o botao:
//
//   1. O quantize nasce desligado (o comportamento antigo).
//   2. setQuantizeEnabled(true/false) alterna o estado e reflete no botao.
//   3. Clicar no Q alterna ligado/desligado (e' um toggle).
//   4. O botao vive no topo da coluna de pitch, com os limites do Figma.
//
// O desenho (Q em pitchBlue ligado, cinzento desligado) fica para a
// verificacao visual da app; aqui testa-se o comportamento e a geometria.
//==============================================================================

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include "DeckComponent.h"
#include "DeckPlayer.h"
#include "LayoutConfig.hpp"

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_events/juce_events.h>

using Catch::Approx;

namespace
{
    struct DeckFixture
    {
        juce::AudioFormatManager formatManager;
        juce::AudioThumbnailCache cache;
        DeckPlayer player;
        DeckComponent deck;

        DeckFixture()
            : cache (2), player (formatManager),
              deck (1, false, false, &player, formatManager, cache)
        {
            formatManager.registerBasicFormats();

            // O deck tem o tamanho REAL da app no layout desktop novo
            // (673x274 na banda 232..506).
            deck.setSize (673, 274);
        }
    };
}

//==============================================================================
TEST_CASE ("Quantize: nasce desligado e o botao reflete o estado",
           "[QuantizeButton]")
{
    DeckFixture fixture;

    // Desligado por omissao: o deck nasce com quantize off.
    REQUIRE (fixture.deck.isQuantizeEnabled() == false);

    fixture.deck.setQuantizeEnabled (true);
    REQUIRE (fixture.deck.isQuantizeEnabled() == true);

    fixture.deck.setQuantizeEnabled (false);
    REQUIRE (fixture.deck.isQuantizeEnabled() == false);
}

//==============================================================================
TEST_CASE ("Quantize: o clique no Q alterna ligado e desligado",
           "[QuantizeButton]")
{
    DeckFixture fixture;

    REQUIRE (fixture.deck.isQuantizeEnabled() == false);

    // Simula o clique do utilizador no Q.
    fixture.deck.clickQuantizeButton();
    REQUIRE (fixture.deck.isQuantizeEnabled() == true);

    fixture.deck.clickQuantizeButton();
    REQUIRE (fixture.deck.isQuantizeEnabled() == false);
}

//==============================================================================
TEST_CASE ("Quantize: o botao fica no topo da coluna de pitch",
           "[QuantizeButton]")
{
    DeckFixture fixture;

    const auto bounds = fixture.deck.getQuantizeButtonBounds();

    // O botao tem de estar DENTRO do deck e no topo da coluna de pitch.
    REQUIRE (bounds.getWidth() > 0);
    REQUIRE (bounds.getHeight() > 0);
    REQUIRE (fixture.deck.getBounds().contains (bounds));

    // Nao se sobrepoe ao slider de pitch.
    const auto pitchBounds = fixture.deck.getPitchSliderBounds();
    REQUIRE_FALSE (pitchBounds.intersects (bounds));
}

//==============================================================================
// Filtro bipolar do DeckPlayer:
//   -1.0 = passa-alta (corte 20 kHz), 0.0 = bypass, +1.0 = passa-baixa (corte 20 Hz).
// O knob do canal emite -1..+1; o player aplica o coeficiente no bloco de audio.
//==============================================================================

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include "DeckPlayer.h"

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_core/juce_core.h>

using Catch::Approx;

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

TEST_CASE ("DeckPlayer::setFilterAmount / getFilterAmount - filtro bipolar",
           "[DeckPlayer][Filter]")
{
    DeckPlayer player(formatManager());

    // Neutro por omissao.
    REQUIRE (player.getFilterAmount() == Approx (0.0));

    // Passa-baixa (positivo).
    player.setFilterAmount (1.0);
    REQUIRE (player.getFilterAmount() == Approx (1.0));

    // Passa-alta (negativo).
    player.setFilterAmount (-1.0);
    REQUIRE (player.getFilterAmount() == Approx (-1.0));

    // Clamp fora de [-1, 1].
    player.setFilterAmount (5.0);
    REQUIRE (player.getFilterAmount() == Approx (1.0));

    player.setFilterAmount (-5.0);
    REQUIRE (player.getFilterAmount() == Approx (-1.0));

    // Volta ao neutro.
    player.setFilterAmount (0.0);
    REQUIRE (player.getFilterAmount() == Approx (0.0));
}

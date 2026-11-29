#pragma once

#include <juce_core/juce_core.h>
#include <juce_graphics/juce_graphics.h>

namespace djdeck
{
//==============================================================================
// Geometria pura do rodape do deck e da area de pads.
//
// Nao ha botao STOP nem setas << / >>: o proprio botao Play alterna
// play/pause, e a posicao e ajustada arrastando o slider. Este helper existe
// para que a geometria seja testavel sem instanciar DeckComponent (que puxa
// TagLib e a arvore de GUI inteira).
//==============================================================================
struct DeckTransportLayout
{
    juce::Rectangle<int> position; // slider horizontal de posicao da faixa
    juce::Rectangle<int> pads;     // grade de beat jump / hot cue do deck

    static DeckTransportLayout calculate (const juce::Rectangle<int>& deckBounds,
                                          int stripHeight,
                                          bool mirrored = false)
    {
        DeckTransportLayout layout;

        // ---- Slider de posicao no rodape ----
        const auto stripHeightSafe = juce::jlimit (0, deckBounds.getHeight(), stripHeight);
        auto deck = deckBounds;
        auto strip = deck.removeFromBottom (stripHeightSafe).reduced (8, 5);

        const auto sliderHeight = juce::jmin (12, strip.getHeight());
        layout.position = juce::Rectangle<int> (strip.getX(),
                                               strip.getY() + (strip.getHeight() - sliderHeight) / 2,
                                               strip.getWidth(), sliderHeight);

        // ---- Grade de pads no lado oposto ao jog ----
        // Deck 1 (mirrored=false) tem o jog a direita -> pads a esquerda.
        // Deck 2 (mirrored=true) tem o jog a esquerda -> pads a direita.
        const auto padsW = juce::jlimit (60, 160, deckBounds.getWidth() / 3);
        const auto padsH = juce::jlimit (40, 120, deckBounds.getHeight() / 2);

        const auto availableBelowWaveform = deckBounds.getHeight() - padsH - stripHeightSafe;
        const auto padsY = deckBounds.getY() + juce::jlimit (0, juce::jmax (0, availableBelowWaveform),
                                                             88);
        const auto padsX = mirrored ? deckBounds.getRight() - 12 - padsW
                                    : deckBounds.getX() + 12;

        layout.pads = juce::Rectangle<int> (padsX, padsY, padsW, padsH);

        return layout;
    }
};
} // namespace djdeck

#pragma once

//==============================================================================
// Geometria pura do rodape do deck e da area de pads, agora em Flex Box.
//
// Nao ha botao STOP nem setas << / >>: o proprio botao Play alterna
// play/pause, e a posicao e ajustada arrastando o slider.
//
// Estrutura Flex Box:
//   - Slider de posicao: faixa na parte inferior, altura fixa, centrado
//     verticalmente dentro da faixa.
//   - Grade de pads: no lado oposto ao jog (deck 1 = esquerda, deck 2 = direita).
//
//==============================================================================

#include <juce_core/juce_core.h>
#include <juce_graphics/juce_graphics.h>
#include <juce_gui_basics/juce_gui_basics.h>

struct DeckTransportLayout
{
    juce::Rectangle<int> position; // slider horizontal de posicao da faixa
    juce::Rectangle<int> pads;     // grade de beat jump / hot cue do deck

    static DeckTransportLayout calculate (const juce::Rectangle<int>& deckBounds,
                                          int stripHeight,
                                          bool mirrored = false,
                                          juce::Component* positionSliderComp = nullptr,
                                          juce::Component* padsComp = nullptr)
    {
        DeckTransportLayout layout;

        // ---- Slider de posicao no rodape ----
        const auto stripHeightSafe = juce::jlimit (0, deckBounds.getHeight(), stripHeight);
        auto strip = deckBounds;
        strip = strip.removeFromBottom (stripHeightSafe).reduced (8, 5);

        const auto sliderHeight = juce::jmin (12, strip.getHeight());

        // FLEX BOX: slider centrado verticalmente na faixa do rodape.
        juce::Component sliderPlaceholder;
        juce::FlexBox sliderCol;
        sliderCol.flexDirection = juce::FlexBox::Direction::column;
        sliderCol.justifyContent = juce::FlexBox::JustifyContent::center;
        sliderCol.alignItems = juce::FlexBox::AlignItems::center;

        if (positionSliderComp != nullptr)
            sliderCol.items.add (juce::FlexItem (*positionSliderComp)
                                     .withFlex (0.0f)
                                     .withWidth (static_cast<float> (strip.getWidth()))
                                     .withHeight (static_cast<float> (sliderHeight)));
        else
            sliderCol.items.add (juce::FlexItem (sliderPlaceholder)
                                     .withFlex (0.0f)
                                     .withWidth (static_cast<float> (strip.getWidth()))
                                     .withHeight (static_cast<float> (sliderHeight)));

        sliderCol.performLayout (strip);

        layout.position = positionSliderComp != nullptr
                              ? positionSliderComp->getBounds()
                              : juce::Rectangle<int> (strip.getX(),
                                                      strip.getY() + (strip.getHeight() - sliderHeight) / 2,
                                                      strip.getWidth(), sliderHeight);

        // ---- Grade de pads no lado oposto ao jog ----
        const auto padsW = juce::jlimit (60, 160, deckBounds.getWidth() / 3);
        const auto padsH = juce::jlimit (40, 120, deckBounds.getHeight() / 2);

        const auto availableBelowWaveform = deckBounds.getHeight() - padsH - stripHeightSafe;
        const auto padsY = deckBounds.getY() + juce::jlimit (0, juce::jmax (0, availableBelowWaveform),
                                                             88);
        const auto padsX = mirrored ? deckBounds.getRight() - 12 - padsW
                                    : deckBounds.getX() + 12;

        layout.pads = juce::Rectangle<int> (padsX, padsY, padsW, padsH);

        if (padsComp != nullptr)
            padsComp->setBounds (layout.pads);

        return layout;
    }
};
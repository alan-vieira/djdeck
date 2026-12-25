#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include "MockColors.h"

// ============================================================================
// LookAndFeels no padrao dos mockups do sandbox (flexbox_juce):
//
// - MockSliderLAF: rail fino de 2px (mock::rail) com cursor pequeno
//   arredondado, no lugar do thumb grande default do JUCE. Cursores px
//   reais dos mockups: volume 11.33x6 (mock 10), pitch 17.5x11.25 (mock
//   08), crossfader 8x18 (mock 10).
// - MockButtonLAF: botao arredondado com borda colorida (CUE laranja /
//   PLAY verde no mock 08) e texto bold branco, no lugar do TextButton
//   default cinzento.
//
// As assinaturas sao as da hierarquia LookAndFeel_V3/V4 do JUCE 9
// (coords int + SliderStyle + Slider&), verificadas no vendor tree.
// ============================================================================

class MockSliderLAF : public juce::LookAndFeel_V4
{
public:
    MockSliderLAF (float cursorWidthIn, float cursorHeightIn, bool horizontalIn)
        : cursorWidth (cursorWidthIn),
          cursorHeight (cursorHeightIn),
          horizontal (horizontalIn)
    {}

    // Rail: 2px centrado ao longo do eixo do slider.
    void drawLinearSliderBackground (juce::Graphics& g, int x, int y,
                                     int width, int height, float /*sliderPos*/,
                                     float /*minSliderPos*/, float /*maxSliderPos*/,
                                     juce::Slider::SliderStyle,
                                     juce::Slider&) override
    {
        g.setColour (mock::rail);
        if (horizontal)
            g.fillRoundedRectangle (static_cast<float> (x),
                                    static_cast<float> (y) + height / 2.0f - 1.0f,
                                    static_cast<float> (width), 2.0f, 1.0f);
        else
            g.fillRoundedRectangle (static_cast<float> (x) + width / 2.0f - 1.0f,
                                    static_cast<float> (y), 2.0f,
                                    static_cast<float> (height), 1.0f);
    }

    // Cursor: rect arredondado centrado na posicao do valor.
    void drawLinearSliderThumb (juce::Graphics& g, int x, int y,
                                int width, int height, float sliderPos,
                                float /*minSliderPos*/, float /*maxSliderPos*/,
                                juce::Slider::SliderStyle,
                                juce::Slider&) override
    {
        const auto cx = horizontal ? sliderPos
                                   : static_cast<float> (x) + width / 2.0f;
        const auto cy = horizontal ? static_cast<float> (y) + height / 2.0f
                                   : sliderPos;

        g.setColour (mock::trackRow);
        g.fillRoundedRectangle (cx - cursorWidth / 2.0f, cy - cursorHeight / 2.0f,
                                cursorWidth, cursorHeight, 2.0f);
    }

private:
    float cursorWidth;
    float cursorHeight;
    bool horizontal;
};

class MockButtonLAF : public juce::LookAndFeel_V4
{
public:
    // `circularIn`: CUE/PLAY do modulo do jog sao CIRCULARES no sandbox
    // (mock 08); GRID/MASTER da coluna de botoes do display ficam
    // arredondados (mock 07).
    MockButtonLAF (juce::Colour borderColorIn, bool circularIn = false)
        : borderColor (borderColorIn), circular (circularIn)
    {}

    // Mock 08: botao arredondado com borda colorida; o fundo vem de
    // buttonColourId (definido por botao no DeckComponent).
    void drawButtonBackground (juce::Graphics& g, juce::Button& button,
                               const juce::Colour& backgroundColour,
                               bool /*shouldDrawButtonAsHighlighted*/,
                               bool /*shouldDrawButtonAsDown*/) override
    {
        const auto shape = button.getLocalBounds().toFloat().reduced (0.5f);

        g.setColour (backgroundColour);
        if (circular)
            g.fillEllipse (shape);
        else
            g.fillRoundedRectangle (shape, 2.67f);

        g.setColour (borderColor);
        if (circular)
            g.drawEllipse (shape.reduced (0.5f), 1.0f);
        else
            g.drawRoundedRectangle (shape.reduced (0.5f), 2.67f, 1.0f);
    }

    // Texto bold 10 centrado.
    void drawButtonText (juce::Graphics& g, juce::TextButton& button,
                         bool /*shouldDrawButtonAsHighlighted*/,
                         bool /*shouldDrawButtonAsDown*/) override
    {
        g.setColour (button.findColour (juce::TextButton::textColourOffId));
        g.setFont (juce::Font (juce::FontOptions ("Segoe UI", 10.0f, juce::Font::bold)));
        g.drawFittedText (button.getButtonText(), button.getLocalBounds(),
                          juce::Justification::centred, 1);
    }

    // A borda e' mutavel: os pads cinza do mock 08 usam a propria instancia
    // para marcar cue definido com a borda laranja (feedback funcional).
    void setBorderColour (juce::Colour c) { borderColor = c; }

private:
    juce::Colour borderColor;
    bool circular;
};
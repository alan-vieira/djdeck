#include "ChannelStripComponent.h"
#include "MixerLayout.h"
#include "LayoutConfig.hpp"

//==============================================================================
ChannelStripComponent::ChannelStripComponent (DeckPlayer* playerToUse,
                                              bool mirroredToUse,
                                              int channelOffsetXArg)
    : player (playerToUse),
      mirrored (mirroredToUse),
      channelOffsetX (channelOffsetXArg)
{
    // ---- Knobs ----
    trimKnob.setRange (-12.0f, 12.0f);
    trimKnob.setValue (0.0f);

    highKnob.setRange (-12.0f, 12.0f);
    highKnob.setValue (0.0f);

    midKnob.setRange (-12.0f, 12.0f);
    midKnob.setValue (0.0f);

    trimKnob.setRange (-12.0f, 12.0f);
    lowKnob.setValue (0.0f);

    filterKnob.setRange (-1.0f, 1.0f);
    filterKnob.setValue (0.0f);

    addAndMakeVisible (trimKnob);
    addAndMakeVisible (highKnob);
    addAndMakeVisible (midKnob);
    addAndMakeVisible (lowKnob);
    addAndMakeVisible (filterKnob);

    trimKnob.onValueChanged = [this] (float v) { player->setTrimDb (v); };
    highKnob.onValueChanged = [this] (float v) { player->setEqHighDb (v); };
    midKnob.onValueChanged  = [this] (float v) { player->setEqMidDb (v);  };
    lowKnob.onValueChanged  = [this] (float v) { player->setEqLowDb (v);  };
    filterKnob.onValueChanged = [this] (float v) { player->setFilterAmount (v); };

    // ---- Botao CUE ----
    cueButton.setClickingTogglesState (true);
    cueButton.setTooltip ("Monitoramento de fone (PFL)");
    cueButton.setColour (juce::TextButton::buttonColourId, djdeck::layout::colours::CueColor);
    cueButton.setColour (juce::TextButton::textColourOffId, djdeck::layout::colours::TextPrimary);
    cueButton.setColour (juce::TextButton::textColourOnId, djdeck::layout::colours::TextPrimary);
    cueButton.addListener (this);
    addAndMakeVisible (cueButton);

    // ---- Slider de volume ----
    volumeFader.setRange (0.0, 1.0);
    volumeFader.setValue (player != nullptr ? player->getGain() : 0.5);
    volumeFader.setDoubleClickReturnValue (true, 0.5);
    volumeFader.addListener (this);
    volumeFader.setColour (juce::Slider::trackColourId, djdeck::layout::colours::VolumeRail);
    volumeFader.setColour (juce::Slider::thumbColourId, djdeck::layout::colours::VolumeButton);
    volumeFader.setName ("mixerVolume");
    volumeFader.setLookAndFeel (&volumeLaf);
    addAndMakeVisible (volumeFader);

    // O VU mudou de sitio no mock 10: a coluna central (14px) e' do
    // MixerComponent (vuA/vuB), nao do canal.
}

ChannelStripComponent::~ChannelStripComponent() = default;

//==============================================================================
void ChannelStripComponent::setCueActive (bool shouldBeActive)
{
    // M2: o estado do botao e o estado de PFL do deck. Antes so o botao
    // mudava e o deck nunca ficava em PFL.
    cueButton.setToggleState (shouldBeActive, juce::dontSendNotification);

    if (player != nullptr)
        player->setCue (shouldBeActive);
}

//==============================================================================
void ChannelStripComponent::buttonClicked (juce::Button* button)
{
    if (button != &cueButton)
        return;

    const auto active = cueButton.getToggleState();

    if (player != nullptr)
        player->setCue (active);

    if (onCueToggled != nullptr)
        onCueToggled (active);
}

//==============================================================================
void ChannelStripComponent::paint (juce::Graphics& g)
{
    // Mock 10: labels dos knobs abaixo de cada um (TRIM/HIGH/MID/LOW/
    // FILTER, fonte 9 centrada). O canal nao pinta fundo proprio: o mixer
    // e a superficie unica e os controles ficam por cima.
    static const char* const names[5] = { "TRIM", "HIGH", "MID", "LOW", "FILTER" };

    g.setFont (juce::Font (juce::FontOptions ("Segoe UI", 10.0f, juce::Font::plain)));
    g.setColour (mock::textGray);

    constexpr int kKnobH = 21;
    constexpr int kKnobUnit = 32;
    for (int i = 0; i < 5; ++i)
    {
        const auto y = juce::roundToInt (4.0f + static_cast<float> (i) * kKnobUnit
                                         + static_cast<float> (kKnobH) + 0.67f);
        g.drawFittedText (names[i],
                          juce::Rectangle<int> (0, y, getWidth(), 11),
                          juce::Justification::centred, 1);
    }
}

//==============================================================================
//==============================================================================
void ChannelStripComponent::setLayoutScale (float newScale)
{
    layoutScale = juce::jlimit (0.1f, 4.0f, newScale);
    resized();
}

void ChannelStripComponent::resized()
{
    // ---- Interior do channel strip ----
    // Layout (pedido do utilizador, 2026-12-21):
    //   Knobs:  TRIM/HIGH/MID/LOW/FILTER compactos no TOPO
    //   VU:     tira de 2px no CENTRO do strip, entre os knobs e o fader,
    //           trazida para a frente para nao ficar tapada pelos knobs
    //   CUE + Volume: na base
    //
    // CORRECAO: antes os knobs (24px) e o VU (2px) estavam ambos centrados e
    // sobrepunham-se — os knobs tapavam o VU. Agora os knobs sao compactos
    // (16px) e o VU e posicionado no espaco livre abaixo deles, toFront().
    auto bounds = getLocalBounds();

    // ---- Zona util: entre o topo e a base (fader + cue) ----
    const auto faderH = 46;
    const auto cueH   = 14;
    const auto baseH  = faderH + cueH + 8;              // fader + cue + margens
    const auto topH   = bounds.getHeight() - baseH;     // altura para knobs + VU

    // ---- Mock 10: knob 21, unidade de linha 32 ----
    const auto knobW = 21;
    const auto knobH = 21;
    const auto knobUnit = 32;
    const auto knobX = bounds.getCentreX() - (knobW / 2);
    auto knobY = 4;

    auto setKnobBounds = [&] (juce::Component& knob)
    {
        knob.setBounds (knobX, knobY, knobW, knobH);
        knobY += knobUnit;
    };

    setKnobBounds (trimKnob);
    setKnobBounds (highKnob);
    setKnobBounds (midKnob);
    setKnobBounds (lowKnob);
    setKnobBounds (filterKnob);

    // O VU saiu do canal no mock 10: a coluna central (14px) e' do
    // MixerComponent (vuA/vuB). O espaco abaixo dos knobs e do canal.

    // ---- Volume Fader: base, centrado ----
    const auto faderW = 10;
    auto faderArea = bounds.removeFromBottom (faderH);
    volumeFader.setBounds (faderArea.getCentreX() - (faderW / 2), faderArea.getY(), faderW, faderH);

    // ---- CUE: base, acima do fader ----
    const auto cueW = 30;
    auto cueArea = bounds.removeFromBottom (cueH + 4);
    cueButton.setBounds (cueArea.getCentreX() - (cueW / 2), cueArea.getY(), cueW, cueH);
}

void ChannelStripComponent::sliderValueChanged (juce::Slider* slider)
{
    if (player == nullptr)
        return;

    if (slider == &volumeFader)
        player->setGain (volumeFader.getValue());
}


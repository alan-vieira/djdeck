#include "ChannelStripComponent.h"
#include "MixerLayout.h"
#include "LayoutConfig.hpp"

//==============================================================================
ChannelStripComponent::ChannelStripComponent (DeckPlayer* playerToUse,
                                              bool mirroredToUse,
                                              int channelOffsetXArg)
    : player (playerToUse),
      mirrored (mirroredToUse),
      channelOffsetX (channelOffsetXArg),
      // `player` e declarado ANTES de `vuMeter` no header, e os members sao
      // inicializados na ordem da declaracao — entao o ponteiro ja vale aqui.
      vuMeter (playerToUse->getLevelSource (0))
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
    addAndMakeVisible (volumeFader);

    // ---- VU meter ----
    addAndMakeVisible (vuMeter);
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
    // O canal NAO pinta fundo proprio. No prototipo HTML o mixer e uma
    // unica superficie (#0F0F14) e os controles ficam posicionados por
    // cima; pintar #282828 aqui cobria o fundo do mixer inteiro.
    juce::ignoreUnused (g);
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

    // ---- Knobs compactos no topo (16px, gap 3) ----
    const auto knobW = 16;
    const auto knobH = 16;
    const auto knobGap = 3;
    const auto knobX = bounds.getCentreX() - (knobW / 2);
    auto knobY = 3;

    auto setKnobBounds = [&] (juce::Component& knob)
    {
        knob.setBounds (knobX, knobY, knobW, knobH);
        knobY += knobH + knobGap;
    };

    setKnobBounds (trimKnob);
    setKnobBounds (highKnob);
    setKnobBounds (midKnob);
    setKnobBounds (lowKnob);
    setKnobBounds (filterKnob);

    const auto knobsBottom = knobY;  // y onde os knobs terminam

    // ---- VU Meter: tira de 2px no centro, entre os knobs e o fader ----
    // Ocupa TODO o espaco vertical livre abaixo dos knobs e acima do fader,
    // centrado horizontalmente. toFront() garante que nao fica tapado.
    const auto vuW = 2;
    const auto vuTop = knobsBottom + 2;
    const auto vuBottom = bounds.getHeight() - baseH;
    const auto vuH = juce::jmax (20, vuBottom - vuTop);
    const auto vuX = bounds.getCentreX() - (vuW / 2);
    vuMeter.setBounds (vuX, vuTop, vuW, vuH);
    vuMeter.toFront (false);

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


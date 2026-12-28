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

    // Era um `trimKnob.setRange` duplicado (copy-paste): o LOW ficava com o
    // range DEFAULT do knob. Correto por acaso, mas a linha que configura o
    // LOW tem de ser do LOW.
    lowKnob.setRange (-12.0f, 12.0f);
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
    // FILTER, fonte 10 centrada). As posicoes vem dos bounds REAIS dos
    // knobs -- a geometria vive no ChannelStripLayout (fonte unica, achado
    // 3.1), por isso os labels seguem os knobs a qualquer escala. O canal
    // nao pinta fundo proprio: o mixer e a superficie unica e os controles
    // ficam por cima.
    static const char* const names[5] = { "TRIM", "HIGH", "MID", "LOW", "FILTER" };
    juce::Component* const knobs[5] = { &trimKnob, &highKnob, &midKnob,
                                        &lowKnob, &filterKnob };

    g.setFont (juce::Font (juce::FontOptions (djdeck::layout::typography::fontFamily, 10.0f, juce::Font::plain)));
    g.setColour (mock::textGray);

    for (int i = 0; i < 5; ++i)
    {
        const auto y = knobs[i]->getBounds().getBottom() + 1;
        g.drawFittedText (names[i],
                          juce::Rectangle<int> (0, y, getWidth(), 11),
                          juce::Justification::centred, 1);
    }
}

//==============================================================================
//==============================================================================

void ChannelStripComponent::resized()
{
    // ---- Interior do channel strip (mock 10) ----
    // A geometria vive no ChannelStripLayout (fonte unica -- achado 3.1 da
    // auditoria de layout, 2026-12-27): knobs compactos no TOPO (21px,
    // unidade 32), CUE (30x14) e fader de volume (10x46) ancorados a base.
    // O VU saiu do canal no mock 10: a coluna central (14px) e' do
    // MixerComponent (vuA/vuB). O mecanismo de escala foi removido (achado
    // 3.2 resolvido por remocao): o motor recebe 1.0 -- imagem identica.
    djdeck::ChannelStripLayout::calculate (getLocalBounds(), mirrored, 1.0f,
                                           &trimKnob, &highKnob, &midKnob,
                                           &lowKnob, &filterKnob,
                                           &cueButton, &volumeFader);
}

void ChannelStripComponent::sliderValueChanged (juce::Slider* slider)
{
    if (player == nullptr)
        return;

    if (slider == &volumeFader)
        player->setGain (volumeFader.getValue());
}


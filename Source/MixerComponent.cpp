#include "MixerComponent.h"
#include "MixerLayout.h"
#include "LayoutConfig.hpp"

//==============================================================================
MixerComponent::MixerComponent (DeckPlayer* playerAToUse, DeckPlayer* playerBToUse)
    : channelA (playerAToUse, false, 0),   // deck 1: offset X = 0 dentro do mixer
      channelB (playerBToUse, true, 54),   // deck 2: offset X = 54 dentro do mixer
      playerA (playerAToUse),
      playerB (playerBToUse)
{
    addAndMakeVisible (channelA);
    addAndMakeVisible (channelB);
    addAndMakeVisible (crossfader);


    // ---- Knobs do deck 1 ----
    // Knobs do deck 2 ----
    // Botões CUE ----

    // O crossfader publica os ganhos; aplicamos nos DeckPlayers.
    crossfader.setGainsCallback ([this] (float gainA, float gainB)
    {
        if (playerA != nullptr)
            playerA->setCrossfadeGain (gainA);
        if (playerB != nullptr)
            playerB->setCrossfadeGain (gainB);
    });
}

MixerComponent::~MixerComponent() = default;

//==============================================================================
void MixerComponent::setCrossfaderPosition (double position)
{
    crossfader.setPosition (position);
}

//==============================================================================
void MixerComponent::sliderValueChanged (juce::Slider* slider)
{
    juce::ignoreUnused (slider);  // knobs e CUE agora sao gerenciados por ChannelStripComponent
}

//==============================================================================
void MixerComponent::paint (juce::Graphics& g)
{
    g.fillAll (djdeck::layout::colours::Mixerbackground);

    g.setColour (djdeck::layout::colours::Separator);
    g.drawRect (getLocalBounds(), 1);
}

//==============================================================================
void MixerComponent::setLayoutScale (float newScale)
{
    layoutScale = juce::jlimit (0.1f, 4.0f, newScale);
    channelA.setLayoutScale (layoutScale);
    channelB.setLayoutScale (layoutScale);
    resized();
}

void MixerComponent::resized()
{
    // ---- Mixer: 120px de largura, 274px de altura (medidas do Figma) ----
    // Crossfader na base: 34px de altura
    // Duas channel strips dividem o restante (240px de altura)
    auto bounds = getLocalBounds();

    // ---- Crossfader: assenta na base (34px) ----
    auto cfArea = bounds.removeFromBottom (34);
    crossfader.setBounds (cfArea);

    // ---- Duas channel strips: dividem o restante (largura 120px, altura 240px) ----
    const auto stripW = bounds.getWidth() / 2;
    auto stripA = bounds.removeFromLeft (stripW);
    auto stripB = bounds;

    channelA.setBounds (stripA);
    channelB.setBounds (stripB);
}


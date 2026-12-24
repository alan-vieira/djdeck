#include "MixerComponent.h"
#include "MixerLayout.h"
#include "LayoutConfig.hpp"

//==============================================================================
MixerComponent::MixerComponent (DeckPlayer* playerAToUse, DeckPlayer* playerBToUse)
    : channelA (playerAToUse, false, 0),   // deck 1: offset X = 0 dentro do mixer
      channelB (playerBToUse, true, 54),   // deck 2: offset X = 54 dentro do mixer
      vuA (playerAToUse->getLevelSource (0)),
      vuB (playerBToUse->getLevelSource (0)),
      playerA (playerAToUse),
      playerB (playerBToUse)
{
    addAndMakeVisible (channelA);
    addAndMakeVisible (channelB);
    addAndMakeVisible (crossfader);
    addAndMakeVisible (vuA);
    addAndMakeVisible (vuB);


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
    // ---- Mixer do mock 10 v0.2 (sandbox MixerStripComponent) ----
    // Coluna [linha de cima (flex) | crossfader 36.67 fixo]; a linha de
    // cima e' [canal 40 | VU 14 | canal 40] na razao 40:14:40. Sem eixo
    // central (HANDOFF sec. 5.7).
    auto bounds = getLocalBounds();

    // ---- Crossfader: base (36.67 -> 37) ----
    auto cfArea = bounds.removeFromBottom (37);
    crossfader.setBounds (cfArea);

    // ---- Linha de cima: canal | VU | canal (razao 40:14:40) ----
    const auto w = bounds.getWidth();
    const auto colA = juce::roundToInt (w * 40.0f / 94.0f);
    const auto colV = juce::roundToInt (w * 14.0f / 94.0f);

    auto stripA = bounds.removeFromLeft (colA);
    auto vuArea = bounds.removeFromLeft (colV);
    auto stripB = bounds;

    channelA.setBounds (stripA);
    channelB.setBounds (stripB);

    // Coluna VU (14px): uma barra de 2px por deck, meia coluna cada.
    auto vuAarea = vuArea.removeFromLeft (colV / 2);
    auto vuBarea = vuArea;
    vuA.setBounds (vuAarea);
    vuB.setBounds (vuBarea);
}


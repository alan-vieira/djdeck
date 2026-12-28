#include "MixerComponent.h"
#include "MixerLayout.h"
#include "LayoutConfig.hpp"
#include "MockColors.h"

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
    // Mock 10: fundo do mixer #121214, sem borda (o mock nao tem contorno).
    g.fillAll (mock::mixerBackground);
}

//==============================================================================

void MixerComponent::resized()
{
    // ---- Mixer do mock 10 v0.2 (sandbox MixerStripComponent) ----
    // A geometria vive no MixerLayout (fonte unica -- achado 3.1 da auditoria
    // de layout, 2026-12-27): coluna [linha de cima (flex) | crossfader 37px
    // fixo]; a linha de cima e' [canal 40 | VU 14 | canal 40] na razao
    // 40:14:40. Sem eixo central (HANDOFF sec. 5.7). O motor aplica os
    // bounds dos cinco filhos. O mecanismo de escala foi removido (achado
    // 3.2 resolvido por remocao): o motor recebe 1.0 -- imagem identica.
    djdeck::MixerLayout::calculate (getLocalBounds(), 1.0f,
                                    &channelA, &channelB, &crossfader,
                                    &vuA, &vuB);
}


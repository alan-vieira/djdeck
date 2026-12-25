#include "VUMeterComponent.h"
#include "LayoutConfig.hpp"
#include "MockColors.h"

#include <juce_audio_basics/utilities/juce_Decibels.h>

//==============================================================================
VUMeterComponent::VUMeterComponent (juce::Atomic<float>& sourceLevelDbToUse)
    : sourceLevelDb (sourceLevelDbToUse)
{
    startTimer (33);   // ~30 fps
}

VUMeterComponent::~VUMeterComponent()
{
    stopTimer();
}

void VUMeterComponent::setEnableClipDetection (bool shouldEnable)
{
    enableClipDetection = shouldEnable;
}

//==============================================================================
void VUMeterComponent::timerCallback()
{
    const auto incoming = sourceLevelDb.get();

    // Decay no DOMINIO LINEAR (ganho), nao em dB. Multiplicar dB por 0.8
    // fica mais alto (menos negativo), o que e o oposto de decay.
    const auto incomingGain = juce::Decibels::decibelsToGain(incoming);
    currentGain = juce::jmax(incomingGain, currentGain * 0.8f);
    currentLevelDb = juce::Decibels::gainToDecibels(currentGain);

    if (enableClipDetection && incoming > -0.1f)
        clipDetected = true;
    else if (currentLevelDb < -6.0f)
        clipDetected = false;

    repaint();
}

//==============================================================================
void VUMeterComponent::paint (juce::Graphics& g)
{
    // Mock 10: barra de 2px centrada na coluna, gradiente de baixo para cima
    // (0% #3fae5a, 55% #46b45f, 82% #e0b83e, 100% #d05038). O nivel enche de
    // baixo; a parte vazia da tira fica escura (visivel sem sinal). Sem LED
    // de clip nem borda: o mock nao os tem.
    const auto area = getLocalBounds().toFloat();

    constexpr float kBarW = 2.0f;
    constexpr float kTopY = 5.33f;
    const float barH = juce::jmin (160.0f, area.getHeight() - kTopY);
    const float x = area.getCentreX() - kBarW / 2.0f;

    g.setColour (mock::separator);
    g.fillRoundedRectangle (x, kTopY, kBarW, barH, 1.0f);

    constexpr float minDb = -60.0f;
    constexpr float maxDb =   0.0f;

    // Normaliza o nivel para a altura, com o minimo no fundo.
    const auto normalised = juce::jlimit (0.0f, 1.0f,
                                (currentLevelDb - minDb) / (maxDb - minDb));

    const auto fillHeight = static_cast<int> (normalised * barH);

    if (fillHeight > 0)
    {
        juce::ColourGradient gradient (mock::vuGreen, 0.0f, kTopY + barH,
                                       mock::vuRed,   0.0f, kTopY, false);
        gradient.addColour (0.0,  mock::vuGreen);
        gradient.addColour (0.55, mock::vuGreenMid);
        gradient.addColour (0.82, mock::vuYellow);
        gradient.addColour (1.0,  mock::vuRed);

        g.setGradientFill (gradient);
        g.fillRoundedRectangle (x, kTopY + barH - static_cast<float> (fillHeight),
                                kBarW, static_cast<float> (fillHeight), 1.0f);
    }
}

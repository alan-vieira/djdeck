#include "VUMeterComponent.h"
#include "LayoutConfig.hpp"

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
    auto area = getLocalBounds();

    // Fundo escuro
    g.setColour (juce::Colour(0xff1a1a1a));
    g.fillRect (area);

    constexpr float minDb = -60.0f;
    constexpr float maxDb =   0.0f;

    // Normaliza o nivel para a altura, com o minimo no fundo.
    const auto normalised = juce::jlimit (0.0f, 1.0f,
                                (currentLevelDb - minDb) / (maxDb - minDb));

    const auto fillHeight = static_cast<int> (normalised * area.getHeight());

    if (fillHeight > 0)
    {
        // Gradiente verde -> amarelo -> vermelho, de baixo para cima.
        juce::ColourGradient gradient (juce::Colours::green, 0.0f, static_cast<float> (area.getBottom()),
                                       juce::Colours::red,   0.0f, static_cast<float> (area.getY()), false);
        gradient.addColour (0.75, juce::Colours::yellow);

        g.setGradientFill (gradient);
        g.fillRect (area.getX(), area.getBottom() - fillHeight,
                    area.getWidth(), fillHeight);
    }

    // LED de clip
    g.setColour (clipDetected ? djdeck::layout::colours::Cue : djdeck::layout::colours::Canvas);
    g.fillRect (area.removeFromTop (4));

    // NOTA: a escala numerica (-3, -6, -10, ...) foi removida a pedido do
    // utilizador — poluía o VU meter de 2px. O nivel continua a ser
    // normalizado internamente, mas nao e' desenhado.

    // Borda subtil: o fundo (0x1a1a1a) fundia-se com o mixer escuro quando nao
    // ha sinal, tornando a tira de 2px invisivel. Uma borda discreta garante
    // que o VU e' sempre visivel como tira.
    g.setColour (juce::Colour (0xff3a3a3a));
    g.drawRect (getLocalBounds(), 1);
}

#include "HotCuePadsComponent.h"
#include "LayoutConfig.hpp"

#include <string>

namespace
{
    // "A".."H" como String de UM caractere. juce::String nao tem construtor
    // util para char: o overload numeral imprimia o codigo ASCII do pad
    // (65..72 no botao) em vez da letra. Via std::string -> const char* o
    // compilador escolhe String (const char*) sem ambiguidade.
    juce::String padLetter (int index)
    {
        const std::string one (1, static_cast<char> ('A' + index));
        return juce::String (one.c_str());
    }
} // namespace

//==============================================================================
HotCuePadsComponent::HotCuePadsComponent()
{
    for (int i = 0; i < numPads; ++i)
    {
        cueTimes[i] = -1.0;

        padButtons[i] = std::make_unique<juce::TextButton> (padLetter (i));
        padButtons[i]->setClickingTogglesState (false);
        padButtons[i]->addListener (this);

        // Mock 08: pads CINZAS (#101116 + borda #34353d + rotulo #6f7079),
        // como no sandbox. Cada pad tem o proprio LAF para o cue definido
        // poder pintar a borda de laranja sem afetar os vizinhos.
        padLafs[i] = std::make_unique<MockButtonLAF> (mock::padBorder);
        padButtons[i]->setLookAndFeel (padLafs[i].get ());
        padButtons[i]->setColour (juce::TextButton::buttonOnColourId, mock::padBackground);
        padButtons[i]->setColour (juce::TextButton::buttonColourId,  mock::padBackground);
        padButtons[i]->setColour (juce::TextButton::textColourOffId, mock::padsLabel);

        addAndMakeVisible (*padButtons[i]);
    }
}

HotCuePadsComponent::~HotCuePadsComponent() = default;

//==============================================================================
void HotCuePadsComponent::setCueTime (int padIndex, double seconds)
{
    if (padIndex < 0 || padIndex >= numPads)
        return;

    cueTimes[padIndex] = seconds;

    // Feedback funcional dentro da paleta do mock: cue definido pinta a
    // borda do pad de laranja; pad vazio volta ao cinza do mock 08.
    if (padLafs[padIndex] != nullptr)
        padLafs[padIndex]->setBorderColour (seconds < 0.0 ? mock::padBorder
                                                          : mock::cueBorder);

    // Atualiza o rotulo do pad com o timestamp.
    const auto letter = padLetter (padIndex);

    if (seconds < 0.0)
    {
        padButtons[padIndex]->setButtonText (letter);
    }
    else
    {
        const auto minutes = static_cast<int> (seconds) / 60;
        const auto secs = seconds - minutes * 60;

        // "1:23.5" — algarismos tabulares para nao tremer durante a reproducao.
        const auto secondsText = juce::String (secs, 1).paddedLeft (' ', 4);

        padButtons[padIndex]->setButtonText (letter + "\n"
                                            + juce::String (minutes) + ":"
                                            + secondsText);
    }

    repaint();
}

//==============================================================================
double HotCuePadsComponent::getCueTime (int padIndex) const
{
    if (padIndex < 0 || padIndex >= numPads)
        return -1.0;

    return cueTimes[padIndex];
}

//==============================================================================
void HotCuePadsComponent::buttonClicked (juce::Button* button)
{
    for (int i = 0; i < numPads; ++i)
    {
        if (padButtons[i].get() != button)
            continue;

        // Um pad vazio ARMA um cue novo; um pad com cue SALTA para ele.
        const auto isSetting = cueTimes[i] < 0.0;

        if (onCueClicked != nullptr)
            onCueClicked (i, cueTimes[i], isSetting);

        return;
    }
}

//==============================================================================
void HotCuePadsComponent::paint (juce::Graphics& g)
{
    // Fundo da zona de controles: deckControlBg do mock 08 (#1b1c21).
    g.fillAll (mock::deckControlBg);

    // Rotulo "HOT CUE" (mock 08 v0.7): fonte 10 bold, #6f7079, topo 7 /
    // esquerda 10. A banda de baixo fica vazia (efeitos/loop por definir,
    // guia sec. 7 Q3 - o sandbox v0.7 tambem a deixou vazia).
    g.setColour (juce::Colour (0xFF6F7079));
    g.setFont (juce::Font (juce::FontOptions (djdeck::layout::typography::fontFamily, 10.0f, juce::Font::bold)));
    g.drawFittedText ("HOT CUE", juce::Rectangle<int> (10, 7, 120, 13),
                      juce::Justification::topLeft, 1);
}

//==============================================================================
void HotCuePadsComponent::resized()
{
    // Grelha 4x2 via juce::Grid (sandbox PadsComponent, mock 08 v0.7):
    // 4 colunas fraccionárias Fr(1), 2 linhas Px(44), gap 7.5. A grelha
    // começa por baixo do rótulo "HOT CUE" (gridL 10, gridT 25). O Grid
    // posiciona os filhos em bounds inteiros (o gap 7.5 arredonda - diff
    // sub-pixel vs a pintura float, visualmente identico).
    constexpr int gridL = 10, gridT = 25;
    const int gridW = getWidth() - gridL - 8;   // padding direito 7.5 -> 8
    const int gridH = 2 * 44 + 8;               // 2 linhas + gap 7.5 -> 8

    juce::Grid grid;
    using Track = juce::Grid::TrackInfo;
    using Fr = juce::Grid::Fr;
    using Px = juce::Grid::Px;
    grid.templateColumns = { Track (Fr (1)), Track (Fr (1)), Track (Fr (1)), Track (Fr (1)) };
    grid.templateRows    = { Track (Px (44.0f)), Track (Px (44.0f)) };
    grid.columnGap = Px (7.5f);
    grid.rowGap    = Px (7.5f);
    grid.items = { juce::GridItem (*padButtons[0]), juce::GridItem (*padButtons[1]),
                   juce::GridItem (*padButtons[2]), juce::GridItem (*padButtons[3]),
                   juce::GridItem (*padButtons[4]), juce::GridItem (*padButtons[5]),
                   juce::GridItem (*padButtons[6]), juce::GridItem (*padButtons[7]) };
    grid.performLayout (juce::Rectangle<int> (gridL, gridT, gridW, gridH));
}

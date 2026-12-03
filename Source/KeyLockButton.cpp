#include "KeyLockButton.h"

#include "LayoutConfig.hpp"

//==============================================================================
KeyLockButton::KeyLockButton (int deckIdToUse)
    : deckId (deckIdToUse)
{
    // O glifo e' o botao: sem moldura, sem fundo, sem texto.
    setInterceptsMouseClicks (true, false);
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
    // O literal leva `u8` explicito: em JUCE 9, `String(const char*)` usa
    // CharPointer_ASCII e partiria o travessao em mojibake (ver
    // tests/test_ui_utf8.cpp).
    setTooltip (juce::String::fromUTF8 (u8"Key Lock — altera o tempo sem alterar o pitch"));
}

//==============================================================================
void KeyLockButton::setKeyLockEnabled (bool shouldBeOn, bool notifyOwner)
{
    if (keyLockOn == shouldBeOn)
        return;

    keyLockOn = shouldBeOn;
    repaint();

    // `notifyOwner == false`: o estado veio de fora (o SYNC). Nao ha click do
    // utilizador para propagar, e propagar seria um laço (o sync ligava o
    // botao, o botao ligava o sync).
    if (notifyOwner && onToggled != nullptr)
        onToggled (keyLockOn);
}

//==============================================================================
void KeyLockButton::click()
{
    setKeyLockEnabled (! keyLockOn, true);
}

//==============================================================================
juce::Colour KeyLockButton::currentColour() const
{
    return keyLockOn ? djdeck::layout::colours::Accent
                     : djdeck::layout::colours::Tertiary;
}

//==============================================================================
void KeyLockButton::paint (juce::Graphics& g)
{
    // O glifo ocupa 10x10 dentro dos 12x12 do no do Figma: 1px de folga de
    // cada lado, para o cadeado nao tocar no fader nem no limite do deck.
    auto area = getLocalBounds().reduced (1);

    // Realce discreto quando o rato passa por cima (sem mudar a cor do
    // estado — o cinzento/acent e' o estado, o realce e' so o rato).
    if (mouseOver)
    {
        g.setColour (juce::Colours::white.withAlpha (0.06f));
        g.fillRoundedRectangle (area.toFloat(), 2.0f);
    }

    drawPadlock (g, area);
}

//==============================================================================
void KeyLockButton::drawPadlock (juce::Graphics& g, juce::Rectangle<int> area) const
{
    // Um cadeado FECHADO e PREENCHIDO (como no Serato): corpo + haste.
    //
    //   ┌───┐  corpo (metade de baixo)
    //   │███│
    //   └───┘
    //    ╭─╮   haste (arco de cima)
    //    │ │   fechada, a tocar no corpo
    //
    // Desenhado com paths: o shackle e' um arco strokeado e o corpo e' um
    // rectangulo preenchido — a 12 px, um contorno fino desapareceria.
    const auto bounds = area.toFloat();
    const auto bodyHeight = bounds.getHeight() * 0.52f;
    const auto bodyTop = bounds.getBottom() - bodyHeight;
    const auto bodyWidth = bounds.getWidth() * 0.78f;
    const auto bodyLeft = bounds.getX() + (bounds.getWidth() - bodyWidth) * 0.5f;

    const auto colour = currentColour();

    // Haste: um arco RECTANGULAR (duas pernas verticais e um topo), nao um
    // arco circular.
    //
    // Motivo medido: a 10 px, um arco circular de raio 2 px cabe em 2-3 pixels
    // de altura e lê-se como uma DIAGONAL, nao como uma haste. O arco
    // rectangular com 4 px de altura e 5 px de largura lê-se como um cadeado.
    const auto strokeWidth = 1.5f;
    const auto shackleHalfWidth = bodyWidth * 0.31f;
    const auto shackleHeight = 4.0f;
    const auto shackleCentreX = bounds.getCentreX();
    const auto shackleTopY = bodyTop - shackleHeight + strokeWidth * 0.5f;

    juce::Path shackle;
    shackle.startNewSubPath (shackleCentreX - shackleHalfWidth, bodyTop);
    shackle.lineTo (shackleCentreX - shackleHalfWidth, shackleTopY);
    shackle.lineTo (shackleCentreX + shackleHalfWidth, shackleTopY);
    shackle.lineTo (shackleCentreX + shackleHalfWidth, bodyTop);

    g.setColour (colour);
    g.strokePath (shackle, juce::PathStrokeType (strokeWidth,
                                                 juce::PathStrokeType::curved,
                                                 juce::PathStrokeType::rounded));

    // Corpo: rectangulo ligeiramente arredondado, preenchido.
    juce::Path body;
    body.addRoundedRectangle (bodyLeft, bodyTop, bodyWidth, bodyHeight, 1.5f);
    g.fillPath (body);   // JUCE 9: fillPath nao leva a cor — ela vai no pincel
}

//==============================================================================
void KeyLockButton::mouseDown (const juce::MouseEvent& event)
{
    mouseOver = true;
    repaint();

    if (event.mods.isPopupMenu())
        return;

    click();
}

//==============================================================================
void KeyLockButton::mouseUp (const juce::MouseEvent&)
{
    mouseOver = false;
    repaint();
}
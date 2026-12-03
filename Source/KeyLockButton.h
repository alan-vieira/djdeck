//==============================================================================
// O botao do Key Lock: um cadeado ao lado do slider de pitch.
//
// O Serato DJ resolve o Key Lock com um glifo minúsculo de cadeado ao lado do
// fader de pitch: cinzento quando desligado, a cor de destaque quando ligado.
// O glifo e' desenhado a mao (o Figma nao exporta SVG para o codigo) e e'
// desenhado DENTRO de um componente sem moldura — o botao e' o glifo.
//
// Dimensoes: o Figma reserva 12x12 (nos `keyLock1`/`keyLock2`); o glifo ocupa
// 10x10 com 1px de folga, para nao tocar no fader nem no limite do deck.
//
// A cor do estado ligado e' o accent da aplicacao (#007DE1) — o mesmo que o
// botao SYNC peca quando esta ligado. O desligado e' o cinzento do texto
// terciario (#AEAEAE): visivel, mas sem gritar.
//==============================================================================

#pragma once

// `juce::TooltipClient` vem no header do modulo — nao o inclui a mao:
// o include directo de um sub-header do modulo duplica a classe.
#include <juce_gui_basics/juce_gui_basics.h>

//==============================================================================
class KeyLockButton : public juce::Component,
                      public juce::SettableTooltipClient
{
public:
    //==========================================================================
    explicit KeyLockButton (int deckIdToUse);

    //==========================================================================
    /** O key lock esta ligado? (o botao e' a verdade; o player segue-o) */
    bool isEnabled() const { return keyLockOn; }

    /** Liga ou desliga. `notifyOwner` false = nao avisa o dono (usado quando
        o estado vem de fora, p.ex. o SYNC a aplicar o modo em key lock). */
    void setKeyLockEnabled (bool shouldBeOn, bool notifyOwner = true);

    /** Chamado pelo dono quando o rato clica no glifo. */
    void click();

    //==========================================================================
    void paint (juce::Graphics& g) override;
    void mouseDown (const juce::MouseEvent& event) override;
    void mouseUp (const juce::MouseEvent& event) override;

    //==========================================================================
    /** Avisa o dono quando o utilizador muda o estado (nao quando o estado
        vem de fora). */
    std::function<void (bool)> onToggled;

private:
    //==========================================================================
    void drawPadlock (juce::Graphics& g, juce::Rectangle<int> area) const;
    juce::Colour currentColour() const;

    //==========================================================================
    int deckId = 1;
    bool keyLockOn = false;
    bool mouseOver = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KeyLockButton)
};
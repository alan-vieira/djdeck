#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "DeckPlayer.h"
#include "KnobComponent.h"
#include "MockSliderLAF.h"

//==============================================================================
// Canal do mixer (ChannelStrip).
//
// ESTRUTURA (definida pelo usuario):
//
//   ┌────────────────────────────┐
//   │ VU │  TRIM    (knob)       │
//   │ M  │  HIGH    (knob)       │
//   │ E  │  MID     (knob)       │
//   │ T  │  LOW     (knob)       │
//   │ R  │  [ CUE ] (botao)      │
//   │    │  |volume| (slider)    │
//   └────────────────────────────┘
//
// O VU fica AO LADO dos knobs, numa coluna estreita — nao acima.
//
// NOTA: o filtro passa-baixa/passa-alta existe no motor (`DeckPlayer`), mas
// NAO tem knob neste canal: o layout Figma so prevê TRIM/HIGH/MID/LOW e nao
// sobra espaco para um quinto knob antes do botao CUE. Ver A3 na auditoria.
//
// REGRA: este componente nao toca em audio. Ele so chama setters do
// DeckPlayer. Ver docs/DOCUMENTACAO_LAYOUT_UI.md §9.2.
class ChannelStripComponent : public juce::Component,
                              public juce::Slider::Listener,
                              public juce::Button::Listener
{
public:
    // `mirrored` inverte a posicao dos rotulos: a direita no deck 1, a
    // esquerda no deck 2. Nenhum `if (mirrored)` espalhado no desenho — o
    // componente se posiciona a partir do parametro.
    // `mixerOffsetX` e deslocamento X dentro do mixer (0 para deck 1, -54
    // para deck 2), usado para converter coordenadas absolutas do Figma em
    // coordenadas locais deste canal.
    ChannelStripComponent (DeckPlayer* playerToUse, bool mirroredToUse, int mixerOffsetX = 0);
    ~ChannelStripComponent() override;

    void paint (juce::Graphics& g) override;
    void resized() override;

    // Escala global dos controlos (abaixo de 1280x768).
    void setLayoutScale (float newScale);

    // Slider::Listener
    void sliderValueChanged (juce::Slider* slider) override;

    // Button::Listener
    //
    // M2: o botao CUE nao tinha NENHUM listener — o clique nao chegava ao
    // deck e o estado de PFL ficava sempre desligado.
    void buttonClicked (juce::Button* button) override;

    // Estado do botao CUE (PFL). A implementacao real de PFL exige uma
    // segunda saida de audio — ver §5.8. Por enquanto o estado e publicado
    // para que o roteamento possa ser ligado depois.
    bool isCueActive() const { return cueButton.getToggleState(); }
    void setCueActive (bool shouldBeActive);

    // Chamado quando o usuario mexe no botao CUE.
    std::function<void (bool)> onCueToggled;

private:
    DeckPlayer* player;
    bool mirrored;
    int channelOffsetX; // deslocamento X para converter coordenadas do Figma em locais
    float layoutScale = 1.0f; // escala global dos controlos (1.0 = sem escala)

    KnobComponent trimKnob { "TRIM" };
    KnobComponent highKnob { "HIGH" };
    KnobComponent midKnob  { "MID" };
    KnobComponent lowKnob  { "LOW" };
    KnobComponent filterKnob { "FILTER" };

    juce::TextButton cueButton { "CUE" };

    // Fader de volume do canal. Range LINEAR 0-1: mantem a API de
    // DeckPlayer::setGain() sem conversao extra.
    juce::Slider volumeFader { juce::Slider::LinearVertical, juce::Slider::NoTextBox };

    // Mock 10: rail fino + cursor 11.33x6 no fader de volume.
    MockSliderLAF volumeLaf { 11.33f, 6.0f, false };

    // O VU mudou de sitio no mock 10: a coluna central (14px) e' do
    // MixerComponent (vuA/vuB), nao do canal.

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ChannelStripComponent)
};

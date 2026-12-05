#pragma once

#include <juce_core/juce_core.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "BeatGrid.h"

//==============================================================================
// Editor de grade no estilo DJUCED (Task 10).
//
// O editor NAO reimplementa a aritmetica da grade: ele chama as operacoes
// canonicas de BeatGrid.cpp (nudgeGrid, shiftDownbeat, setDownbeat,
// doubleBpm, halfBpm, makeLinearGrid, makeDynamicGrid). As acoes sao metodos
// publicos para serem testaveis sem componente grafico pesado (R6 do plano).
//
// Publicacao: o editor nao conhece DeckComponent nem MainComponent. Quem
// detem o editor liga os callbacks e decide para onde publicar (R4/R5).
class BeatGridEditor : public juce::Component,
                       private juce::Button::Listener
{
public:
    BeatGridEditor();
    ~BeatGridEditor() override = default;

    void resized() override;
    void paint (juce::Graphics& g) override;

    void setGrid (const BeatGrid& grid) { activeGrid = grid; }
    const BeatGrid& getGrid() const { return activeGrid; }

    // Callbacks — o owner decide persistir e publicar a revisao.
    std::function<void (const BeatGrid&)> onGridChanged;
    std::function<void (double)> onBpmChanged;
    std::function<void (BeatGridMode)> onModeChanged;
    std::function<void (double)> onDownbeatSet;
    std::function<void()> onClose;

    // Pede o snap da grade ao envelope do audio: `true` alinha ao ATAQUE (a
    // subida), `false` ao PICO (o maximo). Quem pode (o owner) e' que tem o
    // envelope — o editor nao o tem.
    std::function<void (bool alignToAttack)> onSnapRequested;

    // Acoes DJUCED — publicas e testaveis sem GUI (R6 do plano).
    void nudge (int deltaMs);
    void doubleBpm();
    void halfBpm();
    void toggleMode();
    void setDownbeatAt (double seconds);

    // Rotulo do modo na UI (Linear / Dynamic).
    juce::String getModeLabel() const;

private:
    void buttonClicked (juce::Button* button) override;

    juce::TextButton nudgeBack10 { u8"-10ms" };
    juce::TextButton nudgeBack1  { u8"-1ms"  };
    juce::TextButton nudgeFwd1   { u8"+1ms"  };
    juce::TextButton nudgeFwd10  { u8"+10ms" };
    juce::TextButton bpmHalf     { u8"BPM/2" };
    juce::TextButton bpmDouble   { u8"BPMx2" };
    juce::TextButton modeButton  { u8"Linear" };
    juce::TextButton snapAttack  { u8"Ataque" };
    juce::TextButton snapPeak    { u8"Pico" };
    juce::TextButton closeButton { u8"X" };
    juce::Label titleLabel;

    BeatGrid activeGrid;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BeatGridEditor)
};

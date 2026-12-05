#include "BeatGridEditor.h"

#include <cmath>

//==============================================================================
BeatGridEditor::BeatGridEditor()
{
    titleLabel.setText (u8"Grade", juce::dontSendNotification);
    titleLabel.setJustificationType (juce::Justification::centredLeft);
    addAndMakeVisible (titleLabel);

    // Botao X no canto direito do titulo: fecha o painel da grade.
    closeButton.setName ("gridEditorClose");
    closeButton.setTooltip (u8"Fechar editor de grade");
    closeButton.addListener (this);
    addAndMakeVisible (closeButton);

    for (auto* b : { &nudgeBack10, &nudgeBack1, &nudgeFwd1, &nudgeFwd10,
                     &bpmHalf, &bpmDouble, &modeButton,
                     &snapAttack, &snapPeak })
    {
        b->addListener (this);
        addAndMakeVisible (b);
    }

    // O snap alinha a grade ao audio: ao ATAQUE (a subida) ou ao PICO (o
    // maximo do envelope). Quem executa e' o owner — e' ele que tem o
    // envelope persistido da analise.
    snapAttack.setTooltip (u8"Alinear a grade ao ataque do audio");
    snapPeak.setTooltip (u8"Alinear a grade ao pico do audio");
}

juce::String BeatGridEditor::getModeLabel() const
{
    return activeGrid.mode == BeatGridMode::linear ? u8"Linear" : u8"Dynamic";
}

void BeatGridEditor::resized()
{
    auto area = getLocalBounds();
    auto titleRow = area.removeFromTop (20);
    closeButton.setBounds (titleRow.removeFromRight (20).reduced (2));
    titleLabel.setBounds (titleRow);

    auto row = area.removeFromTop (24);
    const int n = 9;
    const int w = row.getWidth() / n;
    for (auto* b : { &nudgeBack10, &nudgeBack1, &nudgeFwd1, &nudgeFwd10,
                     &bpmHalf, &bpmDouble, &modeButton,
                     &snapAttack, &snapPeak })
    {
        b->setBounds (row.removeFromLeft (w).reduced (1));
    }
}

void BeatGridEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colours::darkgrey);
    g.setColour (juce::Colours::lightgrey);
    g.drawRect (getLocalBounds(), 1);
}

void BeatGridEditor::buttonClicked (juce::Button* button)
{
    if (button == &closeButton)
    {
        if (onClose)
            onClose();
        return;
    }

    if (button == &nudgeBack10) nudge (-10);
    else if (button == &nudgeBack1) nudge (-1);
    else if (button == &nudgeFwd1) nudge (1);
    else if (button == &nudgeFwd10) nudge (10);
    else if (button == &bpmHalf) halfBpm();
    else if (button == &bpmDouble) doubleBpm();
    else if (button == &modeButton) toggleMode();
    else if (button == &snapAttack)
    {
        if (onSnapRequested)
            onSnapRequested (true);
    }
    else if (button == &snapPeak)
    {
        if (onSnapRequested)
            onSnapRequested (false);
    }

    modeButton.setButtonText (getModeLabel());
}

//==============================================================================
// Editor de grade no estilo DJUCED (Task 10).
//
// Cada acao delega na funcao canonica de BeatGrid.cpp e so notifica quando a
// operacao foi de fato aplicada — um no-op (grade invalida, overflow) nao
// dispara callback. Isso e o que permite ao owner persistir/publicar so o
// que mudou (R3 do plano).
//
// Nenhuma acao reimplementa aritmetica de grade: o dominio ja tem 30 casos
// de teste em tests/test_beat_grid.cpp. Duplicar aqui criaria dois lugares
// para consertar (regra 74 da skill cpp-juce-audio-app).

namespace
{
bool isUsable (const BeatGrid& grid)
{
    return grid.isValid();
}
} // namespace

void BeatGridEditor::nudge (int deltaMs)
{
    if (! isUsable (activeGrid))
        return;

    auto candidate = activeGrid;
    nudgeGrid (candidate, static_cast<juce::int64> (deltaMs));

    // nudgeGrid e no-op quando algum tempo ficaria negativo ou haveria
    // overflow. Detecta isso comparando um tempo representativo: se nada
    // mudou, nao notifica.
    if (candidate.beatTimesMs == activeGrid.beatTimesMs
        && candidate.firstDownbeatMs == activeGrid.firstDownbeatMs)
        return;

    activeGrid = std::move (candidate);
    if (onGridChanged)
        onGridChanged (activeGrid);
}

void BeatGridEditor::doubleBpm()
{
    if (! isUsable (activeGrid))
        return;

    auto candidate = activeGrid;
    ::doubleBpm (candidate);
    if (candidate.bpm == activeGrid.bpm)
        return;

    activeGrid = std::move (candidate);
    if (onGridChanged)
        onGridChanged (activeGrid);
    if (onBpmChanged)
        onBpmChanged (activeGrid.bpm);
}

void BeatGridEditor::halfBpm()
{
    if (! isUsable (activeGrid))
        return;

    auto candidate = activeGrid;
    ::halfBpm (candidate);
    if (candidate.bpm == activeGrid.bpm)
        return;

    activeGrid = std::move (candidate);
    if (onGridChanged)
        onGridChanged (activeGrid);
    if (onBpmChanged)
        onBpmChanged (activeGrid.bpm);
}

void BeatGridEditor::toggleMode()
{
    if (! isUsable (activeGrid))
        return;

    const auto newMode = activeGrid.mode == BeatGridMode::linear
        ? BeatGridMode::dynamic
        : BeatGridMode::linear;

    auto candidate = activeGrid;
    if (newMode == BeatGridMode::linear)
    {
        // Voltar a Linear reconstrói a grade regular a partir do BPM e da
        // ancora corrente — exatamente o que o dominio ja faz.
        auto rebuilt = makeLinearGrid (candidate, candidate.bpm);
        if (! rebuilt.isValid())
            return;
        candidate = std::move (rebuilt);
        candidate.source = BeatGridSource::userEdited;
    }
    else
    {
        auto rebuilt = makeDynamicGrid (candidate);
        if (! rebuilt.isValid())
            return;
        candidate = std::move (rebuilt);
        candidate.source = BeatGridSource::userEdited;
    }

    activeGrid = std::move (candidate);
    if (onGridChanged)
        onGridChanged (activeGrid);
    if (onModeChanged)
        onModeChanged (activeGrid.mode);
}

void BeatGridEditor::setDownbeatAt (double seconds)
{
    if (! isUsable (activeGrid) || ! std::isfinite (seconds))
        return;

    const auto targetMs = static_cast<juce::int64> (std::llround (seconds * 1000.0));

    auto candidate = activeGrid;
    ::setDownbeat (candidate, targetMs);

    if (candidate.downbeatFlags == activeGrid.downbeatFlags)
        return;   // mesmo downbeat: nada mudou

    activeGrid = std::move (candidate);
    if (onGridChanged)
        onGridChanged (activeGrid);
    if (onDownbeatSet)
        onDownbeatSet (activeGrid.firstDownbeatMs / 1000.0);
}

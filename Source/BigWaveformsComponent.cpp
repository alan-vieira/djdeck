#include "BigWaveformsComponent.h"
#include "LayoutConfig.hpp"

//==============================================================================
BigWaveformsComponent::BigWaveformsComponent (juce::AudioFormatManager& formatManagerToUse,
                                              juce::AudioThumbnailCache& cacheToUse)
    : waveformA (formatManagerToUse, cacheToUse),
      waveformB (formatManagerToUse, cacheToUse)
{
    addAndMakeVisible (waveformA);
    addAndMakeVisible (waveformB);

    // Task 9b: este componente NAO tem timer proprio. O unico timer de 30
    // fps vive no MainComponent, que le a posicao audivel de cada deck UMA
    // VEZ e a distribui para a big waveform, a mini waveform, o jog e o
    // header.
    //
    // Motivo (brief da Task 9b, Regra 1): dois timers de GUI com fase
    // independente consultam a posicao em instantes diferentes, o que
    // acrescentava ate 33 ms de desvio entre a big waveform e a mini
    // waveform — o mesmo limite que a Task 9b existe para eliminar.
}

BigWaveformsComponent::~BigWaveformsComponent() = default;

//==============================================================================
void BigWaveformsComponent::paint (juce::Graphics& g)
{
    auto area = getLocalBounds();

    g.fillAll (djdeck::layout::colours::Background);

    const auto halfHeight = djdeck::layout::figmaNodebigwaveform1::heightPx;

    // ---- Labels de track (conforme o HTML de referencia) ----
    // Deck 1 (azul) — banda superior (y=0..71)
    g.setColour (djdeck::layout::colours::Accent);
    g.setFont (juce::Font (juce::FontOptions ("Segoe UI", 11.0f, juce::Font::bold)));
    g.drawText (juce::String::fromUTF8 (u8"DECK 1 — ") + trackTitleA,
                juce::Rectangle<int> (12, 8, area.getWidth() - 24, 16),
                juce::Justification::centredLeft, false);

    // Deck 2 (vermelho) — banda inferior (y=71..137); o label e 8 px abaixo
    // do topo da SUA banda, como no HTML.
    g.setColour (djdeck::layout::colours::Cue);
    g.drawText (juce::String::fromUTF8 (u8"DECK 2 — ") + trackTitleB,
                juce::Rectangle<int> (12, halfHeight + 8, area.getWidth() - 24, 16),
                juce::Justification::centredLeft, false);
}

//==============================================================================
void BigWaveformsComponent::resized()
{
    // Alturas EXATAS dos nos do Figma (bigwaveform1: 71 px; bigwaveform2:
    // 66 px). A divisao em partes iguais (68/69) e o `reduced (2)` deixavam
    // as ondas fora das medidas do Figma e do prototipo HTML.
    const auto heightA = djdeck::layout::figmaNodebigwaveform1::heightPx;
    const auto heightB = djdeck::layout::figmaNodebigwaveform2::heightPx;

    waveformA.setBounds (0, 0, getWidth(), heightA);
    waveformB.setBounds (0, heightA, getWidth(), heightB);
}

//==============================================================================
void BigWaveformsComponent::setTrackTitle (int deckId, const juce::String& title)
{
    if (deckId == 1)
        trackTitleA = title;
    else if (deckId == 2)
        trackTitleB = title;
    repaint();
}

//==============================================================================
// Task 9b: aplica a posicao AUDIVEL a big waveform do deck indicado.
//
// Chamado pelo timer unico do MainComponent, que ja leu a posicao audivel
// do player. Receber o valor JA LIDO (em vez de a onda consultar o player
// por conta propria) e o que garante que a big waveform e a mini waveform
// representem EXATAMENTE o mesmo instante.
void BigWaveformsComponent::setDeckPosition (int deckId, double audibleSeconds)
{
    if (deckId == 1)
        waveformA.setPositionSeconds (audibleSeconds);
    else if (deckId == 2)
        waveformB.setPositionSeconds (audibleSeconds);
}

//==============================================================================
// A taxa do motor, para a escala da onda e da grade. A rampa so' mexe no
// desenho quando muda: um valor igual ao que ja la esta nao re-desenha.
void BigWaveformsComponent::setDeckPlaybackRate (int deckId, double rate)
{
    if (deckId == 1)
        waveformA.setPlaybackRate (rate);
    else if (deckId == 2)
        waveformB.setPlaybackRate (rate);
}

//==============================================================================
void BigWaveformsComponent::loadURL(int deckId, const juce::URL& url)
{
    if (deckId == 1)
        waveformA.loadURL(url);
    else if (deckId == 2)
        waveformB.loadURL(url);
}

//==============================================================================
// Task 9, Step 4: carrega a faixa no deck indicado.
//
// Ordem de preferencia:
//   1. blob do nivel 2048 (resolucao nativa da big waveform);
//   2. blob do nivel 1024 (fallback: evita decodificar o arquivo);
//   3. loadURL() — caminho antigo, decodifica sob demanda.
//
// A grade e aplicada em TODOS os casos: mesmo sem blob persistido, a
// big waveform mostra a grade de batidas.
void BigWaveformsComponent::loadTrack(int deckId, const juce::URL& url,
                                      const BeatGrid& grid,
                                      const juce::MemoryBlock& peaks,
                                      const juce::MemoryBlock& peaksMini)
{
    BigWaveformComponent* waveform = (deckId == 1) ? &waveformA
                                        : (deckId == 2) ? &waveformB
                                                        : nullptr;

    if (waveform == nullptr)
        return;

    if (peaks.getSize() > 0)
    {
        waveform->loadPeaks (peaks);
    }
    else if (peaksMini.getSize() > 0)
    {
        waveform->loadPeaks (peaksMini);
    }
    else
    {
        // Sem picos persistidos: decodifica sob demanda (caminho antigo).
        waveform->loadURL (url);
    }

    waveform->setBeatGrid (grid.toMarkers());
}

//==============================================================================
void BigWaveformsComponent::applyPersistedPeaks(int deckId, const juce::MemoryBlock& peaks)
{
    if (peaks.getSize() <= 0)
        return;

    BigWaveformComponent* waveform = (deckId == 1) ? &waveformA
                                        : (deckId == 2) ? &waveformB
                                                        : nullptr;

    if (waveform == nullptr)
        return;

    waveform->loadPeaks (peaks);
}

//==============================================================================
void BigWaveformsComponent::applyBeatGrid(int deckId, const BeatGrid& grid)
{
    BigWaveformComponent* waveform = (deckId == 1) ? &waveformA
                                        : (deckId == 2) ? &waveformB
                                                        : nullptr;

    if (waveform == nullptr)
        return;

    waveform->setBeatGrid (grid.toMarkers());
}

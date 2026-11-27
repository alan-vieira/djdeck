#pragma once

#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_core/juce_core.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include "BigWaveformComponent.h"
#include "DeckPlayer.h"

//==============================================================================
// As duas ondas rolantes do topo: deck 1 acima, deck 2 abaixo.
//
// Cada BigWaveform tem a agulha FIXA no centro e a onda rola por baixo dela.
//
// Ver docs/DOCUMENTACAO_LAYOUT_UI.md §4.1.
class BigWaveformsComponent : public juce::Component,
                              public juce::Timer
{
public:
    BigWaveformsComponent (juce::AudioFormatManager& formatManagerToUse,
                           juce::AudioThumbnailCache& cacheToUse,
                           DeckPlayer* playerAToUse,
                           DeckPlayer* playerBToUse);
    ~BigWaveformsComponent() override;

    void paint (juce::Graphics& g) override;
    void resized() override;

    // Timer: mantem as duas ondas sincronizadas com a reproducao.
    void timerCallback() override;

    // Carrega a URL apenas na onda do deck especificado (1 ou 2).
    void loadURL(int deckId, const juce::URL& url);

    // Task 9, Step 4: carrega uma faixa NO deck indicado, usando os picos
    // JA PERSISTIDOS no banco quando existem.
    //
    // `peaks` e o blob "jatm" lido de waveform_levels para o nivel 2048
    // (a resolucao da big waveform). `peaksMini` e o blob do nivel 1024,
    // usado como fallback: se so o nivel de 1024 existir no banco, o big
    // waveform aceita-o (a resolucao visual difere ligeiramente, mas evita
    // decodificar o arquivo inteiro em background).
    //
    // Se nenhum dos blobs existir, cai no caminho antigo: loadURL() com
    // FileInputSource, que decodifica sob demanda.
    void loadTrack(int deckId, const juce::URL& url,
                   const BeatGrid& grid,
                   const juce::MemoryBlock& peaks,
                   const juce::MemoryBlock& peaksMini = {});



    // Task 9, Step 5: troca a waveform do deck para a versao persistida,
    // sem recarregar o audio. Usado quando a analise termina enquanto a
    // faixa esta a tocar.
    void applyPersistedPeaks(int deckId, const juce::MemoryBlock& peaks);

    // Task 9, Step 5: aplica a grade ativa a big waveform do deck.
    void applyBeatGrid(int deckId, const BeatGrid& grid);

    // Define o título da faixa exibido no label da big waveform.
    void setTrackTitle(int deckId, const juce::String& title);

    // Acesso as ondas, para o cabecalho do deck marcar os hot cues.
    BigWaveformComponent& getWaveformA() { return waveformA; }
    BigWaveformComponent& getWaveformB() { return waveformB; }

private:
    BigWaveformComponent waveformA;
    BigWaveformComponent waveformB;

    DeckPlayer* playerA;
    DeckPlayer* playerB;

    juce::String trackTitleA;
    juce::String trackTitleB;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BigWaveformsComponent)
};

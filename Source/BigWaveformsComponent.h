#pragma once

#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_core/juce_core.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include "BigWaveformComponent.h"
// Task 9b: o include de "DeckPlayer.h" foi removido — este componente nao
// consulta mais o player (a posicao audivel e entregue pelo MainComponent).

//==============================================================================
// As duas ondas rolantes do topo: deck 1 acima, deck 2 abaixo.
//
// Cada BigWaveform tem a agulha FIXA no centro e a onda rola por baixo dela.
//
// Ver docs/DOCUMENTACAO_LAYOUT_UI.md §4.1.
class BigWaveformsComponent : public juce::Component
{
public:
    BigWaveformsComponent (juce::AudioFormatManager& formatManagerToUse,
                           juce::AudioThumbnailCache& cacheToUse);
    ~BigWaveformsComponent() override;

    void paint (juce::Graphics& g) override;
    void resized() override;

    // Task 9b: aplica a posicao AUDIVEL (segundos de arquivo) a big
    // waveform do deck indicado (1 ou 2).
    //
    // Chamado pelo timer unico do MainComponent. Este componente NAO tem
    // timer proprio: dois timers de GUI com fase independente consultariam
    // a posicao em instantes diferentes, acrescentando ate 33 ms de desvio
    // entre a big waveform e a mini waveform.
    void setDeckPosition (int deckId, double audibleSeconds);

    // A taxa a que o motor do deck corre o audio (a RAMPADA). Entra na escala
    // da onda e da grade: sem ela, a grande waveform desenha em tempo de
    // FICHEIRO e nunca acompanha o audio — e com o sync ligado as duas grades
    // deslizam uma contra a outra em vez de encaixar.
    void setDeckPlaybackRate (int deckId, double rate);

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

    // Task 9b: os pointers para os DeckPlayer foram removidos. A posicao
    // audivel e entregue pelo timer unico do MainComponent (metodo
    // setDeckPosition), em vez de este componente consultar o player por
    // conta propria — era essa consulta independente que gerava o desvio de
    // fase entre as duas waveforms.

    juce::String trackTitleA;
    juce::String trackTitleB;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BigWaveformsComponent)
};

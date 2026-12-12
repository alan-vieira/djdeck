#pragma once

#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_core/juce_core.h>
#include <juce_graphics/juce_graphics.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "BeatGrid.h"

//==============================================================================
// Onda rolante de topo, com agulha FIXA no centro.
//
// O comportamento e oposto ao da waveform do deck:
//   - BigWaveform: agulha fixa no centro; a onda rola por baixo dela.
//   - MiniWaveform: agulha movel; a faixa inteira fica visivel e parada.
//
// A janela de tempo visivel e simetrica em torno da posicao atual:
//
//     visivel = [ posicao - janela/2 , posicao + janela/2 ]
//
// Como a janela e simetrica, `posicao` cai exatamente no pixel central — e a
// agulha e desenhada em width/2, sem depender do calculo da janela.
//
// No instante posicao = 0, a metade esquerda cai antes do inicio da faixa e
// fica vazia: e exatamente o "inicio cravado na agulha" do Rekordbox.
//
// Ver docs/DOCUMENTACAO_LAYOUT_UI.md §4.1.
class BigWaveformComponent : public juce::Component,
                             public juce::ChangeListener
{
public:
    // O AudioThumbnail precisa do format manager (para decodificar o arquivo)
    // e do cache (para reaproveitar picos ja computados entre sessoes).
    BigWaveformComponent (juce::AudioFormatManager& formatManagerToUse,
                          juce::AudioThumbnailCache& cacheToUse);
    ~BigWaveformComponent() override;

    void paint (juce::Graphics& g) override;

    // Carrega uma URL de audio. Usa FileInputSource: o AudioThumbnail le o
    // arquivo em background thread em vez de manter o audio inteiro na memoria
    // (10 min a 44.1 kHz stereo = ~212 MB por faixa).
    void loadURL (const juce::URL& url);

    // Carrega os picos JA CALCULADOS (Task 9, Step 4).
    //
    // `blob` e o conteudo de juce::AudioThumbnail::saveTo() (formato "jatm")
    // lido do banco. E o mesmo formato que o thumbnail produz — so muda a
    // origem: em vez de decodificar o arquivo, os picos vem prontos.
    //
    // Se o blob for invalido ou de outra versao, a waveform fica vazia e o
    // chamador pode cair no caminho de decodificacao (loadURL).
    void loadPeaks (const juce::MemoryBlock& blob);

    // Verdadeiro se ha picos carregados (do banco ou decodificados).
    bool hasPeaks() const noexcept { return fileLoaded; }

    // Define a posicao de reproducao, em segundos. A agulha fica fixa no
    // centro; a onda se desloca sob ela.
    void setPositionSeconds (double seconds);
    double getPositionSeconds() const { return positionSeconds; }

    // Diagnostico: o que o thumbnail ja sabe. total=0 significa que nenhuma
    // amostra foi processada ainda -> nada pode ser desenhado.
    double getThumbnailTotalLength() const noexcept { return audioThumb.getTotalLength(); }
    int getThumbnailChannels() const noexcept { return audioThumb.getNumChannels(); }

    // Grade de beats, em tempo absoluto (segundos). Vazio = sem grade.
    void setBeatGrid (const juce::Array<BeatMarker>& beats);
    const juce::Array<BeatMarker>& getBeatGrid() const { return beatGrid; }

    // Marcadores de hot cue: 8 posicoes em segundos. -1 = nao definido.
    void setHotCueTimes (const juce::Array<double>& timesInSeconds);
    const juce::Array<double>& getHotCueTimes() const { return hotCueTimes; }

    // Duracao da janela visivel, em segundos (padrao 30 s).
    void setWindowSeconds (double seconds);
    double getWindowSeconds() const { return windowSeconds; }

    // A taxa a que o motor esta' a correr o AUDIO (a rampada, nao a pedida).
    // Entra na escala do desenho: sem ela, a waveform e a grade ficam no tempo
    // do FICHEIRO e nunca acompanham o audio — com o sync ligado, as duas
    // grades deslizam uma contra a outra em vez de encaixar.
    // 1.0 (por omissao) e' a identidade: com o pitch a zero nada muda.
    void setPlaybackRate (double rateSecondsPerFileSecond);
    double getPlaybackRate() const noexcept { return playbackRate; }

    // ChangeListener — o thumbnail avisa quando os picos ficam disponiveis.
    void changeListenerCallback (juce::ChangeBroadcaster* source) override;

private:
    void drawWaveform (juce::Graphics& g, const juce::Rectangle<int>& area);
    void drawBeatGrid (juce::Graphics& g, const juce::Rectangle<int>& area);
    void drawNeedle (juce::Graphics& g, const juce::Rectangle<int>& area);
    void drawCueMarkers (juce::Graphics& g, const juce::Rectangle<int>& area);

    juce::AudioFormatManager& formatManager;
    juce::AudioThumbnailCache& thumbnailCache;
    juce::AudioThumbnail audioThumb;

    double positionSeconds = 0.0;
    double windowSeconds = 30.0;
    double playbackRate = 1.0;   // taxa do motor; 1 = sem pitch

    juce::Array<BeatMarker> beatGrid;
    juce::Array<double> hotCueTimes;

    bool fileLoaded = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BigWaveformComponent)
};
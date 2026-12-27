#pragma once

#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_core/juce_core.h>
#include <juce_events/juce_events.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_graphics/juce_graphics.h>
#include "DeckPlayer.h"
#include "DeckMasterState.h"
#include "DeckSyncController.h"
#include "DeckComponent.h"
#include "BigWaveformsComponent.h"
#include "LibraryComponent.h"
#include "MixerComponent.h"
#include "MixerDeviceScanner.h"
#include "RekordboxLookAndFeel.h"
#include "AnalysisService.h"
#include "LibraryDatabase.h"
#include "LibraryStore.h"

//==============================================================================
// Componente principal da aplicação.
// Gerencia o AudioAppComponent (callback de áudio), 2 decks, mixer e playlist.
//
// juce::DragAndDropContainer é um MIXIN (não deriva de Component), então pode
// conviver com juce::AudioAppComponent. Ele fornece startDragging(), que é o
// que permite arrastar uma faixa da playlist até um deck.
class MainComponent : public juce::AudioAppComponent,
                      public juce::DragAndDropContainer,
                      public juce::Button::Listener,
                      public juce::Timer
{
public:
    // `initialiseAudio` default true (producao). O modo snapshot do Main.cpp
    // instancia off-screen com false: renderizar um PNG nao precisa de
    // device de audio (setAudioChannels fica por chamar).
    explicit MainComponent (bool initialiseAudio = true);
    ~MainComponent() override;

    // AudioAppComponent
    void prepareToPlay(int samplesPerBlockExpected, double sampleRate) override;
    void getNextAudioBlock(const juce::AudioSourceChannelInfo& bufferToFill) override;
    void releaseResources() override;

    void paint(juce::Graphics&) override;
    void paintOverChildren(juce::Graphics&) override;
    void resized() override;

    // Button::Listener
    void buttonClicked(juce::Button* button) override;

    // Task 9b: o tick do playhead (~30 fps).
    //
    // Le a posicao AUDIVEL de cada deck UMA VEZ e distribui o MESMO valor
    // para a big waveform, a mini waveform, o jog e o header.
    //
    // Este e o UNICO timer de playhead da aplicacao: timers de GUI com fase
    // independente consultariam a posicao em instantes diferentes,
    // acrescentando ate 33 ms de desvio entre a big waveform e a mini
    // waveform.
    void timerCallback() override;

private:
    // M1: qual deck e o master na relacao master/escravo.
    DeckMasterState masterState;

    // Aplica o estado master/escravo aos decks: o escravo segue o tempo do
    // master e o SYNC fica ligado.
    void applyMasterState();

    // O par de BPM a que o escravo foi aplicado pela última vez. O timer
    // re-aplica a razão só quando este par muda — assim o motor não leva uma
    // escrita 30 vezes por segundo.
    double lastSyncedMasterBpm = -1.0;
    double lastSyncedSlaveBpm = -1.0;

    // O factor de fase do servo (spec v0.8.0 §5.3) — e o que ficou escrito
    // no motor. O servo desloca-se de 0,95 a 1,05 durante a correccao e
    // volta a 1.0 na banda morta, pelo que a escrita e' por EVENTO (o factor
    // mudou mais do que um cabelo), nao a cada quadro.
    double syncPhaseFactor          = 1.0;
    double writtenSyncPhaseFactor   = 1.0;

    // O servo de fase NÃO precisa correr a cada quadro (30 Hz): a correção
    // de fase converge em segundos, não em milissegundos. Conta frames e só
    // executa o servo a cada `syncServoPeriod` frames (~5 Hz a 30 Hz de
    // timer), evitando que o sync ligue e o motor seja reescrito 30 vezes
    // por segundo — o que se ouve como "rodando pesado".
    int syncServoFrameCounter = 0;
    static constexpr int syncServoPeriod = 6;   // 30 fps / 6 = 5 Hz

    // Aplica a RAZÃO a um escravo concreto. Chamada no clique do SYNC/MASTER
    // e pelo timer, mas só quando a razão muda (por evento, não a cada
    // quadro — ver `applySyncToSlave`).
    void applySyncToSlave (DeckComponent* slave, DeckComponent* master);

    // Alinha a FASE do escravo com a do mestre, com um SEEK único, e só com
    // os dois decks a tocar.
    void alignPhaseWithMaster (DeckComponent* slave, DeckComponent* master);
    // Áudio.
    // NOTA: juce::AudioAppComponent já possui um member `AudioDeviceManager& deviceManager`
    // (protected) que é o manager realmente usado por setAudioChannels(). Declarar outro
    // member com o mesmo nome aqui esconderia o da base e criaria dois managers distintos.
    // Por isso usamos o manager herdado da base.
    juce::AudioFormatManager formatManager;

    // Caches de miniaturas de waveform — UM PARA CADA RESOLUCAO.
    //
    // IMPORTE: o juce::AudioThumbnailCache indexa os thumbs pelo hashCode do
    // SOURCE (o arquivo), e NAO pela resolucao. Mini (1024 samples) e Big
    // (2048 samples) do MESMO arquivo cairiam no MESMO slot do cache, com
    // dados de resolucao errada — a waveform sairia corrompida ou vazia.
    // Por isso cada resolucao tem seu proprio cache.
    //
    // IMPORTANTE: declarados ANTES dos decks de proposito. Os membros sao
    // destruidos na ordem inversa da declaracao, e o destructor do
    // AudioThumbnail (dentro do MiniWaveformComponent de cada deck) acessa
    // este cache. Se o cache fosse destruido primeiro, teriamos um
    // use-after-free no encerramento do app.
    juce::AudioThumbnailCache miniThumbnailCache{ 5 };
    juce::AudioThumbnailCache bigThumbnailCache{ 5 };

    MixerDeviceScanner deviceScanner;
    juce::MixerAudioSource mixerSource;

    // Decks
    std::unique_ptr<DeckPlayer> deckPlayer1;
    std::unique_ptr<DeckPlayer> deckPlayer2;
    std::unique_ptr<DeckComponent> deck1;
    std::unique_ptr<DeckComponent> deck2;

    // Biblioteca de faixas (Task 8).
    //
    // A conexao GUI do LibraryDatabase e propriedade do MainComponent: e
    // repassada por REFERENCIA ao PlaylistComponent.
    //
    // O AnalysisService abre uma conexao SEPARADA para o MESMO ficheiro e
    // usa-a na worker: assim, uma transacao do worker so fica visivel para
    // a GUI depois do COMMIT. Ver o plano da Task 8, Step 5.
    //
    // ORDEM DE DESTRUICAO IMPORTANTE: os membros sao destruidos na ordem
    // INVERSA da declaracao. `library` (que os referencia) tem de ser
    // destruido ANTES deles, por isso `libraryDb` e `analysisService` sao
    // declarados ANTES de `library`.
    LibraryDatabase libraryDb;
    std::unique_ptr<AnalysisService> analysisService;

    // Task 9: le do banco o blob de picos persistidos de uma faixa.
    //
    // Tenta primeiro o nivel 2048 (nativo da big waveform) e cai para o
    // 1024 (o unico que a analise persiste hoje, e o nativo da mini
    // waveform). Devolve false se a faixa nao tem picos persistidos.
    [[nodiscard]]    bool loadPersistedPeaks (juce::int64 trackId, juce::MemoryBlock& blobOut,
                                int preferLevel = 2048) const;

    // Task 9: id da faixa atualmente carregada em cada deck (-1 = nenhuma).
    // Usado pelo callback de resultado tardio para saber a que deck
    // aplicar o grid e os picos recem-analisados.
    juce::int64 deckTrackIds[2] = { -1, -1 };

    // Seções do layout raiz (docs/DOCUMENTACAO_LAYOUT_UI.md §2.1)
    std::unique_ptr<BigWaveformsComponent> bigWaveforms;
    std::unique_ptr<MixerComponent> mixer;
    std::unique_ptr<LibraryComponent> library;

    // Modo de layout: false = Full (1440x900 com motor responsivo),
    // true = compacto (Figma "rekordbox - mini auto layout", 1289x904).
    bool compactMode = false;

    // Posições Y dos separadores entre módulos (modo Full), calculadas em
    // resized() e pintadas em paint(). Usam-se para desenhar as linhas finas
    // que setorizam os módulos (estilo Rekordbox: bigWaveforms | decks+mixer | library).
    int separatorYWaveToDecks = 0;
    int separatorYDecksToLib  = 0;
    // Posições X dos separadores verticais entre deck1|mixer e mixer|deck2.
    int separatorXDeck1ToMixer = 0;
    int separatorXMixerToDeck2 = 0;
    // Bounds da área decks+mixer (para as divisórias verticais preencherem só essa banda).
    int decksAndMixerY = 0;
    int decksAndMixerH = 0;
    bool separatorsVisible = false;

    // Look and feel personalizado.
    //
    // IMPORTANTE: este member DEVE ser o ULTIMO da classe. Os members sao
    // destruidos na ordem inversa da declaracao, e os widgets filhos usam este
    // LookAndFeel enquanto pintam. Se ele fosse destruido antes deles, o app
    // quebraria ao fechar. Ver docs/DOCUMENTACAO_LAYOUT_UI.md §6.
    RekordboxLookAndFeel lookAndFeel;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MainComponent)
};

#pragma once

#include <juce_core/juce_core.h>
#include <juce_events/juce_events.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include "BeatGrid.h"
#include "BeatGridEditor.h"
#include "BeatJumpComponent.h"
#include "DeckHeaderComponent.h"
#include "DeckPlayer.h"
#include "MockSliderLAF.h"
#include "HotCuePadsComponent.h"
#include "JogWheelComponent.h"
#include "KeyLockButton.h"
#include "PlaylistDragPayload.h"
#include "MiniWaveformComponent.h"

//==============================================================================
// UI de um deck completo.
//
// O deck 1 e o deck 2 sao o MESMO componente, com `mirrored` invertido.
//
// ┌──────────────────────────────────────────┐
// │  DeckHeaderComponent                     │  <- info da faixa
// ├──────────────────────────────────────────┤
// │  MiniWaveformComponent                   │  <- onda estatica, agulha movel
// ├────────────────────┬─────────────────────┤
// │                    │                     │
// │  BeatJumpComponent │  JogWheelComponent  │  <- deck 1: beat jump a esquerda
// │  OU                │      + CUE          │
// │  HotCuePadsComponent│     + Play         │  <- deck 2: hot cue a direita
// │                    │                     │
// ├────────────────────┴─────────────────────┤
// │  Rodape: slider de posicao (seek)         │
// │  Play/Pause e CUE ficam ao lado do jog    │
// └──────────────────────────────────────────┘
//
// O `mirrored` controla:
//
// | Elemento           | mirrored = false (deck 1) | mirrored = true (deck 2) |
// |--------------------|--------------------------|--------------------------|
// | Grade de pads      | a esquerda               | a direita                |
// | Jog wheel          | a direita                | a esquerda               |
// | CUE / Play         | a esquerda do jog        | a direita do jog         |
// | Rótulos de EQ      | a direita                | a esquerda               |
//
// Ver docs/DOCUMENTACAO_LAYOUT_UI.md §7.
class DeckComponent : public juce::Component,
                      public juce::Button::Listener,
                      public juce::Slider::Listener,
                      public juce::FileDragAndDropTarget,
                      public juce::DragAndDropTarget
{
public:
    // `useHotCuePads` = true mostra a grade de Hot Cue (deck 2);
    // false mostra a grade de Beat Jump (deck 1).
    DeckComponent (int deckId,
                   bool mirroredToUse,
                   bool useHotCuePadsToUse,
                   DeckPlayer* playerToUse,
                   juce::AudioFormatManager& formatManagerToUse,
                   juce::AudioThumbnailCache& cacheToUse);
    ~DeckComponent() override;

    // Ativa o modo compacto (layout direto do Figma "rekordbox - mini auto layout").
    // Quando ativo, resized() ignora DeckLayout::calculate() e usa as coordenadas
    // dos nós do LayoutConfigCompact.hpp.
    void setCompactMode (bool compact);

    void paint (juce::Graphics& g) override;
    void resized() override;

    // Escala global dos controlos (abaixo de 1280x768). Repassada pelo
    // MainComponent; 1.0 = sem escala.
    void setLayoutScale (float newScale);

    // Listeners
    void buttonClicked (juce::Button* button) override;
    void sliderValueChanged (juce::Slider* slider) override;
    void sliderDragStarted (juce::Slider* slider) override;
    void sliderDragEnded (juce::Slider* slider) override;

    // Arrastar-soltar de arquivos do sistema operacional
    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void filesDropped (const juce::StringArray& files, int x, int y) override;

    // Arrastar-soltar de faixa vinda da playlist (drag interno do app)
    bool isInterestedInDragSource (const juce::DragAndDropTarget::SourceDetails& details) override;
    void itemDragEnter (const juce::DragAndDropTarget::SourceDetails& details) override;
    void itemDragExit (const juce::DragAndDropTarget::SourceDetails& details) override;
    void itemDropped (const juce::DragAndDropTarget::SourceDetails& details) override;

    // Task 9b: aplica a posicao AUDIVEL a todos os indicadores deste deck
    // (mini waveform, jog e header).
    //
    // Chamado pelo timer unico do MainComponent, que ja leu a posicao
    // audivel do player. Receber o valor JA LIDO e o que garante que todos
    // os indicadores representem o MESMO instante que a big waveform.
    void applyPlayheadPosition (double audibleSeconds, double audibleRelative);

    // Chamado pela playlist para carregar uma faixa neste deck.
    void loadFile(juce::URL audioURL, double bpm);
    void loadFile(juce::URL audioURL, double bpm,
                  const juce::String& title, const juce::String& artist, const juce::String& key);

    // Task 9: sobrecarga que recebe a grade de batidas PERSISTIDA.
    //
    // A grade vem do banco (beat_grids.active_grid) e e aplicada a mini
    // waveform e ao Beat Jump. `grid` pode ser invalida/vazia: nesse caso
    // o deck simplesmente nao desenha grade.
    void loadFile(juce::URL audioURL, double bpm,
                  const juce::String& title, const juce::String& artist, const juce::String& key,
                  const BeatGrid& grid);

    // Task 9, Step 4: sobrecarga que recebe tambem o blob de picos
    // PERSISTIDOS no banco (waveform_levels, nivel 1024).
    //
    // Quando o blob existe, a mini waveform e carregada a partir dele
    // (loadPeaks) em vez de decodificar o arquivo inteiro em background.
    // Quando nao existe, cai no caminho antigo (loadURL).
    void loadFile(juce::URL audioURL, double bpm,
                  const juce::String& title, const juce::String& artist, const juce::String& key,
                  const BeatGrid& grid, const juce::MemoryBlock& peaks);

    // Task 10: informa o id da faixa carregada, para persistir edicoes de grade.
    // M11: o parametro chamava-se `id` e ocultava o membro `id` da classe
    // (warning C4458 no build Release).
    void setCurrentTrackId (juce::int64 newId) { currentTrackId = newId; }

    // Task 11: exibe o codigo Camelot DETECTADO (sem conversao). Chamar DEPOIS
    // de loadFile(); vazio = manter a conversao da notacao classica.
    void setDetectedCamelot (const juce::String& code);

    // Task 9: aplica o resultado de uma analise que terminou
    // enquanto a faixa ja estava a tocar neste deck.
    //
    // Atualiza o BPM no cabecalho e no jog wheel. NAO reinicia o audio: o
    // transporte continua a tocar na mesma posicao.
    void applyLateBpm (double bpm);

    // Task 9, Step 5: aplica a grade de batidas recem-analisada a mini
    // waveform e ao Beat Jump, sem recarregar o audio.
    void applyLateGrid (const BeatGrid& grid);

    // A grade ATIVA do deck (a que as waveforms mostram). O sync usa a sua
    // âncora — o primeiro pico da faixa — para medir a fase: as posições
    // cruas não bastam (a âncora vai de 0,045 s a 4,5 s nas faixas reais).
    const BeatGrid& getActiveGrid() const { return activeGrid; }

    // C3: alinha a grade ATIVA ao envelope do audio (um deslocamento global,
    // pela mediana das diferencas — ver snapGridToEnvelope). Se a grade mexeu,
    // aplica e publica pelo MESMO caminho do nudge: `applyBeatGrid` + o
    // callback que o owner persiste. Se nao mexeu, nao faz nada.
    void snapActiveGridToEnvelope (const float* envelope, int numEnvelopeSamples,
                                   double secondsPerEnvelopeSample, bool alignToPeak);

    // Task 9, Step 4: carrega os picos JA PERSISTIDOS no banco.
    //
    // `blob` e o conteudo de AudioThumbnail::saveTo() ("jatm") lido de
    // waveform_levels. Se estiver vazio ou invalido, o deck mantem a
    // waveform decodificada pelo loadURL (caminho de fallback).
    void loadPersistedPeaks (const juce::MemoryBlock& blob);

    // Task 9: notificado quando uma faixa e carregada neste deck, por
    // QUALQUER caminho (duplo-clique, arrastar-soltar, arquivos do sistema).
    //
    // `grid` e a grade ativa da faixa (pode estar invalida). `peaks` e o blob
    // de picos persistidos (pode estar vazio). O MainComponent usa ambos
    // para pintar a big waveform do topo sem decodificar o arquivo.
    std::function<void (int deckId, const juce::URL&, const BeatGrid&,
                          const juce::MemoryBlock& peaks)> onTrackLoaded;

    // Pedido do editor de grade: alinhar a grade ao envelope do audio
    // (ataque ou pico). Quem tem o envelope e' o owner (o MainComponent, que
    // ve o banco); quem aplica e' o deck (que tem a grade).
    std::function<void (bool alignToAttack)> onSnapRequested;

    // Drop de arquivo do sistema operacional. Se definido, o MainComponent
    // resolve a faixa na biblioteca e carrega com metadata + grade ativa;
    // sem ele o deck cai no caminho antigo (somente URL, sem grade).
    std::function<void (int deckId, const juce::File&)> onExternalFileDrop;

    // Notificado apos um drop interno da playlist: o deck ja recebeu o
    // trackId, e o coordenador pode entregar os picos persistidos.
    std::function<void (int deckId, juce::int64 trackId)> onTrackIdResolved;

    // Task 10: notificado quando o usuario edita a grade neste deck.
    // O MainComponent persiste (saveActiveBeatGrid) e publica a revisao para
    // big + mini waveform. `trackId` e o da faixa carregada no deck.
    std::function<void (int deckId, juce::int64 trackId, const BeatGrid&)> onGridEdited;

    DeckPlayer* getPlayer() const { return player; }
    int getDeckId() const { return id; }

    // Necessario para ligar o botao SYNC do header ao tempo do outro deck.
    DeckHeaderComponent& getHeader() { return header; }

    // Pitch efetivo (-16..+16) e BPM resultante mostrado no jog.
    double getPitchPercent() const { return jogWheel.getPitchPercent(); }
    double getEffectiveBpm() const { return jogWheel.getEffectiveBpm(); }
    void setPitchPercent (double percent);

    // O pitch pedido pelo JOG (o anel de pitch). E' um TRIM: NAO escreve a
    // base — a base e' do sync (ou 1.0). Escrever a base aqui aplicava o
    // pitch DUAS vezes (base × trim) e destruia a razao que o sync tinha
    // escrito — o deck ficava com o tempo errado E o jog a mostrar o valor
    // antigo.
    void applyJogPitch (double percent);

    //==========================================================================
    // A5: o caminho do comando EXTERNO (o sync).
    //
    // Comanda a razão no player e põe o deck no modo pedido, SEM tocar no
    // slider de pitch — o slider é o trim manual do utilizador e continua
    // onde estava. Em key lock o pitch fica intacto; em vinyl o pitch segue a
    // razão (o comportamento histórico).
    //
    // O antigo caminho passava por setPitchPercent(), que truncava a ±16% em
    // silêncio: o sync falhava quando a diferença de BPM pedia mais, e o
    // slider passava a mostrar um valor que não era o real.
    //==========================================================================
    void applySpeedRatio (double ratio, bool keyLock);

    //==========================================================================
    // O botao do Key Lock (o cadeado ao lado do slider de pitch).
    //
    // O botao e' a verdade do estado visivel; o modo no PLAYER segue-o. Um
    // comando externo (o SYNC) que ligue o key lock actualiza o botao sem
    // que o utilizador toque nele.
    //==========================================================================
    bool isKeyLockEnabled() const { return keyLockButton.isEnabled(); }
    void setKeyLockEnabled (bool enabled);
    void clickKeyLockButton() { keyLockButton.click(); }

    //==========================================================================
    // O botao do Quantize (Q): ao lado do slider de pitch.
    //
    // O botao e' a verdade do estado visivel; o estado e' lido por outros
    // modulos (p.ex. o snap de beat jump / hot cue) via isQuantizeEnabled().
    //==========================================================================
    bool isQuantizeEnabled() const { return quantizeEnabled; }
    void setQuantizeEnabled (bool enabled);
    void clickQuantizeButton()
    {
        // Alternar o estado do toggle dispara buttonClicked() (o DeckComponent
        // e' Button::Listener), que ja atualiza quantizeEnabled. Usar
        // sendNotification para que o callback seja invocado.
        quantizeButton.setToggleState (! quantizeButton.getToggleState(),
                                       juce::sendNotification);
    }

    /** Onde esta o botao (para os testes e para a verificacao visual). */
    juce::Rectangle<int> getKeyLockButtonBounds() const { return keyLockButton.getBounds(); }
    juce::Rectangle<int> getPitchSliderBounds() const { return pitchSlider.getBounds(); }
    juce::Rectangle<int> getQuantizeButtonBounds() const { return quantizeButton.getBounds(); }

    //==========================================================================
    // O SYNC está a mandar no tempo deste deck.
    //
    // Com o sync ligado, a BASE é escrita pelo sync e o trim do utilizador é
    // compensado (decisão do utilizador, como no Serato/Rekordbox): mexer no
    // pitch já não muda o que se ouve. Um controlo que parece funcionar e não
    // funciona é pior que um desactivado — por isso o slider fica desactivado
    // enquanto o sync estiver ligado, e a etiqueta passa a dizê-lo. O trim em
    // si não é apagado: volta a valer quando o sync se desliga.
    void setSyncEngaged (bool engaged)
    {
        pitchSlider.setEnabled (! engaged);
        pitchSlider.setTooltip (engaged
            ? juce::String::fromUTF8 (u8"Pitch — o SYNC manda no tempo (desactivo)")
            : juce::String::fromUTF8 (u8"Pitch / velocidade (+-16%)"));
    }

    [[nodiscard]] bool isPitchSliderEnabled() const { return pitchSlider.isEnabled(); }
    // `juce::SettableTooltipClient::getTooltip()` não é const, logo este
    // acesso também não pode ser.
    [[nodiscard]] juce::String getPitchSliderTooltip() { return pitchSlider.getTooltip(); }

private:
    void loadFileURL (juce::URL audioURL, double bpm = 0.0,
                      const juce::String& title = {},
                      const juce::String& artist = {}, const juce::String& key = {},
                      const BeatGrid& grid = {},
                      const juce::MemoryBlock& peaks = {});

    // Task 9: aplica a grade ativa a mini waveform e ao Beat Jump.
    void applyBeatGrid (const BeatGrid& grid);

    // Posiciona o editor de grade. Deve ser chamado tanto em resized() quanto
    // no clique do botao GRID: o editor comeca oculto, entao resized() nunca
    // o dimensiona se ele estiver escondido naquele momento.
    void updateGridEditorBounds();

    // Layout compacto (E3): geometria direta do Figma quando compactMode e true.
    void resizedCompact();

    int id;
    bool mirrored;
    bool useHotCuePads;

    // Escala global dos controlos (1.0 = sem escala).
    float layoutScale = 1.0f;

    // Modo compacto: quando true, resized() usa as coordenadas do
    // LayoutConfigCompact.hpp em vez de DeckLayout::calculate().
    bool compactMode = false;

    DeckPlayer* player;

    DeckHeaderComponent header;
    MiniWaveformComponent waveformDisplay;
    JogWheelComponent jogWheel;
    BeatJumpComponent beatJump;
    HotCuePadsComponent hotCuePads;
    KeyLockButton keyLockButton;

    // Transport
    juce::TextButton playButton { "Play" };
    juce::TextButton cueButton { "CUE" };

    juce::Slider pitchSlider { juce::Slider::LinearVertical, juce::Slider::NoTextBox };

    // Mock 08/10 (sandbox): rail fino + cursores pequenos nos sliders;
    // CUE/PLAY com borda colorida. Os LAFs vivem aqui para durarem mais
    // que os sliders aos quais sao anexados.
    MockSliderLAF pitchLaf { 17.5f, 11.25f, false };
    MockButtonLAF cueLaf { mock::cueBorder, true };   // circulares (mock 08)
    MockButtonLAF playLaf { mock::playBorder, true };

    // Slider inferior de posicao na faixa (seek). O Play alterna play/pause;
    // nao ha botao STOP nem setas << / >> — a posicao e ajustada aqui.
    juce::Slider positionSlider { juce::Slider::LinearHorizontal, juce::Slider::NoTextBox };
    bool positionSliderDragging = false;

    // Knob do filter (conforme Figma MainLayout_Full)
    juce::Slider filterKnob { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox };

    // Botao do Quantize (Q): ao lado do slider de pitch, acima do cadeado.
    // O botao e' a verdade do estado visivel; outros modulos leem via
    // isQuantizeEnabled(). Desligado = Q apagado (cinzento); ligado = Q em pitchBlue.
    juce::TextButton quantizeButton { "Q", "Q" };

    // Estado do quantize (o botao e' a verdade; nao e persistido entre sessoes).
    bool quantizeEnabled = false;

    // Estado visual do drag-and-drop (para dar feedback ao usuario)
    bool dragOverActive = false;

    // Task 9: grade ativa corrente (pode ser invalida = sem grade).
    //
    // O BPM EXIBIDO nao vive aqui: quem manda no jog e no cabecalho e
    // `DeckPlayer::getBpm()` (o BPM persistido da faixa, escalado pelo pitch).
    // O BPM dentro da grade (`activeGrid.bpm`) e o da GRADE — os marcadores
    // mandam no beat jump e na fase do sync. Ver `applyBeatGrid`.
    BeatGrid activeGrid;

    // Task 10: id da faixa carregada (-1 = nenhuma), para persistir a edicao.
    juce::int64 currentTrackId = -1;

    // Task 10: editor de grade (DJUCED-style). Visivel apenas no deck alvo.
    std::unique_ptr<BeatGridEditor> gridEditor;
    juce::TextButton gridEditButton { u8"GRID" };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DeckComponent)
};

#include "DeckComponent.h"
#include "DeckHeaderLayout.h"
#include "DeckTransportLayout.h"
#include "LayoutConfig.hpp"
#include "TagLibReader.h"
#include "TrackMetadata.h"
#include "BeatGrid.h"

//==============================================================================
DeckComponent::DeckComponent (int deckId,
                              bool mirroredToUse,
                              bool useHotCuePadsToUse,
                              DeckPlayer* playerToUse,
                              juce::AudioFormatManager& formatManagerToUse,
                              juce::AudioThumbnailCache& cacheToUse)
    : id (deckId),
      mirrored (mirroredToUse),
      useHotCuePads (useHotCuePadsToUse),
      player (playerToUse),
      header (deckId, mirrored),
      waveformDisplay (formatManagerToUse, cacheToUse),
      jogWheel (mirroredToUse),
      keyLockButton (deckId)
{
    addAndMakeVisible (header);
    addAndMakeVisible (waveformDisplay);
    addAndMakeVisible (jogWheel);

    // ---- Botao do Key Lock (o cadeado ao lado do slider de pitch) ----
    //
    // O botao comanda o MODO no player; o modo e' a verdade de baixo. O
    // inverso (o modo mudar por fora) actualiza o botao sem propagar de
    // volta — ver `applySpeedRatio`.
    keyLockButton.onToggled = [this] (bool enabled)
    {
        if (player == nullptr)
            return;

        // O modo muda; a RAZAO nao: o utilizador escolheu a velocidade e so
        // desligou o key lock.
        player->setSpeedMode (enabled ? DeckPlayer::SpeedMode::keyLock
                                      : DeckPlayer::SpeedMode::vinyl);
    };
    addAndMakeVisible (keyLockButton);

    // ---- Transport ----
    playButton.addListener (this);
    playButton.setTooltip ("Iniciar / pausar reproducao");
    playButton.setName ("deckPlay");
    addAndMakeVisible (playButton);

    cueButton.setClickingTogglesState (true);
    cueButton.setTooltip ("Monitoramento de fone (PFL)");
    cueButton.setName ("deckCue");
    addAndMakeVisible (cueButton);

    // ---- Velocidade (pitch) ----
    pitchSlider.setRange (-16.0, 16.0, 0.1);
    pitchSlider.setValue (0.0);
    // Nomeia o slider: o LookAndFeel usa este nome para desenhar os pinos de
    // referencia apenas no pitch (e nao nos faders de volume/EQ do mixer).
    pitchSlider.setName ("pitch");
    pitchSlider.setTooltip ("Pitch / velocidade (+-16%)");
    pitchSlider.setDoubleClickReturnValue (true, 0.0);
    pitchSlider.addListener (this);
    addAndMakeVisible (pitchSlider);

    // ---- Posicao na faixa (seek) ----
    positionSlider.setRange (0.0, 1.0, 0.0001);
    positionSlider.setValue (0.0);
    positionSlider.setName ("position");
    positionSlider.setTooltip (juce::String::fromUTF8 (u8"Posicao na faixa — arraste para seek"));
    positionSlider.addListener (this);
    addAndMakeVisible (positionSlider);

    // ---- Grade de pads DENTRO do deck ----
    // Deck 1 mostra Beat Jump; deck 2 mostra Hot Cue. Antes os dois componentes
    // existiam como membros mas nunca entraVam na arvore, entao nada aparecia.
    if (useHotCuePads)
        addAndMakeVisible (hotCuePads);
    else
        addAndMakeVisible (beatJump);

    // ---- Jog wheel: scratch desloca a posicao ----
    jogWheel.onScratch = [this] (float deltaRadians)
    {
        if (player == nullptr)
            return;

        // ~0.15 s por radiano.
        player->setPosition (player->getPositionInSeconds() + deltaRadians * 0.15);
    };

    // Arrastar o jog no modo PITCH tem de mover tambem o slider e a taxa
    // de reproducao; caso contrario o disco e o audio divergem.
    jogWheel.onPitchChanged = [this] (float percent)
    {
        applyJogPitch (static_cast<double> (percent));
    };

    // ---- Beat jump: move em fracoes de batida ----
    //
    // O salto segue a GRADE, nao o BPM nominal. Numa grade dinamica (os
    // marcadores reais da faixa) o BPM nominal nao diz onde estao as batidas,
    // e o salto aterrava ENTRE marcadores. O rekordbox salta sobre a grade
    // (`FormattedBeatGrid::getSamplePosBeyondBeats`, §3 do relatorio RE).
    beatJump.onBeatJump = [this] (double fraction)
    {
        if (player == nullptr)
            return;

        // A posicao de PARTIDA e a audivel (o que se ouve), nao o read head:
        // o read head adianta a latencia do motor, e o salto tinha de sair de
        // onde o utilizador ouve a musica.
        const auto audible = player->getAudiblePositionInSeconds();
        const auto target = jumpTarget (activeGrid, audible, fraction);

        if (target.valid)
        {
            // `setAudiblePosition` (e nao `setPosition`): o seek fica na
            // posicao AUDIVEL — compensa a latencia do motor e realinha o
            // motor de tempo com o seek. Com `setPosition` o audio ficava
            // adiantado e o motor de tempo nao era realinhado.
            player->setAudiblePosition (target.targetSeconds);
            return;
        }

        // Sem grade, ou com o alvo fora dela: cai no modelo nominal, que e' o
        // comportamento de sempre.
        const auto bpm = player->getBpm() > 0.0 ? player->getBpm() : 120.0;
        const auto secondsPerBeat = 60.0 / bpm;

        player->setAudiblePosition (audible + fraction * secondsPerBeat);
    };

    // ---- Hot cue: arma um cue ou salta para ele ----
    hotCuePads.onCueClicked = [this] (int padIndex, double seconds, bool isSetting)
    {
        if (player == nullptr)
            return;

        if (isSetting)
        {
            // Arma um cue novo na posicao AUDIVEL (o que se ouve AGORA).
            //
            // Task 9b: armar com o READ HEAD gravava o marcador a DIREITA do
            // ponto onde o usuario clicou — porque a agulha e desenhada na
            // posicao audivel, que fica ATRAS do read head.
            const auto position = player->getAudiblePositionInSeconds();
            hotCuePads.setCueTime (padIndex, position);
        }
        else if (seconds >= 0.0)
        {
            // Salta para o cue existente.
            //
            // Task 9b: setAudiblePosition() (e nao setPosition()) compensa a
            // latencia do deck, para que o audio que sai seja EXATAMENTE o
            // do marcador desenhado na waveform.
            player->setAudiblePosition (seconds);
        }
    };

    // Arrastar-soltar de arquivos.
    //
    // IMPORTANTE para o drag-and-drop: o JUCE localiza o alvo do drop via
    // Component::getComponentAt(), que consulta Component::hitTest(). Com
    // setInterceptsMouseClicks(false, ...), o hitTest() do deck so retorna
    // true se algum FILHO estiver sob o cursor — e getComponentAt() devolvia
    // nullptr nas areas do deck sem nenhum filho, o que fazia o drop falhar
    // silenciosamente.
    //
    // Com (true, true) o deck inteiro e um alvo de hit-test valido, e os
    // botoes/sliders filhos continuam recebendo os cliques normalmente.
    setInterceptsMouseClicks (true, true);
    setWantsKeyboardFocus (false);

    // Task 9b: este deck NAO tem timer proprio. O unico timer de 30 fps
    // vive no MainComponent, que le a posicao audivel de cada deck UMA VEZ
    // e a distribui para a big waveform, a mini waveform, o jog e o header.
    //
    // Motivo (brief da Task 9b, Regra 1): dois timers de GUI com fase
    // independente consultam a posicao em instantes diferentes, o que
    // acrescentava ate 33 ms de desvio entre a big waveform e a mini
    // waveform — o mesmo limite que a Task 9b existe para eliminar.

    // SafePointer: usado pelos callbacks abaixo. Declarado ANTES deles porque
    // um handler pode chegar depois da destruicao do deck no shutdown.
    juce::Component::SafePointer<DeckComponent> safeThis (this);

    // ---- Task 10: editor de grade (DJUCED-style) ----
    // O editor e um overlay que so aparece no deck alvo, quando o usuario
    // aperta GRID. Nao tem timer proprio: reage a cliques nos botoes.
    gridEditor = std::make_unique<BeatGridEditor>();
    // addAndMakeVisible() chama setVisible(true) internamente: esconder ANTES
    // dela nao adianta. Adicione como filho oculto e deixe o botao GRID abrir.
    addChildComponent (*gridEditor);

    // Qualquer acao no editor dispara a publicacao para o MainComponent, que
    // persiste e replica a revisao na big waveform. O deck so encaminha —
    // nao duplica aritmetica de grade (R1 do plano).
    const auto publishGrid = [safeThis] (const BeatGrid& grid)
    {
        if (safeThis == nullptr || ! grid.isValid())
            return;

        safeThis->activeGrid = grid;
        safeThis->applyBeatGrid (grid);

        if (safeThis->onGridEdited != nullptr)
            safeThis->onGridEdited (safeThis->id, safeThis->currentTrackId, grid);
    };
    gridEditor->onGridChanged = publishGrid;

    // C3: o pedido de snap vem do editor de grade; o envelope e' do owner.
    gridEditor->onSnapRequested = [safeThis] (bool alignToAttack)
    {
        if (safeThis->onSnapRequested != nullptr)
            safeThis->onSnapRequested (alignToAttack);
    };

    // Botao X dentro do painel: fecha o editor e sincroniza o botao GRID.
    gridEditor->onClose = [safeThis]
    {
        if (safeThis == nullptr)
            return;

        safeThis->gridEditButton.setToggleState (false, juce::dontSendNotification);

        if (safeThis->gridEditor != nullptr)
            safeThis->gridEditor->setVisible (false);
    };

    // O BPM e o modo tambem sao espelhados no cabecalho/jog ao editar.
    gridEditor->onBpmChanged = [safeThis] (double bpm)
    {
        if (safeThis == nullptr)
            return;
        if (safeThis->player != nullptr)
            safeThis->player->setBpm (bpm);
        safeThis->header.setBpm (bpm);
        safeThis->jogWheel.setBpm (bpm);
    };

    gridEditButton.setClickingTogglesState (true);
    gridEditButton.setTooltip (u8"Abrir/fechar editor de grade (DJUCED)");
    gridEditButton.setName (u8"gridEdit");
    gridEditButton.addListener (this);
    addAndMakeVisible (gridEditButton);

    // Clique na mini waveform define o downbeat no beat mais proximo
    // (Step 3 do brief). O componente so报告a o tempo; a decisao e do editor.
    waveformDisplay.onDownbeatClicked = [safeThis] (double seconds)
    {
        if (safeThis == nullptr || safeThis->gridEditor == nullptr)
            return;
        safeThis->gridEditor->setDownbeatAt (seconds);
    };

    // D5: a wiring de `player->setBpmDetectedHandler()` foi REMOVIDA junto com
    // o handler (ver a nota em DeckPlayer.cpp). O deck nao inicia deteccao de
    // BPM: o valor vem do banco (Task 9) ou da tag. A atualizacao tardia —
    // a analise da biblioteca que termina com a faixa ja carregada — entra por
    // `applyLateBpm()`, chamada pelo MainComponent.
}

DeckComponent::~DeckComponent() = default;

//==============================================================================
void DeckComponent::paint (juce::Graphics& g)
{
    g.fillAll (djdeck::layout::colours::Panel);

    // Feedback visual quando uma faixa esta sendo arrastada sobre este deck.
    if (dragOverActive)
    {
        g.setColour (djdeck::layout::colours::Accent.withAlpha (0.25f));
        g.fillRect (getLocalBounds());

        g.setColour (djdeck::layout::colours::Accent);
        g.drawRect (getLocalBounds(), 2);

        g.setFont (juce::Font (juce::FontOptions (18.0f)));
        g.setColour (djdeck::layout::colours::Primary);
        g.drawText ("Solte para carregar", getLocalBounds(), juce::Justification::centred, true);
    }
}

//==============================================================================
void DeckComponent::resized()
{
    auto area = getLocalBounds().reduced (2);

    // Posicao absoluta do deck no canvas do Figma (para calcular posicoes relativas dos filhos)
    auto deckAbsX = ! mirrored ? djdeck::layout::figmaNodedeck1::xPx
                                     : djdeck::layout::figmaNodedeck2::xPx;
    auto deckAbsY = ! mirrored ? djdeck::layout::figmaNodedeck1::yPx
                                     : djdeck::layout::figmaNodedeck2::yPx;

    // Passa a posicao absoluta do deck para o cabecalho (posicionamento dos textos)
    header.setDeckPosition (static_cast<int> (deckAbsX), static_cast<int> (deckAbsY));

    // ---- Cabecalho: altura do nó do Figma (deckHeader) ----
    // Posicionado em (0, 0) relativo ao deck, com altura do nó do Figma.
    header.setBounds (0, 0, area.getWidth(), djdeck::layout::deckHeader::heightPx);

    // ---- Miniwaveform: abaixo do cabecalho (miniwaveform1 ou miniwaveform2 relativo ao deck) ----
    auto mwNodeX = ! mirrored ? djdeck::layout::figmaNodeminiwaveform1::xPx
                                    : djdeck::layout::figmaNodeminiwaveform2::xPx;
    auto mwNodeY = ! mirrored ? djdeck::layout::figmaNodeminiwaveform1::yPx
                                    : djdeck::layout::figmaNodeminiwaveform2::yPx;
    auto mwNodeW = ! mirrored ? djdeck::layout::figmaNodeminiwaveform1::widthPx
                                    : djdeck::layout::figmaNodeminiwaveform2::widthPx;
    auto mwNodeH = ! mirrored ? djdeck::layout::figmaNodeminiwaveform1::heightPx
                                    : djdeck::layout::figmaNodeminiwaveform2::heightPx;

    const auto mwRelX = static_cast<int> (mwNodeX - deckAbsX);
    const auto mwRelY = static_cast<int> (mwNodeY - deckAbsY);
    const auto mwW    = static_cast<int> (mwNodeW);
    const auto mwH    = static_cast<int> (mwNodeH);

    // Sem `reduced (2)`: o no do Figma ja mede 670 x 34 exatamente na
    // posicao 0,181 (relativo ao deck: 0,44). A reducao de 2 px encolhia e
    // deslocava a onda em relacao ao cabecalho e ao deck.
    waveformDisplay.setBounds (juce::Rectangle<int> (mwRelX, mwRelY, mwW, mwH));

    // ---- Slider de posicao e grade de pads no rodape ----
    // Geometria centralizada em DeckTransportLayout (funcao pura, coberta por
    // teste), para nao repetir o defeito do retangulo calculado e nunca usado.
    const auto transport = djdeck::DeckTransportLayout::calculate (
        area, djdeck::layout::deckTransport::heightPx, mirrored);

    positionSlider.setBounds (transport.position);

    if (useHotCuePads)
        hotCuePads.setBounds (transport.pads);
    else
        beatJump.setBounds (transport.pads);
    // ---- Jog wheel, CUE, Play e pitch (todos a partir dos nos do Figma, relativos ao deck) ----

        // Jog wheel: posicao relativa ao deck (jog1 para deck 1, jog2 para deck 2)
    auto jogNodeX = ! mirrored ? djdeck::layout::figmaNodejog1::xPx
                                     : djdeck::layout::figmaNodejog2::xPx;
    auto jogNodeY = ! mirrored ? djdeck::layout::figmaNodejog1::yPx
                                     : djdeck::layout::figmaNodejog2::yPx;
    auto jogNodeW = ! mirrored ? djdeck::layout::figmaNodejog1::widthPx
                                     : djdeck::layout::figmaNodejog2::widthPx;

    const auto jogRelX = static_cast<int> (jogNodeX - deckAbsX);
    const auto jogRelY = static_cast<int> (jogNodeY - deckAbsY);
    const auto jogSize = static_cast<int> (jogNodeW);

    auto jogArea = juce::Rectangle<int> (jogRelX, jogRelY, jogSize, jogSize);
    jogWheel.setBounds (jogArea);

    // Pitch slider: posicao absoluta do Figma convertida para relativa ao deck.
    // Fica SEMPRE à direita do jog wheel nos dois decks (o espelhamento inverte o
    // lado do jog, o pitch acompanha o jog).
        auto pitchNodeX = ! mirrored ? djdeck::layout::figmaNodepitch_slider_1::xPx
                                           : djdeck::layout::figmaNodepitch_slider_2::xPx;
        auto pitchNodeY = ! mirrored ? djdeck::layout::figmaNodepitch_slider_1::yPx
                                           : djdeck::layout::figmaNodepitch_slider_2::yPx;
        auto pitchNodeW = ! mirrored ? djdeck::layout::figmaNodepitch_slider_1::widthPx
                                           : djdeck::layout::figmaNodepitch_slider_2::widthPx;
        auto pitchNodeH = ! mirrored ? djdeck::layout::figmaNodepitch_slider_1::heightPx
                                           : djdeck::layout::figmaNodepitch_slider_2::heightPx;

        const auto pitchRelX = static_cast<int> (pitchNodeX - deckAbsX);
        const auto pitchRelY = static_cast<int> (pitchNodeY - deckAbsY);
        const auto pitchW    = static_cast<int> (juce::roundToInt (pitchNodeW));
        const auto pitchH    = static_cast<int> (juce::roundToInt (pitchNodeH));

        pitchSlider.setBounds (pitchRelX, pitchRelY, pitchW, pitchH);

        // Botao do Key Lock: o no do Figma (`keyLock1`/`keyLock2`) fica
        //imediatamente ao lado do slider de pitch, no terco superior do fader
        // — como o cadeado do Serato.
        auto keyLockNodeX = ! mirrored ? djdeck::layout::figmaNodekeyLock1::xPx
                                              : djdeck::layout::figmaNodekeyLock2::xPx;
        auto keyLockNodeY = ! mirrored ? djdeck::layout::figmaNodekeyLock1::yPx
                                              : djdeck::layout::figmaNodekeyLock2::yPx;
        auto keyLockNodeW = ! mirrored ? djdeck::layout::figmaNodekeyLock1::widthPx
                                              : djdeck::layout::figmaNodekeyLock2::widthPx;
        auto keyLockNodeH = ! mirrored ? djdeck::layout::figmaNodekeyLock1::heightPx
                                              : djdeck::layout::figmaNodekeyLock2::heightPx;

        keyLockButton.setBounds (static_cast<int> (keyLockNodeX - deckAbsX),
                                 static_cast<int> (keyLockNodeY - deckAbsY),
                                 static_cast<int> (juce::roundToInt (keyLockNodeW)),
                                 static_cast<int> (juce::roundToInt (keyLockNodeH)));

    // CUE e Play: posicoes relativas ao deck (CUE1/play1 para deck 1, cue2/play2 para deck 2)
    auto cueNodeX = ! mirrored ? djdeck::layout::figmaNodecue1::xPx
                                     : djdeck::layout::figmaNodecue2::xPx;
    auto cueNodeY = ! mirrored ? djdeck::layout::figmaNodecue1::yPx
                                     : djdeck::layout::figmaNodecue2::yPx;
    auto playNodeX = ! mirrored ? djdeck::layout::figmaNodeplay1::xPx
                                      : djdeck::layout::figmaNodeplay2::xPx;
    auto playNodeY = ! mirrored ? djdeck::layout::figmaNodeplay1::yPx
                                      : djdeck::layout::figmaNodeplay2::yPx;
    const auto buttonSize = djdeck::layout::deckCue::widthPx;

    const auto cueRelX  = static_cast<int> (cueNodeX  - deckAbsX);
    const auto cueRelY  = static_cast<int> (cueNodeY  - deckAbsY);
    const auto playRelX = static_cast<int> (playNodeX - deckAbsX);
    const auto playRelY = static_cast<int> (playNodeY - deckAbsY);

    playButton.setBounds (playRelX, playRelY, buttonSize, buttonSize);
    cueButton.setBounds  (cueRelX,  cueRelY,  buttonSize, buttonSize);

    // ---- Botao GRID: imediatamente a esquerda do MASTER (geometria pura
    // compartilhada com DeckHeaderComponent) ----
    gridEditButton.setBounds (djdeck::headerLayout::calculate (area.getWidth()).grid);

    // O editor cobre a faixa definida no JSON, imediatamente acima da mini
    // waveform — nunca a propria onda (Step 4 do brief).
    updateGridEditorBounds();
}

void DeckComponent::updateGridEditorBounds()
{
    if (gridEditor == nullptr)
        return;

    const auto deckAbsX = ! mirrored ? djdeck::layout::figmaNodedeck1::xPx
                                     : djdeck::layout::figmaNodedeck2::xPx;
    const auto deckAbsY = ! mirrored ? djdeck::layout::figmaNodedeck1::yPx
                                     : djdeck::layout::figmaNodedeck2::yPx;

    const auto edX = ! mirrored ? djdeck::layout::figmaNodegridEditor1::xPx
                                : djdeck::layout::figmaNodegridEditor2::xPx;
    const auto edY = ! mirrored ? djdeck::layout::figmaNodegridEditor1::yPx
                                : djdeck::layout::figmaNodegridEditor2::yPx;
    const auto edW = ! mirrored ? djdeck::layout::figmaNodegridEditor1::widthPx
                                : djdeck::layout::figmaNodegridEditor2::widthPx;
    const auto edH = ! mirrored ? djdeck::layout::figmaNodegridEditor1::heightPx
                                : djdeck::layout::figmaNodegridEditor2::heightPx;

    gridEditor->setBounds (static_cast<int> (edX - deckAbsX),
                           static_cast<int> (edY - deckAbsY),
                           static_cast<int> (edW),
                           static_cast<int> (edH));
}


//==============================================================================
void DeckComponent::buttonClicked (juce::Button* button)
{
    // O botao GRID tem de abrir o painel mesmo antes de carregar uma faixa:
    // o editor mostra a grade invalida e os botoes ficam inativos ate haver
    // uma grade. Os demais botoes exigem player.
    if (player == nullptr && button != &gridEditButton)
        return;

    if (button == &playButton)
    {
        if (player->isPlaying())
            player->stop();
        else
            player->start();
    }
    // --- Handler para o botao CUE (PFL / monitoramento de fone) ---
    else if (button == &cueButton)
    {
        if (player != nullptr)
            player->setCue(cueButton.getToggleState());
    }
    // Task 10: o editor abre somente no deck alvo (o botao e filho deste deck).
    else if (button == &gridEditButton)
    {
        if (gridEditor != nullptr)
        {
            gridEditor->setVisible (gridEditButton.getToggleState());

            // Causa raiz do "clico no GRID e nao aparece": o editor e um
            // addChildComponent que comeca invisivel, entao resized() nunca
            // lhe deu tamanho e setVisible() nao chama resized(). Aqui ele
            // e dimensionado explicitamente antes de aparecer.
            updateGridEditorBounds();
            gridEditor->toFront (false);

            if (gridEditor->isVisible() && activeGrid.isValid())
                gridEditor->setGrid (activeGrid);

            gridEditor->repaint();
        }
    }
}

void DeckComponent::sliderValueChanged(juce::Slider* slider)
{
    if (player == nullptr)
        return;

    if (slider == &pitchSlider)
    {
        // A5: o slider e' um TRIM relativo a base, nao a velocidade absoluta.
        //
        // A base e' 1.0 normalmente — ou a razao que um comando externo (o
        // sync) escreveu. Com o trim, um toque no slider ajusta essa base em
        // vez de a destruir; com a velocidade absoluta, um toque cancelava o
        // sync sem querer.
        player->setSpeedTrim (slider->getValue());

        // O BPM do jog e o BPM efetivo (base * (1 + trim/100)). Sem esta
        // ligacao o disco continuava a mostrar o BPM original mesmo com o
        // pitch para cima ou para baixo.
        jogWheel.setPitchPercent (slider->getValue());
        if (player->getBpm() > 0.0)
            jogWheel.setEffectiveBpm (player->getEffectiveBpm());
    }
    else if (slider == &positionSlider)
    {
        // Seek: setAudiblePosition compensa a latencia do transporte, para que
        // o audio comece EXATAMENTE onde o slider foi solto.
        const auto length = player->getLengthInSeconds();
        if (length > 0.0)
            player->setAudiblePosition (slider->getValue() * length);
    }
}

void DeckComponent::sliderDragStarted (juce::Slider* slider)
{
    if (slider == &positionSlider)
        positionSliderDragging = true;
}

void DeckComponent::sliderDragEnded (juce::Slider* slider)
{
    if (slider == &positionSlider)
        positionSliderDragging = false;
}

void DeckComponent::setPitchPercent (double percent)
{
    // O listener do slider aplica a velocidade ao player e atualiza o jog.
    pitchSlider.setValue (juce::jlimit (-16.0, 16.0, percent));
}

//==============================================================================
void DeckComponent::applyJogPitch (double percent)
{
    if (percent < -16.0 || percent > 16.0)
        return;

    // O slider e' a UNICA fonte do trim: o seu listener aplica-o ao player
    // (como multiplicador da base) e actualiza o jog.
    //
    // O jog NAO escreve a base. O caminho antigo escrevia as duas coisas — o
    // slider punha o trim E o jog punha a base = 1 + pct/100 — e o pitch era
    // aplicado DUAS vezes (base × trim): um toque de +1% no jog tocava a
    // +2,01%, e com o sync ligado destruia a razao que o sync tinha escrito
    // (o deck ficava a 125,9 em vez de 130,86, com o jog a mostrar o valor
    // antigo).
    pitchSlider.setValue (percent);
}

//==============================================================================
void DeckComponent::setKeyLockEnabled (bool enabled)
{
    // O botao e' quem notifica o dono (o callback liga/desliga o modo no
    // player). `setKeyLockEnabled(false)` no botao NAO notifica — aqui o
    // comando e' do utilizador, via o botao, e o modo tem de mudar.
    keyLockButton.setKeyLockEnabled (enabled, true);
}

//==============================================================================
// A5: o caminho do comando EXTERNO (o sync).
//
// Comanda a razao no PLAYER — nao no slider. O slider fica onde esta: e' o
// trim manual do utilizador e continua a valer por cima da razao base.
void DeckComponent::applySpeedRatio (double ratio, bool keyLock)
{
    if (player == nullptr)
        return;

    player->setSpeedMode (keyLock ? DeckPlayer::SpeedMode::keyLock
                                  : DeckPlayer::SpeedMode::vinyl);
    player->setSpeed (ratio);

    // O comando veio de fora: o botao passa a MOSTRAR o estado, sem
    // propagar de volta (o botao nao mudou — quem mudou foi o modo).
    keyLockButton.setKeyLockEnabled (keyLock, false);

    // O jog le o BPM efectivo do player: um comando externo pode ter pedido
    // uma razao fora da faixa do slider, e o calculo a partir do valor do
    // slider mentiria.
    jogWheel.setEffectiveBpm (player->getEffectiveBpm());
}

//==============================================================================
bool DeckComponent::isInterestedInFileDrag (const juce::StringArray& files)
{
    return files.size() == 1;
}

void DeckComponent::filesDropped (const juce::StringArray& files, int, int)
{
    if (files.size() != 1)
        return;

    const juce::File file { files[0] };

    // O coordenador (MainComponent) tem a biblioteca: ele resolve o trackId,
    // le a grade ativa e os picos e chama loadFile() com tudo isso. Sem esse
    // callback o drop externo carregava BPM/TagLib mas NENHUMA barra de beat.
    if (onExternalFileDrop != nullptr)
    {
        onExternalFileDrop (id, file);
        return;
    }

    loadFileURL (juce::URL { file }, 0.0, juce::String(), juce::String(), juce::String());
}

//==============================================================================
// Drag-and-drop interno: arrastar uma faixa da playlist para este deck.
//
// O payload e um PlaylistDragPayload (ReferenceCountedObject) e nao uma String
// crua. Isso e essencial: uma String seria ambigua com o drop de texto/arquivo
// vindo de fora do app. O drop de arquivos do sistema operacional continua
// passando por filesDropped(), num caminho separado.

bool DeckComponent::isInterestedInDragSource (const juce::DragAndDropTarget::SourceDetails& details)
{
    return PlaylistDragPayload::isPayload (details.description);
}

void DeckComponent::itemDragEnter (const juce::DragAndDropTarget::SourceDetails& details)
{
    if (isInterestedInDragSource (details))
    {
        dragOverActive = true;
        repaint();
    }
}

void DeckComponent::itemDragExit (const juce::DragAndDropTarget::SourceDetails&)
{
    dragOverActive = false;
    repaint();
}

void DeckComponent::itemDropped (const juce::DragAndDropTarget::SourceDetails& details)
{
    dragOverActive = false;
    repaint();

    if (auto* payload = PlaylistDragPayload::getFrom (details.description))
    {
        if (payload->file.existsAsFile())
        {
            // CORRECAO: o payload CARREGA a grade ativa e o trackId, mas a
            // versao anterior chamava loadFileURL so com 5 argumentos e
            // descartava ambos. Resultado: big + mini waveform sem nenhuma
            // barra de beat, mesmo com a analise concluida no banco.
            loadFileURL (juce::URL { payload->file }, payload->bpm,
                         payload->title, payload->artist, payload->key,
                         payload->grid);

            if (payload->trackId > 0)
            {
                currentTrackId = payload->trackId;

                // Os picos persistidos ficam no MainComponent (dono do banco).
                // A big waveform ja foi avisada via onTrackLoaded; trocamos
                // a decodificacao pelo blob persistido assim que disponivel.
                if (onTrackIdResolved != nullptr)
                    onTrackIdResolved (id, payload->trackId);
            }

            // Task 11: codigo detectado tem prioridade sobre a conversao da key
            // classica feita dentro de loadFileURL.
            setDetectedCamelot (payload->keyCamelot);
        }
        // Notificar a big waveform para que ela exiba o track.
        // O drag and drop ignora o caminho do double-click, mas a big
        // waveform e notificada via onTrackLoaded definido pelo MainComponent.
    }
}

//==============================================================================
void DeckComponent::setDetectedCamelot (const juce::String& code)
{
    header.setCamelotCode (code);
}

//==============================================================================
// Task 9b: aplica a posicao AUDIVEL a TODOS os indicadores deste deck.
//
// Chamado pelo timer unico do MainComponent, que ja leu a posicao audivel
// do player. Receber o valor JA LIDO (em vez de o deck consultar o player
// por conta propria) e o que garante que mini waveform, jog e header
// representem EXATAMENTE o mesmo instante que a big waveform — e o que
// elimina o desvio de fase entre dois timers de GUI.
//
// `audibleRelative` e a posicao RELATIVA (0.0 a 1.0) correspondente.
void DeckComponent::applyPlayheadPosition (double audibleSeconds, double audibleRelative)
{
    if (player == nullptr)
        return;

    waveformDisplay.setPositionRelative (audibleRelative);

    // O jog recebe o tempo AUDIVEL em segundos para girar em funcao das
    // batidas (uma volta por compasso), nao uma volta por faixa inteira.
    jogWheel.setPlayhead (audibleRelative, audibleSeconds);

    // Enquanto o usuario arrasta, quem manda e ele — nao o timer de 30 fps.
    if (! positionSliderDragging)
        positionSlider.setValue (audibleRelative, juce::dontSendNotification);

    // O header mostra o tempo DECORRIDO (em segundos de arquivo), nao o
    // read head do transporte: o numero no cabecalho tem de concordar com
    // a onda desenhada.
    const auto length = player->getLengthInSeconds();

    // Decorrido, contagem regressiva e duracao total.
    header.setTimes (audibleSeconds, length > 0.0 ? length - audibleSeconds : 0.0, length);
}

//==============================================================================
void DeckComponent::loadFile (juce::URL audioURL, double bpm)
{
    // Define o BPM no player ANTES de carregar: assim o header e o jog wheel
    // ja recebem o valor correto na primeira pintura. (O BPM vem do banco ou
    // da tag — o deck NAO inicia deteccao propria, ver o comentario da Task 9
    // em loadFileURL.)
    if (player != nullptr)
        player->setBpm (bpm);
    jogWheel.setBpm (bpm);
    header.setBpm (bpm);

    loadFileURL (audioURL, bpm, juce::String(), juce::String(), juce::String(), BeatGrid());
}

void DeckComponent::loadFile (juce::URL audioURL, double bpm,
                              const juce::String& title, const juce::String& artist,
                              const juce::String& key)
{
    if (player != nullptr)
        player->setBpm (bpm);
    jogWheel.setBpm (bpm);
    header.setBpm (bpm);

    loadFileURL (audioURL, bpm, title, artist, key, BeatGrid());
}

//==============================================================================
void DeckComponent::loadFile (juce::URL audioURL, double bpm,
                              const juce::String& title, const juce::String& artist,
                              const juce::String& key, const BeatGrid& grid)
{
    if (player != nullptr)
        player->setBpm (bpm);
    jogWheel.setBpm (bpm);
    header.setBpm (bpm);

    loadFileURL (audioURL, bpm, title, artist, key, grid);
}

//==============================================================================
// Task 9, Step 4: sobrecarga com os picos persistidos.
void DeckComponent::loadFile (juce::URL audioURL, double bpm,
                              const juce::String& title, const juce::String& artist,
                              const juce::String& key, const BeatGrid& grid,
                              const juce::MemoryBlock& peaks)
{
    if (player != nullptr)
        player->setBpm (bpm);
    jogWheel.setBpm (bpm);
    header.setBpm (bpm);

    loadFileURL (audioURL, bpm, title, artist, key, grid, peaks);
}

void DeckComponent::loadFileURL (juce::URL audioURL, double bpm,
                              const juce::String& title, const juce::String& artist,
                              const juce::String& key, const BeatGrid& grid,
                              const juce::MemoryBlock& peaks)
{
    if (player == nullptr)
        return;

    // Sempre reseta o pitch ao carregar uma faixa nova: o usuario espera
    // tocar a proxima faixa na velocidade original (1.0x / 0%).
    pitchSlider.setValue (0.0);
    jogWheel.setPitchPercent (0.0);
    player->setSpeed (1.0);

    // Task 10: troca de faixa invalida o editor (a grade antiga nao se aplica
    // a nova faixa). O id real e preenchido pelo MainComponent via callback
    // de track-loaded; aqui so limpamos o estado antigo.
    currentTrackId = -1;
    if (gridEditor != nullptr)
    {
        gridEditor->setVisible (false);
        gridEditor->setGrid (BeatGrid{});
    }
    gridEditButton.setToggleState (false, juce::dontSendNotification);

    // Se o caller forneceu um BPM (duplo-clique na biblioteca, ou drag-and-drop
        // com payload preenchido), garante que o player ja saiba o valor antes
        // de carregar o audio.
        if (bpm > 0.0)
            player->setBpm (bpm);

        player->loadURL (audioURL);

    // Task 9, Step 4: quando o blob de picos PERSISTIDOS existe, a mini
    // waveform e carregada a partir dele (loadFrom) em vez de decodificar o
    // arquivo inteiro em background thread. Sem blob, cai no loadURL.
    //
    // NOTA: o audio continua a ser decodificado pelo DeckPlayer — e
    // inevitavel, o audio precisa de ser lido para tocar. O que se evita e a
    // SEGUNDA decodificacao, so para extrair os picos da waveform.
    if (peaks.getSize() > 0)
        waveformDisplay.loadPeaks (peaks);
    else
        waveformDisplay.loadURL (audioURL);

    // Task 9, Step 3: a grade ativa vem do banco e e desenhada pela mini
    // waveform. Uma grade invalida (vazia) simplesmente nao desenha nada.
    applyBeatGrid (grid);

    // Notifica quem coordena o layout (o MainComponent) para que a big
    // waveform do topo carregue a mesma faixa. Dispara em TODOS os caminhos
    // de carga, porque loadFileURL e o ponto de convergencia.
    //
    // Task 9: passa tambem a grade e o blob de picos persistidos, para que a
    // big waveform possa usar loadPeaks() em vez de decodificar o arquivo.
    //
    // O blob e o de nivel 1024 (o unico persistido pela analise). A big
    // waveform usa-o como fallback quando nao existe nivel 2048.
    if (onTrackLoaded != nullptr)
        onTrackLoaded (id, audioURL, grid, peaks);

    // Se nenhum BPM foi fornecido (drag-and-drop de arquivo do sistema,
    // ou payload sem metadados), tenta ler do TagLib antes de recorrer
    // à detecção por análise de áudio.
    auto localTitle = title;
    auto localArtist = artist;
    auto localKey = key;
    if (player->getBpm() <= 0.0 || localTitle.isEmpty() || localArtist.isEmpty() || localKey.isEmpty())
    {
        TagLibReader tagReader;
        auto metadata = tagReader.readMetadata (audioURL.getLocalFile());
        if (metadata.isValid)
        {
            if (player->getBpm() <= 0.0 && metadata.bpm > 0.0)
                player->setBpm (metadata.bpm);
            if (localTitle.isEmpty())
                localTitle = metadata.title;
            if (localArtist.isEmpty())
                localArtist = metadata.artist;
            if (localKey.isEmpty())
                localKey = metadata.key;
        }
    }

    // Task 9, Step 2: o deck NAO deteta BPM ao carregar.
    //
    // O BPM vem do banco (persistido pela analise offline) ou da tag do
    // ficheiro. A analise heavy so corre quando o utilizador escolhe
    // "Verificar / Verificar novamente" no menu de contexto da playlist.
    // Uma faixa sem BPM conhecido fica a "--.--" ate essa analise.

    // Usa os metadados reais do TagLib quando disponiveis; caso contrario, o nome do arquivo.
    header.setTrackTitle (localTitle.isNotEmpty() ? localTitle : juce::File (audioURL.getLocalFile()).getFileNameWithoutExtension());
    header.setTrackArtist (localArtist);
    header.setKey (localKey);
    header.setRawKey (localKey);
    header.setBpm (player->getBpm());
    // O jog e atualizado AQUI tambem: a sobrecarga publica loadFile() ja
    // recebeu o BPM, mas o fallback do TagLib acima pode t-lo descoberto
    // depois (drag de arquivo sem payload) e o jog ficaria em "--.--"
    // enquanto o header mostrava o valor correto.
    jogWheel.setBpm (player->getBpm());

    // Task 9b: o header e atualizado imediatamente com a posicao AUDIVEL
    // (a faixa acabou de carregar, entao a posicao e ~0). O timer unico do
    // MainComponent atualizara daqui em diante.
    applyPlayheadPosition (player->getAudiblePositionInSeconds(),
                           player->getAudiblePositionRelative());
}

//==============================================================================
// Task 9, Step 3: aplica a grade ativa a mini waveform e ao Beat Jump.
//
// Uma grade invalida (vazia) simplesmente NAO desenha grade: os marcadores
// ficam vazios e a mini waveform volta ao desenho sem grade.
//
// A GRADE NAO ESCREVE O BPM EXIBIDO. O que o jog e o cabecalho mostram e o
// BPM persistido da faixa — o mesmo numero que a coluna BPM da tabela
// mostra (analysis_results.bpm, priorizado sobre a tag pelo LEFT JOIN de
// `loadTracks`), escalado pelo pitch enquanto o utilizador o mexe. O valor
// dentro do blob da grade (`grid.bpm`) e o BPM da GRADE, e nas faixas cuja
// activa e' uma grade editada a mao ele diverge do analisador — MEDIDO na
// biblioteca real, 7 das 17 faixas divergem (145,20 vs 139,98 em
// "Charlie's Angels"; 130,86 vs 131,95 em "Out Of Control": eram
// exactamente os numeros do relato do utilizador).
//
// Sobrescrever a exibicao com `grid.bpm` punha o jog a mostrar um numero que
// nao existia em nenhuma coluna do banco, e o pitch passava a escalar esse
// numero (145,20 x 1,10 = 159,72). Agora o caminho de carga publica o BPM
// persistido no jog e no cabecalho, e a grade fica com o que e' dela: os
// MARCADORES, de que o beat jump e a fase do sync se servem. Os dois
// consumidores ficam separados por desenho — `activeGrid` (marcadores) la';
// `player->getBpm()` (exibicao) ca.
void DeckComponent::applyBeatGrid (const BeatGrid& grid)
{
    activeGrid = grid;

    // A mini waveform desenha a grade a partir dos timestamps (dynamic) ou
        // do BPM/ancora (linear) — o proprio componente decide.
        waveformDisplay.setBeatGrid (grid.toMarkers());

    repaint();
}

//==============================================================================
// Task 9, Step 5: aplica o BPM recem-detetado ao cabecalho e ao jog wheel.
//
// NAO toca no transporte: a faixa continua a tocar de onde estava.
void DeckComponent::applyLateBpm (double bpm)
{
    if (player != nullptr)
        player->setBpm (bpm);

    header.setBpm (bpm);
    jogWheel.setBpm (bpm);
}

//==============================================================================
// Task 9, Step 5: aplica a grade recem-analisada a mini waveform e ao Beat
// Jump. O audio NAO e recarregado.
void DeckComponent::applyLateGrid (const BeatGrid& grid)
{
    applyBeatGrid (grid);
}

//==============================================================================
void DeckComponent::snapActiveGridToEnvelope (const float* envelope,
                                              int numEnvelopeSamples,
                                              double secondsPerEnvelopeSample,
                                              bool alignToPeak)
{
    if (! activeGrid.isValid() || envelope == nullptr || numEnvelopeSamples <= 0
        || secondsPerEnvelopeSample <= 0.0)
        return;

    auto candidate = activeGrid;
    snapGridToEnvelope (candidate, envelope, numEnvelopeSamples,
                        secondsPerEnvelopeSample, alignToPeak);

    // A mediana das diferencas pode nao mexer nada (a grade ja estava
    // alinhada): nesse caso nao ha revisao para publicar.
    if (candidate.beatTimesMs == activeGrid.beatTimesMs)
        return;

    activeGrid = candidate;
    applyBeatGrid (activeGrid);

    if (onGridEdited != nullptr && currentTrackId >= 0)
        onGridEdited (id, currentTrackId, activeGrid);
}

//==============================================================================
// Task 9, Step 4: carrega os picos JA PERSISTIDOS no banco.
//
// `blob` e o conteudo de AudioThumbnail::saveTo() ("jatm") lido de
// waveform_levels. Se estiver vazio ou invalido, o deck mantem a waveform
// decodificada pelo loadURL (caminho de fallback) — nao e um erro fatal.
void DeckComponent::loadPersistedPeaks (const juce::MemoryBlock& blob)
{
    if (blob.getSize() <= 0)
    {
        return;
    }

    waveformDisplay.loadPeaks (blob);
}

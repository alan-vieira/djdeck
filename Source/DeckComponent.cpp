#include "DeckComponent.h"
#include "DeckLayout.h"
#include "DeckHeaderLayout.h"
#include "DeckTransportLayout.h"
#include "LayoutConfig.hpp"
#include "MockColors.h"
#include "LayoutConfigCompact.hpp"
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

    // ---- Botao do Quantize (Q) ao lado do slider de pitch ----
    // O botao alterna o estado do quantize; ligado = Q em pitchBlue,
    // desligado = Q cinzento (apagado). Sem listener separado: o
    // DeckComponent ja e Button::Listener e trata o clique em buttonClicked().
    quantizeButton.setClickingTogglesState (true);
    quantizeButton.setTooltip (juce::String::fromUTF8 (u8"Quantize (Q)"));
    quantizeButton.addListener (this);
    quantizeButton.setColour (juce::TextButton::buttonColourId, juce::Colours::transparentBlack);
    quantizeButton.setColour (juce::TextButton::textColourOnId, mock::pitchBlue);
    quantizeButton.setColour (juce::TextButton::textColourOffId, mock::textGray);
    addAndMakeVisible (quantizeButton);

    // Mock 08/10: CUE/PLAY com borda colorida e pitch com rail fino; o look
    // default do JUCE (thumbs grandes cinzentos) sairia fora do sandbox.
    cueButton.setLookAndFeel (&cueLaf);
    cueButton.setColour (juce::TextButton::buttonColourId, mock::cueBackground);
    cueButton.setColour (juce::TextButton::textColourOffId, juce::Colours::white);
    playButton.setLookAndFeel (&playLaf);
    playButton.setColour (juce::TextButton::buttonColourId, mock::playBackground);
    playButton.setColour (juce::TextButton::textColourOffId, juce::Colours::white);
    playButton.setButtonText ("PLAY");
    pitchSlider.setLookAndFeel (&pitchLaf);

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
    mock::styleMockButton (gridEditButton);
    addAndMakeVisible (gridEditButton);

    // Clique na mini waveform define o downbeat no beat mais proximo
    // (Step 3 do brief). O componente so report o tempo; a decisao e do
    // editor. (Ctrl/Cmd+clique: ver MiniWaveformComponent::mouseDown.)
    waveformDisplay.onDownbeatClicked = [safeThis] (double seconds)
    {
        if (safeThis == nullptr || safeThis->gridEditor == nullptr)
            return;
        safeThis->gridEditor->setDownbeatAt (seconds);
    };

    // Seek pela mini waveform (layout desktop: a seek bar foi removida;
    // decisao 2 do plano de migracao). Clique/arraste na onda faz seek;
    // o mesmo caminho do slider antigo (setAudiblePosition compensa a
    // latencia do transporte).
    waveformDisplay.onSeekPosition = [safeThis] (double relativePos)
    {
        if (safeThis == nullptr || safeThis->player == nullptr)
            return;
        const auto length = safeThis->player->getLengthInSeconds();
        if (length > 0.0)
            safeThis->player->setAudiblePosition (relativePos * length);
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
void DeckComponent::setLayoutScale (float newScale)
{
    layoutScale = juce::jlimit (0.1f, 4.0f, newScale);
    resized();
}

void DeckComponent::setCompactMode (bool compact)
{
    compactMode = compact;
    resized();
}

void DeckComponent::resized()
{
    if (compactMode)
    {
        resizedCompact();
        return;
    }

    auto area = getLocalBounds().reduced (2);

    // Posicao canonica do deck no canvas do Figma (para o cabecalho posicionar textos)
    auto deckAbsX = ! mirrored ? djdeck::layout::figmaNodedeck1::xPx
                                     : djdeck::layout::figmaNodedeck2::xPx;
    auto deckAbsY = ! mirrored ? djdeck::layout::figmaNodedeck1::yPx
                                     : djdeck::layout::figmaNodedeck2::yPx;

    header.setDeckPosition (static_cast<int> (deckAbsX), static_cast<int> (deckAbsY));

    // ========================================================================
    // Interior do deck — layout desktop (673x274, HANDOFF sec. 5.3):
    //   Display:          40px   (topo, largura toda)
    //   Mini Waveform:    34px   (abaixo display, largura toda)
    //   DeckControl:      200px  (o resto; seek bar removido — o seek e'
    //                             pela mini waveform, que ja tem mouseDown)
    //   Jog Wheel:        137x137px (quadrado)
    //   Pads (Hot Cue):   4x2, cada pad 87x44px, espacamento 4px
    //   Pitch Slider:     30x165px
    //   Key Lock:         30x30px
    //   Quantize (Q):     30x14px
    // ========================================================================

    // ---- Display: topo, largura toda (40px) ----
    header.setBounds (area.removeFromTop (40));

    // ---- Mini Waveform: abaixo do display, largura toda (34px) ----
    waveformDisplay.setBounds (area.removeFromTop (34));

    // ---- Seek bar removido no layout desktop (o seek e' pela mini
    // waveform, que ja tem mouseDown). O slider fica sem geometria neste
    // modo; o compacto mantem o slider proprio. ----
    positionSlider.setBounds (0, 0, 0, 0);

    // ---- Area de Controles: DeckControl (mock 08 / sandbox LayoutPanels.h) ----
    //   Zona de pads (412) | zona do deck (261), na razao 673:412.
    //   O deck2 TROCA as zonas (jog à esquerda, pads à direita); o interior
    //   de cada zona é IGUAL ao do deck1 - sem espelho:
    //     [CUE/PLAY empilhados] [jog] [pitch], centrados na zona; a base do
    //     PLAY alinha com a base do jog.
    //   Key lock: 16px discreto junto ao pitch; Q do quantize abaixo dele.
    const auto ctrlX = area.getX();
    const auto ctrlY = area.getY();
    const auto ctrlW = area.getWidth();
    const auto ctrlH = area.getHeight();

    const auto zoneW    = juce::jmax (0, juce::roundToInt (ctrlW * 261.0f / 673.0f));
    const auto padZoneW = ctrlW - zoneW;
    const auto zoneX    = mirrored ? ctrlX : ctrlX + padZoneW;
    const auto padZoneX = mirrored ? zoneX + zoneW : ctrlX;

    // Zona de pads: o componente HOT CUE desenha a grelha 4x2 dentro dela.
    hotCuePads.setBounds (padZoneX, ctrlY, padZoneW, ctrlH);

    // Sandbox DeckZoneComponent (mock 08 v0.7, px reais): transport ~38
    // (37.5), jog fora 161, coluna de pitch ~28 (27.5), gap ~9 (8.75). O key
    // lock vive DENTRO da coluna de pitch (em baixo), como o cadeado
    // desenhado do mockup - nao alarga o cluster.
    auto jogSz   = juce::jmin (161, juce::jmax (40, ctrlH - 8));
    auto btnSz   = juce::jmin (38, juce::jmax (16, ctrlH / 3));
    auto pitchWz = 28;
    const auto klSize = 16;
    const auto zGap   = 9;
    auto clusterW = btnSz + zGap + jogSz + zGap + pitchWz;
    if (clusterW > zoneW)
    {
        // Zona estreita: encolhe proporcionalmente para caber.
        const float f = static_cast<float> (zoneW) / static_cast<float> (clusterW);
        jogSz   = juce::jmax (40, juce::roundToInt (jogSz * f));
        btnSz   = juce::jmax (16, juce::roundToInt (btnSz * f));
        pitchWz = juce::jmax (16, juce::roundToInt (pitchWz * f));
        clusterW = btnSz + zGap + jogSz + zGap + pitchWz;
    }
    const auto startX  = zoneX + juce::jmax (0, (zoneW - clusterW) / 2);
    const auto centerY = ctrlY + ctrlH / 2;

    const auto jogX   = startX + btnSz + zGap;
    const auto jogY   = centerY - jogSz / 2;
    const auto pitchX = jogX + jogSz + zGap;
    // CUE cima, PLAY abaixo; base do PLAY alinhada com a base do jog.
    const auto playY = jogY + jogSz - btnSz;
    const auto cueY  = juce::jmax (ctrlY, playY - btnSz - 6);

    // Coluna de pitch: Q no topo, rail no meio, cadeado em baixo (sandbox
    // DeckZoneComponent). O slider ocupa so o rail, por isso o key lock
    // (em baixo) nunca intersecta o pitch.
    const int klX = pitchX + (pitchWz - klSize) / 2;
    const auto klY = ctrlY + ctrlH - klSize - 4;
    const auto railTop = ctrlY + 21;
    const auto railBottom = klY - 6;
    const auto pitchY = railTop;
    const auto pitchHz = juce::jmax (10, railBottom - railTop);

    jogWheel.setBounds (jogX, jogY, jogSz, jogSz);
    pitchSlider.setBounds (pitchX, pitchY, pitchWz, pitchHz);
    cueButton.setBounds  (startX, cueY, btnSz, btnSz);
    playButton.setBounds (startX, playY, btnSz, btnSz);
    keyLockButton.setBounds (klX, klY, klSize, klSize);

    // --- Quantize (Q): no topo da coluna de pitch ---
    quantizeButton.setBounds (pitchX + (pitchWz - 30) / 2, ctrlY + 2, 30, 14);

    beatJump.setBounds (0, 0, 0, 0);

    // Botao GRID na coluna de botoes do display (mock 07): row de baixo,
    // meia esquerda. Coordenadas locais do deck (header ocupa (0,0,w,40));
    // btnArea = coluna de 96 reduzida (6,2): row y=21, halfW=42.
    {
        const auto hb = header.getBounds();
        gridEditButton.setBounds (hb.getX() + hb.getWidth() - 96 + 6,
                                  hb.getY() + 21, 42, 17);
    }
}
void DeckComponent::updateGridEditorBounds()
{
    if (gridEditor == nullptr)
        return;

    // Layout desktop: o editor cobre a Area de Controles do deck (abaixo do
    // display 40 + mini 34). As coordenadas figma absolutas do layout velho
    // posicionavam o painel (e o botao X de fechar) fora do deck novo.
    gridEditor->setBounds (0, 74, getWidth(),
                           juce::jmax (0, getHeight() - 74));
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
    // --- Handler para o botao Quantize (Q): alterna ligado/desligado ---
    else if (button == &quantizeButton)
    {
        quantizeEnabled = quantizeButton.getToggleState();
        // Sem acao de audio ainda: o quantize e um estado de UI que os
        // modulos de snap (beat jump / hot cue) leem via isQuantizeEnabled().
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
void DeckComponent::setQuantizeEnabled (bool enabled)
{
    quantizeEnabled = enabled;
    quantizeButton.setToggleState (enabled, juce::dontSendNotification);
    quantizeButton.repaint();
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

//==============================================================================
// Modo compacto: geometria direta do Figma "rekordbox - mini auto layout"
// (namespace djdeck::layout::compact, fonte: Source/layout.compact.json).
//
// Os nos do compacto estao em coordenadas absolutas do Frame 1. Como este
// componente e filho do MainComponent, basta subtrair a origem do deck
// (x=17/652, y=675/671 do Frame 1) para obter coordenadas locais.
//
// Deck 1 (nao espelhado): origem (17, 675)
// Deck 2 (espelhado):     origem (652, 671)
void DeckComponent::resizedCompact()
{
    const auto w = getWidth();
    const auto h = getHeight();

    if (! mirrored)
    {
        // ---- Deck 1 ----
        // Header: faixa superior com numero, titulo, artista
        header.setBounds (0, 0, w, 40);

        // Miniwaveform: figmaNode1_580 (relativo ao Frame 1: 117, 819, 506, 46)
        // Relativo ao deck: (117-17, 819-675) = (100, 144)
        waveformDisplay.setBounds (100, 144, 506, 46);

        // Slider de posicao: linhas Rectangle 65/66 (1_212, 1_213)
        // Relativo ao deck: y = 851-675 = 176
        positionSlider.setBounds (97, 176, 507, 4);

        // Pitch slider vertical no lado direito
        pitchSlider.setBounds (w - 24, 150, 16, 100);

        // Botoes CUE/Play aproximados (nao temos nos exatos no compacto)
        cueButton.setBounds (10, 120, 36, 20);
        playButton.setBounds (52, 120, 36, 20);

        // Componentes que nao existem no compacto -> ocultar
        jogWheel.setBounds (0, 0, 0, 0);
        keyLockButton.setBounds (0, 0, 0, 0);
        quantizeButton.setBounds (0, 0, 0, 0);
        beatJump.setBounds (0, 0, 0, 0);
        hotCuePads.setBounds (0, 0, 0, 0);
    }
    else
    {
        // ---- Deck 2 ----
        header.setBounds (0, 0, w, 40);

        // Miniwaveform: figmaNode1_749 (relativo ao Frame 1: 751, 815.94, 506, 45.06)
        // Relativo ao deck: (751-652, 815.94-671) = (99, 144.94)
        waveformDisplay.setBounds (99, 145, 506, 45);

        positionSlider.setBounds (97, 176, 507, 4);
        pitchSlider.setBounds (w - 24, 150, 16, 100);

        cueButton.setBounds (w - 52, 120, 36, 20);
        playButton.setBounds (w - 94, 120, 36, 20);

        jogWheel.setBounds (0, 0, 0, 0);
        keyLockButton.setBounds (0, 0, 0, 0);
        quantizeButton.setBounds (0, 0, 0, 0);
        beatJump.setBounds (0, 0, 0, 0);
        hotCuePads.setBounds (0, 0, 0, 0);
    }
}

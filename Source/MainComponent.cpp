#include "MainComponent.h"
#include "MockColors.h"
#include "ResponsiveLayout.h"
#include "SettingsDialog.h"
#include "LayoutConfig.hpp"
#include "LayoutConfigCompact.hpp"
#include "LibraryOpenReport.h"
#include "WaveformEnvelope.h"

#include <cmath>   // std::abs: a banda morta do desalinhamento de fase

//==============================================================================
MainComponent::MainComponent (bool initialiseAudio)
    : deviceScanner (deviceManager)   // usa o AudioDeviceManager herdado de AudioAppComponent
{
    formatManager.registerBasicFormats();

    // Cria os componentes filhos ANTES de setAudioChannels(), porque o callback de
    // áudio (prepareToPlay) pode ser disparado durante a inicialização do device.
    deckPlayer1 = std::make_unique<DeckPlayer>(formatManager);
    deckPlayer2 = std::make_unique<DeckPlayer>(formatManager);

    // Deck 1: Beat Jump à esquerda, jog wheel à direita (não espelhado).
    // Deck 2: Hot Cue à direita, jog wheel à esquerda (espelhado).
    //
    // Cada deck usa o cache da sua resolucao: o AudioThumbnailCache e
    // indexado pelo hash do ARQUIVO, nao pela resolucao. Compartilhar o
    // cache entre Mini (1024) e Big (2048) do mesmo arquivo faria os dois
    // lerem dados de resolucao errada do mesmo slot.
    deck1 = std::make_unique<DeckComponent>(1, false, true,
                                             deckPlayer1.get(),
                                             formatManager,
                                             miniThumbnailCache);

    deck2 = std::make_unique<DeckComponent>(2, true, true,
                                             deckPlayer2.get(),
                                             formatManager,
                                             miniThumbnailCache);

    // Modo compacto: repassa para o interior dos decks
    deck1->setCompactMode (compactMode);
    deck2->setCompactMode (compactMode);

    // Seções do layout raiz.
    bigWaveforms = std::make_unique<BigWaveformsComponent>(formatManager, bigThumbnailCache);
    mixer = std::make_unique<MixerComponent>(deckPlayer1.get(), deckPlayer2.get());

    // Biblioteca de faixas (Task 8).
    //
    // A conexao GUI do banco e aberta aqui e repassada por referencia ao
    // PlaylistComponent. O AnalysisService abre uma conexao SEPARADA para o
    // mesmo ficheiro: e ela que corre na worker.
    const auto databaseFile = LibraryStore::getDatabaseFile();

    // M4: a falha de abertura nao pode ficar so no log — o app seguiria com a
    // biblioteca vazia e sem persistencia, sem o utilizador saber. A regra do
    // que dizer vive em LibraryOpenReport (testada sem GUI) e o aviso e
    // publicado na fila de mensagens: chamar AlertWindow diretamente no
    // construtor correria antes de a janela existir.
    const auto openReport = LibraryOpenReport { libraryDb.open (databaseFile),
                                                libraryDb.getLastError() };

    if (openReport.shouldWarnUser())
    {
        juce::Logger::writeToLog ("[djdeck] nao foi possivel abrir o banco da biblioteca: "
                                  + libraryDb.getLastError());

        const auto title = openReport.warningTitle();
        const auto message = openReport.warningMessage();
        juce::MessageManager::callAsync ([title, message]
        {
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon,
                                                    title, message);
        });
    }

    analysisService = std::make_unique<AnalysisService> (databaseFile);

    library = std::make_unique<LibraryComponent> (formatManager, libraryDb, *analysisService);

    // Sincroniza a big waveform do topo com o deck que carregou a faixa.
    // Passa por um callback e nao por cast para o pai: o DeckComponent nao
    // conhece o MainComponent (evita include circular).
    //
    // Task 9: a assinatura tem de coincidir exactamente com o
    // DeckComponent::onTrackLoaded — `const BeatGrid&` (a grade CANONICA em
    // ms), nao `juce::Array<BeatMarker>` (os marcadores ja convertidos).
    // Uma divergencia aqui impede o std::function de aceitar o lambda.
    auto syncBigWaveform = [this] (int deckId, const juce::URL& url,
                                    const BeatGrid& grid, const juce::MemoryBlock& peaks)
    {
        if (bigWaveforms != nullptr)
            bigWaveforms->loadTrack (deckId, url, grid, peaks);
    };

    deck1->onTrackLoaded = syncBigWaveform;
    deck2->onTrackLoaded = syncBigWaveform;

    // Task 10: edicao de grade. O deck so reporta; o MainComponent e o dono
    // da conexao SQLite, por isso e aqui que a revisao e persistida e
    // publicada na big waveform. A ordem e: persistir -> publicar (R3).
    auto persistAndPublishGrid = [this] (int deckId, juce::int64 trackId,
                                         const BeatGrid& grid)
    {
        if (trackId < 0 || ! grid.isValid())
            return;

        if (! libraryDb.saveActiveBeatGrid (trackId, grid))
            return;   // falha de persistencia: nao publica (UI fica no estado anterior)

        if (bigWaveforms != nullptr)
            bigWaveforms->applyBeatGrid (deckId, grid);
    };
    deck1->onGridEdited = persistAndPublishGrid;
    deck2->onGridEdited = persistAndPublishGrid;

    // Duplo-clique numa faixa da lista carrega no Deck 1.
    //
    // NOTA: a big waveform e notificada pelo callback onTrackLoaded do deck,
    // nao aqui — assim o duplo-clique e o arrastar-soltar seguem o MESMO
    // caminho e nao ha risco de a big waveform ficar dessincronizada.
    library->getTrackList().onSongSelected = [this] (const juce::URL& url, double bpm,
                                                     const juce::String& title,
                                                     const juce::String& artist,
                                                     const juce::String& key,
                                                     int targetDeckId,
                                                     juce::int64 trackId,
                                                     const BeatGrid& grid,
                                                     const juce::String& keyCamelot)
    {
        // Task 9: a grade chega do PlaylistComponent (que le o banco). Os
        // PICOS sao lidos aqui, porque a big waveform precisa do nivel 2048
        // e o deck da mini waveform precisa do nivel 1024.
        juce::MemoryBlock peaks;
        (void) loadPersistedPeaks (trackId, peaks);

        const auto deckIndex = (targetDeckId == 2) ? 1 : 0;
        deckTrackIds[deckIndex] = trackId;

        // Task 10: o deck precisa do id da faixa para persistir edicoes.
        if (auto* deck = (targetDeckId == 2) ? deck2.get() : deck1.get())
            deck->setCurrentTrackId (trackId);

        // Task 9, Step 4: o deck recebe a grade CANONICA e o blob de picos,
        // para que a mini waveform NAO decodifique o arquivo de novo.
        // Task 11: aplicar DEPOIS do loadFile — este ultimo ja converteu a key
        // classica; o codigo detectado e a fonte mais fiel e sobrepoe essa
        // conversao. Vazio = manter a conversao classica como fallback.
        auto* target = (targetDeckId == 2) ? deck2.get() : deck1.get();

        if (targetDeckId == 1 && deck1 != nullptr)
            deck1->loadFile (url, bpm, title, artist, key, grid, peaks);
        else if (targetDeckId == 2 && deck2 != nullptr)
            deck2->loadFile (url, bpm, title, artist, key, grid, peaks);

        if (target != nullptr)
            target->setDetectedCamelot (keyCamelot);
    };

    // Drop de arquivo do Explorer: resolve no PlaylistComponent para que o
    // carregamento use o MESMO caminho do duplo-clique (metadata, trackId,
    // grade ativa e picos persistidos). Sem isso a big waveform e a mini
    // ficavam sem barras de beat.
    if (deck1 != nullptr)
        deck1->onExternalFileDrop = [this] (int deckId, const juce::File& file)
        {
            library->getTrackList().loadSongByFile (file, deckId);
        };
    if (deck2 != nullptr)
        deck2->onExternalFileDrop = [this] (int deckId, const juce::File& file)
        {
            library->getTrackList().loadSongByFile (file, deckId);
        };

    // Drop interno playlist -> deck: o payload ja trouxe a grade; aqui so
    // completamos o trackId e os picos persistidos que ficam no banco.
    auto resolveDroppedTrack = [this] (int deckId, juce::int64 trackId)
    {
        const auto deckIndex = (deckId == 2) ? 1 : 0;
        if (deckIndex >= 0 && deckIndex < 2)
            deckTrackIds[deckIndex] = trackId;

        juce::MemoryBlock peaks;
        if (loadPersistedPeaks (trackId, peaks) && bigWaveforms != nullptr)
            bigWaveforms->applyPersistedPeaks (deckId, peaks);
    };

    if (deck1 != nullptr)
        deck1->onTrackIdResolved = resolveDroppedTrack;
    if (deck2 != nullptr)
        deck2->onTrackIdResolved = resolveDroppedTrack;

    // SYNC: este deck passa a seguir o outro (B2).
        //
        // O caminho antigo era um one-shot pelo slider de pitch
        // (`setPitchPercent`): truncava a +-16% em SILENCIO e deixava a faixa do
        // escravo desafinada (sem key lock). Era o one-shot que a v0.7.8 dizia ter
        // substituido — noutro sitio (o MASTER), que e exactamente o defeito: dois
        // caminhos para a mesma intencao.
        //
        // Agora o SYNC usa a MESMA maquina de estado do MASTER: quem e seguido
        // passa a master, e `applyMasterState()` aplica a razao pela matematica do
        // `DeckSyncController` em modo Key Lock — o pitch do escravo fica intacto.
        // `setSyncActive` usa `dontSendNotification`, pelo que nao ha reentrada.
        auto wireSync = [this] (DeckComponent* deck, DeckComponent* other, int ownDeckId)
        {
            if (deck == nullptr || other == nullptr)
                return;

            // `other` tem de ser capturado: e' o mestre a quem o escravo se vai
        // alinhar, e o lambda interno nao ve o parametro do `wireSync`.
        deck->getHeader().onSyncToggled = [this, deck, other, ownDeckId] (bool enabled)
            {
                if (enabled)
                {
                    // "Este deck segue o outro": quem e seguido passa a master.
                    masterState.setSyncFollower (ownDeckId);
                }
                else
                {
                    // Desligar o SYNC acaba com a relacao master/escravo — e o deck
                    // NÃO pode dar um tranco: enquanto o sync mandou, a BASE era
                    // dele e o trim multiplicava-a (o trim era cosmético). Sem o
                    // congelamento, o tempo saltaria pelo factor do trim no quadro
                    // em que o sync parasse de aplicar a razão.
                    auto* ownPlayer = deck != nullptr ? deck->getPlayer() : nullptr;

                    if (ownPlayer != nullptr)
                        ownPlayer->freezeAudibleSpeedIntoBase();

                    const int masterId = masterState.getMasterDeck();

                    if (masterId != 0)
                        masterState.setMaster (masterId, false);
                }

                applyMasterState();

                // C1: ligar o SYNC acerta o tempo E alinha a fase — com um seek
                // único, e só se os dois estiverem a tocar (ver o helper).
                if (enabled && other != nullptr && deck != nullptr)
                    alignPhaseWithMaster (deck, other);
            };
        };

        wireSync (deck1.get(), deck2.get(), 1);
        wireSync (deck2.get(), deck1.get(), 2);

    // C3: o snap da grade ao envelope. O editor de grade pede; quem tem o
    // envelope e' aqui (o banco tem os picos persistidos pela analise).
    auto wireSnap = [this] (DeckComponent* deck, int deckIndex)
    {
        if (deck == nullptr)
            return;

        deck->onSnapRequested = [this, deck, deckIndex] (bool alignToAttack)
        {
            const auto trackId = deckTrackIds[deckIndex];

            if (trackId < 0 || deck == nullptr)
                return;

            // O nivel MAIS FINO que a analise persiste (1024 samples por
            // ponto = 23,2 ms a 44,1 kHz). O de 2048 e' o dobro, grosseiro.
            juce::MemoryBlock peaks;

            if (! loadPersistedPeaks (trackId, peaks, 1024))
                return;

            juce::Array<float> envelope;
            double secondsPerPoint = 0.0;

            if (! buildEnvelopeFromPeaks (peaks, envelope, secondsPerPoint))
                return;

            if (envelope.isEmpty())
                return;

            // O editor pede pelo ATAQUE; a funcao canonica alinha ao PICO
            // quando `alignToPeak` e true — sao o mesmo interruptor, com nomes
            // diferentes em cada ponta.
            deck->snapActiveGridToEnvelope (envelope.getRawDataPointer(),
                                            envelope.size(),
                                            secondsPerPoint,
                                            ! alignToAttack);
        };
    };

    wireSnap (deck1.get(), 0);
    wireSnap (deck2.get(), 1);

    // M1: MASTER define quem e o master (ver o plano de Key Lock/sync).
    // O botao existia e disparava `onMasterToggled`, mas NINGUEM recebia o
    // callback: o MASTER nao fazia nada.
    auto wireMaster = [this] (DeckComponent* deck, int deckId)
    {
        if (deck == nullptr)
            return;

        deck->getHeader().onMasterToggled = [this, deck, deckId] (bool enabled)
        {
            masterState.setMaster (deckId, enabled);
            applyMasterState();

            // C1: passar a seguir o mestre também alinha a fase (ver o
            // `alignPhaseWithMaster`: pede os dois a tocar).
            if (enabled && deck != nullptr)
            {
                auto* other = (deck == deck1.get()) ? deck2.get() : deck1.get();
                alignPhaseWithMaster (deck, other);
            }
        };
    };

    wireMaster (deck1.get(), 1);
    wireMaster (deck2.get(), 2);

    // Task 9, Step 5: resultado TARDIO da analise.
    //
    // Se a analise terminar enquanto a faixa ja esta carregada num deck,
    // o deck tem de refletir o resultado SEM recarregar o audio: novo BPM,
    // novo grid e a waveform trocada pela versao persistida.
    //
    // Este listener e ACRESCENTADO (nao substitui o da playlist), por isso
    // a playlist continua a receber o seu callback normalmente.
    analysisService->addCompletionListener ([this] (const AnalysisResult& result)
    {
        if (result.error.isNotEmpty() || result.cancelled)
            return;

        // Descobre em que deck (se algum) esta a faixa analisada.
        int targetDeck = 0;

        for (int i = 0; i < 2; ++i)
            if (deckTrackIds[i] == result.trackId)
                targetDeck = i + 1;

        if (targetDeck == 0)
            return;

        // Le a grade ATIVA do banco (fonte da verdade) e os picos
        // persistidos — ambos ja foram gravados pela transacao do worker.
        BeatGrid detected, active;
        BeatGrid grid;

        if (libraryDb.loadBeatGrids (result.trackId, detected, active))
            grid = active;
        else
            grid = detected;

        juce::MemoryBlock peaks;
        (void) loadPersistedPeaks (result.trackId, peaks);

        // Aplica ao deck: BPM novo no cabecalho/jog e grade na mini waveform.
        auto* deck = (targetDeck == 1) ? deck1.get() : deck2.get();

        if (deck != nullptr)
        {
            if (result.bpm > 0.0)
            {
                deck->getPlayer()->setBpm (result.bpm);
                deck->applyLateBpm (result.bpm);
            }

            deck->applyLateGrid (grid);
        }

        // A big waveform troca para a versao persistida (sem decodificar).
        if (bigWaveforms != nullptr)
        {
            bigWaveforms->applyBeatGrid (targetDeck, grid);

            if (peaks.getSize() > 0)
                bigWaveforms->applyPersistedPeaks (targetDeck, peaks);
        }
    });

    addAndMakeVisible(*bigWaveforms);
    addAndMakeVisible(*mixer);
    addAndMakeVisible(*deck1);
    addAndMakeVisible(*deck2);
    addAndMakeVisible(*library);

    setLookAndFeel(&lookAndFeel);

    // IMPORTANTE: setSize() precisa vir DEPOIS de addAndMakeVisible().
    // setSize() dispara resized(), e é resized() que distribui os bounds entre
    // os filhos. Se chamarmos setSize() antes dos filhos existirem, resized()
    // roda com a lista de filhos vazia e eles ficam com tamanho 0x0 -> tela preta.
    // Como a janela depois define bounds idênticos (1452x813), resized() não
    // dispara novamente, e os filhos nunca receberiam bounds.
    //
    // O tamanho pretendido e' o do Figma, mas NUNCA maior que a area util do
    // monitor — senao a janela nao cabe num notebook (ex.: 1440x900 num ecra
    // de 1366x768). O layout responsivo (responsive::metricsFor) reduz a
    // escala quando a janela e' menor que o canonico.
    {
        const auto desiredW = compactMode ? djdeck::layout::compact::screenWidth
                                          : djdeck::layout::screenWidth;
        const auto desiredH = compactMode ? djdeck::layout::compact::screenHeight
                                          : djdeck::layout::screenHeight;

        int fitW = desiredW;
        int fitH = desiredH;

        if (auto* display = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
        {
            const auto work = display->userArea.getWidth() > 0 ? display->userArea
                                                              : display->totalArea;
            fitW = juce::jmin (desiredW, work.getWidth());
            fitH = juce::jmin (desiredH, work.getHeight());
        }

        setSize (fitW, fitH);
    }

    // Task 9b: o UNICO timer de playhead da aplicacao (~30 fps).
    //
    // Antes, cada componente tinha o seu proprio timer (DeckComponent,
    // BigWaveformsComponent). Como timers de GUI tem fase independente,
    // a big waveform e a mini waveform consultavam a posicao em instantes
    // diferentes — acrescentando ate 33 ms de desvio entre elas, o mesmo
    // limite que a Task 9b existe para eliminar.
    //
    // Agora este timer le a posicao AUDIVEL de cada deck UMA VEZ e a
    // distribui para todos os indicadores (big waveform, mini waveform, jog
    // e header), garantindo que todos representam o MESMO instante.
    startTimer (33);

    // Só inicializa o áudio depois que tudo acima existe. O modo snapshot
    // (Main.cpp --snapshot) instancia off-screen com initialiseAudio=false:
    // renderizar um PNG nao precisa de device de audio.
    if (initialiseAudio)
    {
        setAudioChannels(0, 2);
        deviceManager.addChangeListener(&deviceScanner);
    }
}

MainComponent::~MainComponent()
{
    // Task 9b: para o timer ANTES de os filhos morrerem. Os members sao
    // destruidos na ordem INVERTA da declaracao, e o timer escreve nos
    // decks e nas big waveforms — se o timer ainda estivesse vivo quando
    // eles desaparecessem, seria um use-after-free no encerramento.
    stopTimer();

    shutdownAudio();
    deviceManager.removeChangeListener(&deviceScanner);
    setLookAndFeel(nullptr);
}

//==============================================================================
// Task 9b: o tick do playhead.
//
// Le a posicao AUDIVEL de cada deck UMA VEZ e distribui o MESMO valor para
// a big waveform, a mini waveform, o jog e o header. E o que garante que
// todos os indicadores representem o mesmo instante.
//
// O VU NAO entra aqui: ele e calculado na thread de audio e publicado por
// um juce::Atomic (brief da Task 9b, Regra 2). Sincronizar o VU com este
// timer so acrescentaria atraso — o que se corrige e o waveform se
// aproximar do instante que o VU representa, nao o contrario.
//==============================================================================
//==============================================================================
// C1: aplica a RAZÃO a um escravo concreto — e só quando ela muda.
//
// O sync manda no tempo: o BPM efectivo do escravo passa a ser o do mestre
// (`syncRatioFor` compensa o trim do escravo na base). A razão só é escrita
// no motor quando o par (BPM do mestre, BPM do escravo) mudou — enquanto os
// dois são iguais, reescrever 30 vezes por segundo é gasto e ruído, e foi
// exactamente o defeito que o utilizador reportou: "o sync está a recalcular
// em relação ao master toda a hora, quando deveria apenas setar o mesmo
// número de BPM".
//
// A FASE não se resolve aqui: uma diferença de posição só se fecha com um
// seek (`alignPhaseWithMaster`).
//==============================================================================
void MainComponent::applySyncToSlave (DeckComponent* slave, DeckComponent* master)
{
    if (slave == nullptr || master == nullptr)
        return;

    auto* ownPlayer    = slave->getPlayer();
    auto* masterPlayer = master->getPlayer();

    if (ownPlayer == nullptr || masterPlayer == nullptr)
        return;

    const auto slaveBpm  = ownPlayer->getBpm();
    const auto masterBpm = masterPlayer->getEffectiveBpm();

    lastSyncedSlaveBpm  = slaveBpm;
    lastSyncedMasterBpm = masterBpm;

    const auto target = DeckSyncController::syncRatioFor (slaveBpm,
                                                          ownPlayer->getSpeedTrim(),
                                                          masterBpm,
                                                          syncPhaseFactor);

    if (target.clamped)
        juce::Logger::writeToLog ("djdeck: razao de sync truncada aos limites do motor: "
                                  + juce::String (target.ratio, 4));

    slave->applySpeedRatio (target.ratio, true);
    writtenSyncPhaseFactor = syncPhaseFactor;

    // O pitch do escravo deixa de comandar o tempo. Só quando muda (o quadro
    // do timer repete isto 30 vezes por segundo).
    if (slave->isPitchSliderEnabled())
        slave->setSyncEngaged (true);
}

//==============================================================================
// C1: alinha a FASE do escravo com a do mestre, com um SEEK único.
//
// A posição audível do escravo passa a ser a que o alinha com o mestre. O
// salto é no máximo meio beat — aceite pelo utilizador como o preço de as
// waveforms ficarem alinhadas.
//
// E porque a correcção por deriva foi removida: um erro de POSIÇÃO nunca se
// fecha com VELOCIDADE. A latência do motor do escravo (key lock, ~150 ms)
// difere da do mestre (vinyl, ~13 ms), e essa diferença permanente aparecia
// no erro de posição — a deriva saturava nos seus ±2% e empurrava o BPM do
// escravo 2% abaixo do mestre, sem nunca alinhar.
//
// Só alinha com OS DOIS A TOCAR: com o escravo parado (o fluxo clássico de
// cuear o ponto de entrada), o seek moveria o sítio onde a faixa vai começar
// — que é exactamente o que o utilizador preparou. Aí o SYNC acerta o tempo e
// a fase alinha-se na mão, como no Serato.
//==============================================================================
void MainComponent::alignPhaseWithMaster (DeckComponent* slave, DeckComponent* master)
{
    if (slave == nullptr || master == nullptr)
        return;

    auto* ownPlayer    = slave->getPlayer();
    auto* masterPlayer = master->getPlayer();

    if (ownPlayer == nullptr || masterPlayer == nullptr)
        return;

    if (! (ownPlayer->isPlaying() && masterPlayer->isPlaying()))
        return;

    // O seek e' o que ALINHA: comeca com o servo solto (factor 1.0), senao o
    // servo estaria a mover a razao ao mesmo tempo que o seek move a
    // posicao — duas correccoes do mesmo erro, ao mesmo tempo.
    syncPhaseFactor          = 1.0;
    writtenSyncPhaseFactor   = 1.0;

    const auto ownAudible    = ownPlayer->getAudiblePositionInSeconds();
    const auto masterAudible = masterPlayer->getAudiblePositionInSeconds();

    // C2/D3: a fase de cada deck é medida na SUA grade, pelos marcadores que
    // envolvem a posição audível (o beat anterior e o seguinte) — não pelo
    // período nominal, e nunca pelo período do mestre. Medir os dois decks
    // pelo período do mestre era o defeito: com BPMs nativos diferentes (e o
    // pitch acertado) a fracção do escravo saía errada e o erro crescia com a
    // posição, pelo que a grade do escravo nunca batia com a do mestre.
    //
    // O período local dos marcadores também resolve a âncora sem a nomear: a
    // fracção é medida ENTRE dois beats daquela grade.
    const auto ownPhase    = beatPhaseAt (slave->getActiveGrid(),  ownAudible);
    const auto masterPhase = beatPhaseAt (master->getActiveGrid(), masterAudible);

    if (ownPhase.valid && masterPhase.valid)
    {
        // Dentro da banda morta não se mexe: 10 ms de desalinhamento não se ouvem.
        const auto offset = DeckSyncController::alignPhaseByBeatFraction (
            masterPhase.fraction, ownPhase.fraction, ownPhase.periodSeconds);

        if (std::abs (offset) <= DeckSyncController::phaseDeadbandSeconds)
            return;

        // A razão primeiro: mudar a taxa muda a latência do motor, e o seek
        // tem de compensar a latência do motor que fica a ser usado.
        applySyncToSlave (slave, master);

        ownPlayer->setAudiblePosition (ownAudible - offset);
        return;
    }

    // Sem grade válida num dos decks (posição antes do primeiro beat, ou
    // grade ausente) — D2: sem beat sync é TEMPO-ONLY.
}

//==============================================================================
// M1: aplica o estado master/escravo aos decks.
//
// O deck master e a referencia de tempo; o escravo passa a seguir o seu
// tempo (SYNC ligado + pitch ajustado) e o MASTER dos dois cabecalhos
// fica coerente com o estado real — so um deck e master.
void MainComponent::applyMasterState()
{
    const int masterId = masterState.getMasterDeck();

    for (int i = 0; i < 2; ++i)
    {
        auto* deck  = (i == 0) ? deck1.get() : deck2.get();
        auto* other = (i == 0) ? deck2.get() : deck1.get();

        if (deck == nullptr || other == nullptr)
            continue;

        const auto deckId = i + 1;
        const bool isMaster = (deckId == masterId);

        // O cabecalho mostra quem e o master.
        deck->getHeader().setMasterActive (isMaster);

        // Sem escravo: este deck e o master, ou nao ha master. O pitch volta a
        // ser do utilizador (e' assim que sai do estado "sincronizado").
        if (masterId == 0 || isMaster)
        {
            deck->getHeader().setSyncActive (false);

            if (! deck->isPitchSliderEnabled())
                deck->setSyncEngaged (false);

            continue;
        }

        // O escravo segue o master: SYNC ligado (estado visivel) e a razao
        // aplicada pela matematica do sync (B3: com a fase por deriva).
        deck->getHeader().setSyncActive (true);

        applySyncToSlave (deck, other);
    }
}

void MainComponent::timerCallback()
{
    // C1: o sync segue o mestre por EVENTO, não a cada quadro.
    //
    // O quadro continua a correr a 30 Hz — mas só aplica a razão quando o par
    // (BPM do mestre, BPM do escravo) mudou: uma faixa nova em qualquer dos
    // decks, ou um trim do mestre. Enquanto nada mudou, o motor fica quieto.
    const int masterId = masterState.getMasterDeck();

    if (masterId != 0)
    {
        auto* masterDeck = (masterId == 1) ? deck1.get() : deck2.get();
        auto* slaveDeck  = (masterId == 1) ? deck2.get() : deck1.get();

        auto* masterPlayer = masterDeck->getPlayer();
        auto* ownPlayer    = slaveDeck->getPlayer();

        const auto masterBpm = masterPlayer != nullptr ? masterPlayer->getEffectiveBpm() : 0.0;
        const auto slaveBpm  = ownPlayer    != nullptr ? ownPlayer->getBpm()          : 0.0;

        // A razao tem de ser RE-DERIVADA, nao escrita uma vez. O trim do
        // escravo multiplica a base, e a compensacao que o `syncRatioFor` faz
        // e' uma fotografia do trim no momento da escrita: se o trim mudar
        // depois, o tempo efectivo foge do mestre sem que nada de pelo.
        // (Foi o que produziu os 0,2% — 130,60 contra 130,86 — que viram na
        // captura: 0,119 s por minuto, uma batida numa faixa de 4 minutos.)
        const auto slaveEffectiveBpm  = ownPlayer    != nullptr ? ownPlayer->getEffectiveBpm()    : 0.0;
        const auto masterEffectiveBpm = masterPlayer != nullptr ? masterPlayer->getEffectiveBpm() : 0.0;

        // O servo de fase só corre quando o SYNC está engajado no escravo
        // (botão SYNC ligado no cabeçalho). Com o sync desligado o timer não
        // faz trabalho de sync — evita o "rodando pesado" quando o sync está
        // desligado, e reduz a carga quando está ligado (o servo não precisa
        // de 30 Hz: a correção de fase converge em segundos, não ms).
        const bool syncEngaged = slaveDeck->getHeader().isSyncActive();

        if (syncEngaged && masterPlayer != nullptr && ownPlayer != nullptr
            && masterPlayer->isPlaying() && ownPlayer->isPlaying())
        {
            // Avança o contador: o servo executa a cada syncServoPeriod
            // frames (~5 Hz a 30 Hz de timer), não a cada quadro.
            if (++syncServoFrameCounter < syncServoPeriod)
            {
                // Ainda não é hora de correr o servo: mantém o factor
                // escrito e segue para a verificação de needsRatioUpdate
                // abaixo (que usa os valores já escritos).
            }
            else
            {
                syncServoFrameCounter = 0;

                const auto masterPhase = beatPhaseAt (masterDeck->getActiveGrid(),
                                                      masterPlayer->getAudiblePositionInSeconds());
                const auto ownPhase    = beatPhaseAt (slaveDeck->getActiveGrid(),
                                                      ownPlayer->getAudiblePositionInSeconds());

                if (masterPhase.valid && ownPhase.valid)
                {
                    // O RUÍDO da medição da fase, em fracção de batida. Os
                    // marcadores da grade vêm da rede Beat This a 50 fps — uma
                    // rede de 20 ms — e a posição audível é contínua, pelo que a
                    // fracção medida carrega um desvio de arredondamento de MEIA
                    // rede que muda a cada batida. A banda morta do servo tem de o
                    // cobrir, senão persegue o fantasma e reescreve a razão sem
                    // parar (o relato "o escravo ajusta a grade toda hora").
                    //
                    // Converte-se com o período local de cada deck: o ruído é o
                    // mesmo em segundos nos dois, e a fracção depende do período
                    // de quem mede. O MAIOR dos dois é o que a banda tem de cobrir.
                    const auto halfLattice = 0.010;   // meia rede = 10 ms
                    const auto noiseMaster = masterPhase.periodSeconds > 0.0
                            ? halfLattice / masterPhase.periodSeconds : 0.0;
                    const auto noiseSlave = ownPhase.periodSeconds > 0.0
                            ? halfLattice / ownPhase.periodSeconds : 0.0;
                    const auto noiseBeats = juce::jmax (noiseMaster, noiseSlave);

                    syncPhaseFactor = DeckSyncController::phaseServoFactor (
                                          masterPhase.fraction, ownPhase.fraction,
                                          noiseBeats).factor;

                    // O WATCHDOG DE FASE: o seek de fase do rekordbox.
                    //
                    // O servo AFAINA; o watchdog SALTA. É a divisão do rekordbox
                    // (`SlavePlayerFunctions::0x184a480`): abaixo de um limiar
                    // afina-se por razão, acima salta-se com um ÚNICO seek.
                    //
                    // Sem isto, o seek de fase só acontecia a LIGAR o sync ou a
                    // TORNAR-SE master. Depois de um salto do utilizador (arrastar
                    // o position slider) ou de um ajuste de pitch, a fase ficava
                    // a recuperar pelo servo — que fecha meia batida em ~12 s.
                    //
                    // O DESVIO é medido em BATIDAS (as fracções de cada deck na sua
                    // própria grade), nunca em segundos: é a lição do §12.6 do
                    // relatório RE, e a razão de o rekordbox funcionar com BPMs
                    // diferentes.
                    auto phaseErrorBeats = ownPhase.fraction - masterPhase.fraction;

                    // Reduz-se a meia batida: alinhar por uma batida inteira é o
                    // mesmo que não alinhar (como em `alignPhaseByBeatFraction`).
                    while (phaseErrorBeats > 0.5)
                        phaseErrorBeats -= 1.0;
                    while (phaseErrorBeats < -0.5)
                        phaseErrorBeats += 1.0;

                    // O DESTINO é a posição onde a fase bate EXACTAMENTE: a
                    // posição audível menos o desvio medido.
                    //
                    // NÃO se quantiza para a batida mais próxima, e a razão é o
                    // modelo de fase ser DIFERENTE do do rekordbox: o rekordbox
                    // reancora o escravo numa posição PPQ ABSOLUTA (a do mestre)
                    // e por isso tem de a quantizar na grade (`0x184a850`); aqui o
                    // desvio é uma correcção RELATIVA entre os dois playheads, e
                    // quantizá-la reintroduziria um resíduo de até meia batida —
                    // que o servo depois levaria 12 s a fechar.
                    const auto ownAudible = ownPlayer->getAudiblePositionInSeconds();
                    const auto target = ownAudible - phaseErrorBeats * ownPhase.periodSeconds;
                    const auto jumpBeats = std::abs (phaseErrorBeats);

                    const auto decision = DeckSyncController::decidePhaseSeek (
                        phaseErrorBeats, jumpBeats, target,
                        DeckSyncController::phaseSeekDeadbandBeats,
                        DeckSyncController::phaseSeekMaxJumpBeats);

                    if (decision.shouldSeek)
                    {
                        // O seek é o que ALINHA: o servo fica limpo, senao os dois
                        // mechanisms corrigem o mesmo erro ao mesmo tempo.
                        syncPhaseFactor        = 1.0;
                        writtenSyncPhaseFactor = 1.0;

                        ownPlayer->setAudiblePosition (decision.targetSeconds);
                    }
                }
                else
                {
                    syncPhaseFactor = 1.0;   // sem grade nao ha' fase a segurar
                }
            }
        }
        else
        {
            syncPhaseFactor = 1.0;
            syncServoFrameCounter = 0;
        }

        // O factor so' e' escrito quando muda materialmente — o servo
        // converge e volta a 1.0 sozinho, e reescrever a razao a cada quadro
        // seria o gasto que o utilizador reportou ("esta' sempre a
        // recalcular").
        if (std::abs (syncPhaseFactor - writtenSyncPhaseFactor) > 0.0005)
            applySyncToSlave (slaveDeck, masterDeck);

        // O servo desvia o BPM efectivo do escravo DE PROPOSITO (ate' 2%):
        // a comparacao de desvios tem de ser feita SEM o factor, senao o
        // proprio servo dispararia a reescrita da razao 30 vezes por segundo.
        const auto slaveSemServo = syncPhaseFactor > 0.0
                                     ? slaveEffectiveBpm / syncPhaseFactor
                                     : slaveEffectiveBpm;

        if (DeckSyncController::needsRatioUpdate (masterBpm, slaveBpm,
                                                   lastSyncedMasterBpm, lastSyncedSlaveBpm,
                                                   slaveSemServo, masterEffectiveBpm))
            applySyncToSlave (slaveDeck, masterDeck);
    }
    else if (lastSyncedMasterBpm != -1.0)
    {
        // Sem master, o par de referência deixa de valer: quando o sync voltar,
        // tem de aplicar de novo (mesmo que os BPM sejam os mesmos).
        lastSyncedMasterBpm = -1.0;
        lastSyncedSlaveBpm  = -1.0;

        // Sem sync nao ha' servo que segure a fase: o factor fica limpo para
        // a proxima vez que o engatar.
        syncPhaseFactor        = 1.0;
        writtenSyncPhaseFactor = 1.0;
    }

    if (deck1 != nullptr || deck2 != nullptr)
    {
        // O pitch e' do utilizador em TODO o deck que nao e' escravo de um
        // sync.
        //
        // DEFECTO CORRIGIDO (v0.7.14): a versao anterior re-activava o slider
        // de qualquer deck que estivesse desactivado — 30 vezes por segundo,
        // sem perguntar QUEM era o dono. O sync desactivava o slider do
        // escravo (correcto) e o timer re-activava-o logo a seguir: o pitch
        // ficava vivo enquanto o sync mandava no tempo. Um toque no slider
        // mexia no trim, o trim multiplicava a base do sync, e o tempo do
        // escravo derivava do mestre sem que nada de pelo.
        if (deck1 != nullptr && DeckSyncController::pitchOwnedByUser (masterId, 1))
            deck1->setSyncEngaged (false);

        if (deck2 != nullptr && DeckSyncController::pitchOwnedByUser (masterId, 2))
            deck2->setSyncEngaged (false);
    }

    const auto updateDeck = [this] (int deckId,
                                     DeckComponent* deck,
                                     DeckPlayer* player)
    {
        if (deck == nullptr || player == nullptr)
            return;

        const auto audibleSeconds = player->getAudiblePositionInSeconds();
        const auto audibleRelative = player->getAudiblePositionRelative();

        deck->applyPlayheadPosition (audibleSeconds, audibleRelative);

        if (bigWaveforms != nullptr)
        {
            bigWaveforms->setDeckPosition (deckId, audibleSeconds);

            // A taxa a que o motor corre REALMENTE (a rampada) entra na escala
            // da grande waveform: sem ela, a onda e a grade ficam no tempo do
            // ficheiro e nunca acompanham o audio — com o sync ligado as duas
            // grades deslizam em vez de encaixar.
            bigWaveforms->setDeckPlaybackRate (deckId, player->getPlaybackRateForDraw());
        }
    };

    updateDeck (1, deck1.get(), deckPlayer1.get());
    updateDeck (2, deck2.get(), deckPlayer2.get());
}

//==============================================================================
// Task 9: le do banco o blob de picos persistidos da faixa.
//
// O nivel 2048 e o nativo da big waveform; o 1024 e o nativo da mini
// waveform e o unico que a analise persiste hoje. Preferimos o 2048 e
// caimos para o 1024 — a big waveform aceita-o como fallback.
bool MainComponent::loadPersistedPeaks (juce::int64 trackId, juce::MemoryBlock& blobOut,
                                        int preferLevel) const
{
    blobOut.reset();

    if (trackId < 0)
        return false;

    // O nivel pedido primeiro; o outro como fallback.
    const auto outro = (preferLevel == 2048) ? 1024 : 2048;

    if (libraryDb.loadWaveformLevels (trackId, preferLevel, blobOut))
        return true;

    return libraryDb.loadWaveformLevels (trackId, outro, blobOut);
}

//==============================================================================
void MainComponent::prepareToPlay(int samplesPerBlockExpected, double sampleRate)
{
    // Conecta os decks ao mixer uma única vez. addInputSource() ignora entradas
    // repetidas, mas registrar aqui evita depender da ordem de chamada.
    mixerSource.addInputSource(deckPlayer1.get(), false);
    mixerSource.addInputSource(deckPlayer2.get(), false);

    mixerSource.prepareToPlay(samplesPerBlockExpected, sampleRate);
}

void MainComponent::getNextAudioBlock(const juce::AudioSourceChannelInfo& bufferToFill)
{
    bufferToFill.clearActiveBufferRegion();
    mixerSource.getNextAudioBlock(bufferToFill);
}

void MainComponent::releaseResources()
{
    // mixerSource.releaseResources() já propaga para os decks registrados,
    // então não é necessário liberá-los individualmente aqui.
    mixerSource.releaseResources();
}

//==============================================================================
void MainComponent::paint(juce::Graphics& g)
{
    g.fillAll(mock::appBackground);   // Fase 9: mock 11
}

void MainComponent::paintOverChildren (juce::Graphics& g)
{
    // Divisórias entre módulos (estilo Rekordbox: linhas finas pretas).
    // Desenhado POR CIMA dos componentes filhos para não ser coberto por eles.
    if (separatorsVisible)
    {
        g.setColour (mock::moduleSeparator);
        // Linha horizontal entre bigwaveform e decks+mixer: desenha 1px acima
        // para não ser coberta pelo fundo dos decks (que começa exatamente na
        // mesma linha).
        g.fillRect (0, separatorYWaveToDecks - 1, getWidth(), 1);
        // Linha horizontal entre decks+mixer e library.
        g.fillRect (0, separatorYDecksToLib - 1, getWidth(), 1);
        // Linhas verticais entre deck1|mixer e mixer|deck2.
        g.fillRect (separatorXDeck1ToMixer, decksAndMixerY, 1, decksAndMixerH);
        g.fillRect (separatorXMixerToDeck2,   decksAndMixerY, 1, decksAndMixerH);
    }
}

void MainComponent::resized()
{
    if (compactMode)
    {
        separatorsVisible = false;
        // Modo compacto: geometria direta do Figma "rekordbox - mini auto layout"
        // (LayoutConfigCompact.hpp, namespace djdeck::layout::compact).
        // Nós usados: figmaNode1_427 (bigwaveform deck 1), figmaNode1_428 (bigwaveform deck 2),
        // figmaNode1_222 (display deck 1), figmaNode1_226 (display deck 2).
        // Mixer e Library não existem no compacto -> ocultados.

        if (bigWaveforms != nullptr)
            bigWaveforms->setBounds (djdeck::layout::compact::figmaNode1_427::xPx,
                                     djdeck::layout::compact::figmaNode1_427::yPx,
                                     djdeck::layout::compact::figmaNode1_427::widthPx,
                                     djdeck::layout::compact::figmaNode1_427::heightPx);

        // Big waveform 2 fica abaixo da 1 no compacto (mesmo x, y diferente).
        // BigWaveformsComponent desenha os dois decks num só componente;
        // o nó figmaNode1_428 está disponível em LayoutConfigCompact.hpp se
        // precisar reposicionar futuramente.

        if (deck1 != nullptr)
            deck1->setBounds (djdeck::layout::compact::figmaNode1_222::xPx,
                              djdeck::layout::compact::figmaNode1_222::yPx,
                              djdeck::layout::compact::figmaNode1_222::widthPx,
                              djdeck::layout::compact::figmaNode1_222::heightPx);
        if (deck2 != nullptr)
            deck2->setBounds (djdeck::layout::compact::figmaNode1_226::xPx,
                              djdeck::layout::compact::figmaNode1_226::yPx,
                              djdeck::layout::compact::figmaNode1_226::widthPx,
                              djdeck::layout::compact::figmaNode1_226::heightPx);

        if (mixer != nullptr)
            mixer->setBounds (0, 0, 0, 0);
        if (library != nullptr)
            library->setBounds (0, 0, 0, 0);

        // A escala global não se aplica ao compacto (controlos já têm tamanho fixo).
        if (deck1 != nullptr)
            deck1->setLayoutScale (1.0);
        if (deck2 != nullptr)
            deck2->setLayoutScale (1.0);

        // Forçar resized() nos filhos: setBounds no pai não dispara resized()
        // nos componentes filhos no JUCE.
        if (deck1 != nullptr)
            deck1->resized();
        if (deck2 != nullptr)
            deck2->resized();

        if (mixer != nullptr)
            mixer->setLayoutScale (1.0);
        return;
    }

    // ========================================================================
    // MODO FULL — layout desktop (design 1440x900, decisao 2026-12-22)
    // ========================================================================
    // A geometria vem do motor responsivo (RootLayout::full), que transcreve
    // as regras de djdeck::layout::responsive::full (Source/layout.json, via
    // tools/layout_codegen.py). Padrao de FlexBox aninhado do sandbox
    // flexbox_juce (docs/HANDOFF.md sec. 8):
    //
    //   coluna raiz: bigWaveforms  (fixa 232 = 2 x 116)
    //                decksAndMixer (fixa 274)
    //                biblioteca    (flex = resto da altura, piso 120)
    //   linha decks: deck1 (flex) | mixer (fixo 94) | deck2 (flex), gap 0
    //   biblioteca:  arvore (fixa 218) | tracklist (flex)
    //
    // O gate pixel-vs-fixture vive em tests/test_responsive_layout.cpp.
    const auto metrics = djdeck::responsive::metricsFor (getWidth(), getHeight());
    const auto rootLayout = djdeck::responsive::RootLayout::full (metrics);

    if (bigWaveforms != nullptr)
        bigWaveforms->setBounds (rootLayout.bigWaveforms);
    if (deck1 != nullptr)
        deck1->setBounds (rootLayout.deck1);
    if (mixer != nullptr)
        mixer->setBounds (rootLayout.mixer);
    if (deck2 != nullptr)
        deck2->setBounds (rootLayout.deck2);
    if (library != nullptr)
        library->setBounds (rootLayout.library);

    // Positions des separadores entre módulos (estilo Rekordbox).
    separatorYWaveToDecks = rootLayout.bigWaveforms.getBottom();
    separatorYDecksToLib  = rootLayout.decksAndMixer.getBottom();
    decksAndMixerY        = rootLayout.decksAndMixer.getY();
    decksAndMixerH        = rootLayout.decksAndMixer.getHeight();
    separatorXDeck1ToMixer = rootLayout.deck1.getRight();
    separatorXMixerToDeck2 = rootLayout.mixer.getRight();
    separatorsVisible = true;

    // A escala global so e' repassada aos controlos — as regioes acima
    // ja estao em pixeis reais.
    if (deck1 != nullptr)
        deck1->setLayoutScale (metrics.scale);
    if (deck2 != nullptr)
        deck2->setLayoutScale (metrics.scale);
    if (mixer != nullptr)
        mixer->setLayoutScale (metrics.scale);
}

//==============================================================================
void MainComponent::buttonClicked(juce::Button* button)
{
    juce::ignoreUnused(button);
}

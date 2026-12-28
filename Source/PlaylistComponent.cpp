#include "MockColors.h"

#include "PlaylistComponent.h"
#include "LibraryPathFilter.h"
#include "LibraryStore.h"
#include "LayoutConfig.hpp"
#include "PlaylistColumns.h"
#include "PlaylistRemovalMenu.h"
#include "TagLibReader.h"

#include <algorithm>
#include <functional>

// IDs das colunas da tabela.
//
// Task 8, Step 6: a tabela visivel tem exatamente
// `# | Título | Artista | Álbum | BPM | Tempo | Tonalidade`.
// Os ids sao os mesmos que os de PlaylistColumns.cpp.
enum PlaylistColumns
{
    indexColumn = 0,      // # (numero da linha, comeca em 1)
    titleColumn = 1,      // Título
    artistColumn = 2,     // Artista
    albumColumn = 3,      // Álbum
    bpmColumn = 4,        // BPM (+ status da verificacao)
    tempoColumn = 5,      // Tempo (duracao m:ss)
    tonalityColumn = 6    // Tonalidade (Camelot ou --)
};

//==============================================================================
PlaylistComponent::PlaylistComponent (juce::AudioFormatManager& formatManagerToUse,
                                      LibraryDatabase& guiDatabase,
                                      AnalysisService& analysisServiceToUse)
    : formatManager (formatManagerToUse),
      libraryDb (guiDatabase),
      analysisService (analysisServiceToUse)
{
    addAndMakeVisible(playlistTable);
    playlistTable.setModel(this);

    // Colunas exatas da Task 8, Step 6. As larguras vem de
    // PlaylistColumns.cpp para haver uma unica fonte de verdade.
    for (const auto& column : getPlaylistColumnDefinitions())
        playlistTable.getHeader().addColumn (column.header, column.id, column.width);

    addAndMakeVisible(addButton);
    addButton.addListener(this);
    addButton.setTooltip (juce::String::fromUTF8 (u8"Abrir arquivo(s) de áudio"));

    // Detecta o duplo-clique nas linhas da tabela. A TableListBox não expõe
    // um callback para isso, então usamos um MouseListener registrado nela.
    // wantsEventsForAllNestedChildComponents = true porque as linhas são
    // componentes filhos internos da ListBox.
    playlistTable.addMouseListener (this, true);

    // O resultado da analise volta na message thread (o AnalysisService usa
    // MessageManager::callAsync). Recarrega a faixa afetada para mostrar o
    // BPM e a tonalidade detetados.
    analysisService.setCompletionCallback ([this] (const AnalysisResult& result)
    {
        for (auto& song : songs)
        {
            if (song.trackId == result.trackId)
            {
                if (result.error.isEmpty() && ! result.cancelled)
                {
                    song.bpm = result.bpm;
                    song.key = result.keyClassical;
                    song.keyCamelot = result.keyCamelot;
                    song.analysisStatus = "done";
                    song.analysisError.clear();
                }
                else
                {
                    song.analysisStatus = result.cancelled ? "cancelled" : "failed";
                    song.analysisError = result.error;
                }

                break;
            }
        }

        playlistTable.updateContent();
        if (! hasActiveVerification())
            stopTimer();
    });

    // Carrega a biblioteca persistida do disco.
    // O banco (fonte da verdade) ja foi aberto pelo MainComponent; aqui so
    // se carrega o cache de metadados. Nunca se le os arquivos de audio nem
    // se dispara analise automaticamente na reabertura (Task 8, Step 5).
    try
    {
        loadLibrary();
    }
    catch (...)
        {
            // M9: a excecao era engolida em silencio. Sem registo, uma falha de
            // leitura indistinguia-se de uma biblioteca realmente vazia — e a
            // biblioteca vazia so apareceria depois, ja sem explicação.
            //
            // O guard `libraryReadSucceeded` impede que esse estado vazio apague
            // o banco (A1).
            libraryReadSucceeded = false;
            juce::Logger::writeToLog ("[djdeck] excecao ao carregar a biblioteca "
                                      "(a sessao comeca vazia; nada sera apagado do banco)");
        }
}

PlaylistComponent::~PlaylistComponent()
{
    // A biblioteca e persistida ao fechar o app.
    saveLibrary();

    playlistTable.setModel(nullptr);
}

//==============================================================================
void PlaylistComponent::loadLibrary()
{
    try
    {
        // Cutover XML -> SQLite: se o banco esta vazio e existe um XML legado,
        // importa uma unica vez. O XML so e renomeado para o backup apos o
        // commit bem-sucedido da migracao transacional.
        const auto xmlFile = LibraryStore::getLibraryFile();

        if (xmlFile.existsAsFile() && libraryDb.loadTracks().isEmpty())
        {
            if (const auto songsFromXml = LibraryStore::load (xmlFile); !songsFromXml.isEmpty())
            {
                if (libraryDb.migrateFromXml (songsFromXml) > 0)
                    LibraryStore::backupXmlFile (xmlFile);
            }
        }

        libraryReadSucceeded = libraryDb.loadTracks (songs);
        rebuildVisibleRows();
    }
    catch (...)
        {
            // M9: era um catch(...) vazio. Sem registo a falha era invisivel:
            // o sintoma (biblioteca vazia) aparecia muito depois da causa.
            songs.clear();
            rebuildVisibleRows();
            juce::Logger::writeToLog ("[djdeck] excecao em loadLibrary: biblioteca "
                                      "iniciada vazia (o banco nao foi alterado)");
        }
}

//==============================================================================
void PlaylistComponent::setView (ViewMode mode, juce::int64 id, const juce::File& directory)
{
    viewMode = mode;
    activeId = id;
    activeDirectory = directory;
    selectedRow = -1;
    rebuildVisibleRows();
}

void PlaylistComponent::refresh()
{
    rebuildVisibleRows();
}

void PlaylistComponent::rebuildVisibleRows()
{
    juce::Array<juce::int64> ids;
    juce::Array<juce::File> files;
    ids.ensureStorageAllocated (songs.size());
    files.ensureStorageAllocated (songs.size());
    for (const auto& song : songs)
    {
        ids.add (song.trackId);
        files.add (song.file);
    }

    juce::Array<juce::int64> allowedIds;
    if (viewMode == ViewMode::playlist)
        allowedIds = libraryDb.loadPlaylistTrackIds (activeId);
    else if (viewMode == ViewMode::playlistFolderUnion)
        allowedIds = libraryDb.loadPlaylistFolderTrackIds (activeId);

    visibleRows = buildVisibleRows (ids, files, viewMode, allowedIds, activeDirectory);
    applySortToVisibleRows();
    playlistTable.updateContent();
}

//==============================================================================
// M8: ordena as linhas visiveis pela coluna pedida.
//
// A ordenacao vive em `visibleRows`, nao em `songs`: `songs` mantem a ordem de
// insercao (a que vai para o banco e para o payload de arraste), enquanto
// `visibleRows` e a ordem mostrada na tabela. Assim, ordenar por um
// cabecalho nao embaralha a ordem salva de uma playlist.
void PlaylistComponent::applySortToVisibleRows()
{
    if (activeSortColumn < 0 || visibleRows.isEmpty())
        return;

    const auto ascending = activeSortAscending;

    // Texto: comparacao sem distincao de maiusculas.
    auto lessText = [ascending] (const juce::String& a, const juce::String& b)
    {
        const int comparison = a.toLowerCase().compare (b.toLowerCase());
        return ascending ? comparison < 0 : comparison > 0;
    };

    // Numero: valor desconhecido (0) sempre no fim, qualquer que seja a
    // direcao — e o que se espera de uma coluna de BPM ou duracao.
    auto lessNumber = [ascending] (double a, double b)
    {
        const bool aUnknown = a <= 0.0;
        const bool bUnknown = b <= 0.0;

        if (aUnknown != bUnknown)
            return ! aUnknown;

        if (aUnknown)
            return false;

        return ascending ? a < b : a > b;
    };

    switch (activeSortColumn)
    {
        case titleColumn:
            std::stable_sort (visibleRows.begin(), visibleRows.end(), [&] (int rowA, int rowB)
            {
                return lessText (songs.getReference (rowA).title,
                                 songs.getReference (rowB).title);
            });
            break;

        case artistColumn:
            std::stable_sort (visibleRows.begin(), visibleRows.end(), [&] (int rowA, int rowB)
            {
                return lessText (songs.getReference (rowA).artist,
                                 songs.getReference (rowB).artist);
            });
            break;

        case albumColumn:
            std::stable_sort (visibleRows.begin(), visibleRows.end(), [&] (int rowA, int rowB)
            {
                return lessText (songs.getReference (rowA).album,
                                 songs.getReference (rowB).album);
            });
            break;

        case bpmColumn:
            std::stable_sort (visibleRows.begin(), visibleRows.end(), [&] (int rowA, int rowB)
            {
                return lessNumber (songs.getReference (rowA).bpm,
                                   songs.getReference (rowB).bpm);
            });
            break;

        case tempoColumn:
            std::stable_sort (visibleRows.begin(), visibleRows.end(), [&] (int rowA, int rowB)
            {
                return lessNumber (songs.getReference (rowA).lengthInSeconds,
                                   songs.getReference (rowB).lengthInSeconds);
            });
            break;

        case tonalityColumn:
            std::stable_sort (visibleRows.begin(), visibleRows.end(), [&] (int rowA, int rowB)
            {
                return lessText (formatKey (songs.getReference (rowA)),
                                 formatKey (songs.getReference (rowB)));
            });
            break;

        default:
            // A coluna "#" e o numero da linha: nao ha o que ordenar.
            break;
    }
}

//==============================================================================
const Song* PlaylistComponent::songAtRow (int row) const
{
    if (row < 0 || row >= visibleRows.size())
        return nullptr;
    return &songs.getReference (visibleRows.getUnchecked (row));
}

//==============================================================================
void PlaylistComponent::saveLibrary()
{
    if (! libraryDb.isOpen())
        return;

    // Toda a substituicao da playlist roda numa transacao com rollback em
    // qualquer falha (ver LibraryDatabase::replaceTracks).
    // A1: nunca deixe a persistencia de shutdown apagar o banco quando a
    // leitura inicial falhou (neste caso `songs` pode estar vazio).
    const bool replaced = libraryDb.replaceTracks (songs, libraryReadSucceeded);

    // O aviso vai para o LOG (e nao para `DBG`): `DBG` desaparece no build
    // Release e a falha de persistencia ficava invisivel.
    if (! replaced)
        juce::Logger::writeToLog ("[djdeck] falha ao persistir a biblioteca SQLite");
}

//==============================================================================
void PlaylistComponent::paint(juce::Graphics& g)
{
    // Fase 9: fundo da area de faixas = appBackground do mock 11
    // (#0e0f12), fonte unica MockColors.h.
    g.fillAll(mock::appBackground);
}

void PlaylistComponent::resized()
{
    auto area = getLocalBounds();

    // O prototipo HTML nao tem um botao "Adicionar faixa" no topo da lista:
    // a tabela comeca imediatamente com o cabecalho de colunas. O botao do
    // JUCE e mantido (funcao de importar faixas), mas flutua no rodape em
    // vez de empurrar a tabela 40 px para baixo.
    playlistTable.setBounds(area);

    constexpr int buttonWidth = 120;
    constexpr int buttonHeight = 26;
    constexpr int margin = 8;

    addButton.setBounds(area.getRight() - buttonWidth - margin,
                        area.getBottom() - buttonHeight - margin,
                        buttonWidth,
                        buttonHeight);
}

//==============================================================================
int PlaylistComponent::getNumRows()
{
    return visibleRows.size();
}

void PlaylistComponent::paintRowBackground(juce::Graphics& g, int rowNumber, int /*width*/,
                                           int /*height*/, bool rowIsSelected)
{
    // Linhas ao mock 11 — selecao trackRowSelected (#1e2a3a),
    // zebrado tableRowFirst/tableRowSecond (#0f0f0f / #1e1e1e).
    if (rowIsSelected)
        g.fillAll(mock::trackRowSelected);
    else if (rowNumber % 2 == 1)
        g.fillAll(mock::tableRowSecond);
    else
        g.fillAll(mock::tableRowFirst);
}

void PlaylistComponent::paintCell(juce::Graphics& g, int rowNumber, int columnId,
                                  int width, int height, bool /*rowIsSelected*/)
{
    const auto* songPtr = songAtRow (rowNumber);
    if (songPtr == nullptr)
        return;

    const auto& song = *songPtr;

    g.setFont (juce::Font (juce::FontOptions (djdeck::layout::typography::fontFamily,
                                              static_cast<float> (djdeck::layout::typography::libraryRowSizePx),
                                              juce::Font::plain)));
    g.setColour (djdeck::layout::colours::Primary);

    switch (columnId)
    {
    case indexColumn:
        // "#": inteiro comecando em 1 (Task 8, Step 6).
        g.setColour (djdeck::layout::colours::Tertiary);
        g.drawText (juce::String (rowNumber + 1), 2, 0, width - 4, height,
                    juce::Justification::centredLeft, true);
        break;

    case titleColumn:
        g.setColour (djdeck::layout::colours::Primary);
        g.drawText (song.title, 2, 0, width - 4, height, juce::Justification::centredLeft, true);
        break;

    case artistColumn:
        g.setColour (djdeck::layout::colours::Secondary);
        g.drawText (song.artist, 2, 0, width - 4, height, juce::Justification::centredLeft, true);
        break;

    case albumColumn:
        g.setColour (djdeck::layout::colours::Secondary);
        g.drawText (song.album, 2, 0, width - 4, height, juce::Justification::centredLeft, true);
        break;

    case bpmColumn:
        // BPM com duas casas; desconhecido = "--.--" (Task 8, Step 6).
        g.setColour (song.bpm > 0.0 ? djdeck::layout::colours::Primary
                                    : djdeck::layout::colours::Tertiary);
        g.drawText (formatBpm (song.bpm), 2, 0, width - 4, height,
                    juce::Justification::centredLeft, true);

        // Verificacao em andamento: pontos giratorios ao lado do BPM.
        // Sem isso o unico sinal e o proprio valor final, e o usuario nao
        // sabe se o clique em "Verificar" teve efeito.
        if (song.analysisStatus == "queued" || song.analysisStatus == "analyzing")
            drawActivityIndicator (g, width, height);
        break;

    case tempoColumn:
        // Duracao em m:ss; desconhecida = "--:--" (Task 8, Step 6).
        g.setColour (djdeck::layout::colours::Secondary);
        g.drawText (formatDuration (song.lengthInSeconds), 2, 0, width - 4, height,
                    juce::Justification::centredLeft, true);
        break;

    case tonalityColumn:
        // Camelot detectado; sem deteccao = "--" (Task 8, Step 6).
        g.setColour (djdeck::layout::colours::Secondary);
        g.drawText (formatKey (song), 2, 0, width - 4, height,
                    juce::Justification::centredLeft, true);
        break;

    default: break;
    }
}

//==============================================================================
// Indicador de atividade da verificacao offline.
bool PlaylistComponent::hasActiveVerification() const
{
    for (const auto& song : songs)
        if (song.analysisStatus == "queued" || song.analysisStatus == "analyzing")
            return true;
    return false;
}

void PlaylistComponent::timerCallback()
{
    if (! hasActiveVerification())
        stopTimer();

    ++animationFrame;
    playlistTable.repaint();
}

void PlaylistComponent::drawActivityIndicator (juce::Graphics& g, int width, int height)
{
    constexpr int numDots = 8;
    const auto cx = static_cast<float> (width) - 10.0f;
    const auto cy = static_cast<float> (height) * 0.5f;
    constexpr float radius = 3.5f;
    const auto active = animationFrame % numDots;

    for (int i = 0; i < numDots; ++i)
    {
        const auto angle = juce::MathConstants<float>::twoPi * static_cast<float> (i)
                         / static_cast<float> (numDots);
        const auto x = cx + std::cos (angle) * radius;
        const auto y = cy + std::sin (angle) * radius;
        g.setColour (djdeck::layout::colours::Primary.withAlpha (i == active ? 1.0f : 0.22f));
        g.fillEllipse (x - 1.3f, y - 1.3f, 2.6f, 2.6f);
    }
}

//==============================================================================
// Rating: 5 estrelas, preenchidas em ambar (#DEAB38).
void PlaylistComponent::drawRating (juce::Graphics& g, int rating,
                                    const juce::Rectangle<int>& area)
{
    if (rating <= 0)
        return;

    constexpr int numStars = 5;
    const auto starWidth = area.getWidth() / numStars;
    const auto centreY = static_cast<float> (area.getCentreY());

    for (int i = 0; i < numStars; ++i)
    {
        const auto x = static_cast<float> (area.getX()) + i * starWidth + starWidth * 0.5f;
        const auto radius = juce::jmin (5.0f, static_cast<float> (starWidth) * 0.4f);

        // Estrela de 5 pontas, desenhada como um poligono.
        juce::Path star;
        constexpr int points = 5;

        for (int p = 0; p < points * 2; ++p)
        {
            const auto angle = juce::MathConstants<float>::halfPi
                             + static_cast<float> (p) * juce::MathConstants<float>::pi / static_cast<float> (points);
            const auto r = (p % 2 == 0) ? radius : radius * 0.45f;

            const auto px = x + std::cos (angle) * r;
            const auto py = centreY - std::sin (angle) * r;

            if (p == 0)
                star.startNewSubPath (px, py);
            else
                star.lineTo (px, py);
        }

        star.closeSubPath();

        g.setColour (i < rating ? djdeck::layout::colours::Rating : djdeck::layout::colours::Disabled);
        g.fillPath (star);
    }
}

juce::Component* PlaylistComponent::refreshComponentForCell(int /*rowNumber*/, int /*columnId*/,
                                                            bool /*rowIsSelected*/,
                                                            juce::Component* existingComponentToUpdate)
{
    return existingComponentToUpdate;
}

void PlaylistComponent::selectedRowsChanged(int lastRowSelected)
{
    juce::ignoreUnused(lastRowSelected);

    // Apenas GUARDA a seleção. NÃO carrega a faixa aqui de propósito:
    // se carregássemos nesta callback, o simples mouse-down do ARRASTE já
    // dispararia o carregamento no Deck 1, e o drop no Deck 2 carregaria de
    // novo — terminando com a mesma faixa nos dois decks.
    //
    // Carregamento acontece apenas em:
    //   - duplo-clique na linha  -> Deck 1
    //   - arrastar para um deck  -> o deck de destino
    selectedRow = playlistTable.getSelectedRow();
}

void PlaylistComponent::sortOrderChanged(int newSortColumnId, bool isForwards)
{
    // M8: antes isto ignorava a coluna e a direcao — clicar num cabecalho
    // apenas redesenava a tabela, sem ordenar nada.
    activeSortColumn = newSortColumnId;
    activeSortAscending = isForwards;

    applySortToVisibleRows();
    playlistTable.updateContent();
}

//==============================================================================
// Le os metadados do arquivo e aplica na faixa.
//
// O TagLib da titulo, artista, album, genero, BPM, key e rating — sem isso a
// biblioteca mostraria apenas o nome do arquivo.
void PlaylistComponent::readMetadataFor (Song& song)
{
    const auto metadata = metadataReader.readMetadata (song.file);

    if (metadata.isValid)
        song.applyMetadata (metadata);
}

//==============================================================================
void PlaylistComponent::buttonClicked(juce::Button* button)
{
    if (button == &addButton)
    {
        fileChooser.launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectMultipleItems,
                                [this](const juce::FileChooser& chooser)
                                {
                                    auto files = chooser.getResults();
                                    for (auto& f : files)
                                    {
                                        Song song{ f };
                                        readMetadataFor (song);
                                        song.trackId = libraryDb.upsertTrack (song);
                                        songs.add (song);
                                    }

                                    // M6: `songs` mudou, logo o mapa
                                    // "linha visivel -> indice" esta
                                    // desatualizado. `updateContent()` sozinho
                                    // redesenha o que ja estava em cache: a
                                    // faixa importada nao aparecia.
                                    rebuildVisibleRows();

                                    // Persiste a biblioteca: uma queda do app nao
                                    // deve custar a lista montada.
                                    saveLibrary();
                                });
    }
}

//==============================================================================
bool PlaylistComponent::isInterestedInFileDrag(const juce::StringArray& files)
{
    // Aceita apenas arquivos de áudio conhecidos pelo seletor.
    juce::ignoreUnused (files);
    return true;
}

void PlaylistComponent::filesDropped(const juce::StringArray& files, int /*x*/, int /*y*/)
{
    for (auto& f : files)
    {
        Song song{ juce::File(f) };
        readMetadataFor (song);
        song.trackId = libraryDb.upsertTrack (song);
        songs.add(song);
    }

    // M6: ver `buttonClicked` acima — e preciso reconstruir o mapa das
    // linhas visiveis, nao apenas redesenhar a tabela.
    rebuildVisibleRows();

    // Persiste a biblioteca no SQLite.
    saveLibrary();
}

//==============================================================================
// Drag-and-drop: descreve o que está sendo arrastado.
//
// O JUCE (ListBox::startDragAndDrop) já faz todo o trabalho mecânico do
// arraste. Este método apenas empacota o(s) arquivo(s) da(s) linha(s)
// selecionada(s) em um payload tipado, que o DeckGUI vai decodificar no
// itemDropped().
//
// Retornar var() (void) faz o JUCE cancelar o arraste, então retornamos
// apenas quando há uma faixa válida sob o cursor.
juce::var PlaylistComponent::getDragSourceDescription (const juce::SparseSet<int>& rows)
{
    if (rows.isEmpty())
        return {};

    // T13: uma selecao pode ter varias faixas. Antes so a primeira era
    // transportada, por isso arrastar 10 faixas para uma playlist inseria
    // apenas uma. Percorremos todos os intervalos da SparseSet.
    juce::Array<juce::int64> ids;
    for (int r = 0; r < rows.getNumRanges(); ++r)
    {
        const auto range = rows.getRange (r);
        for (int row = range.getStart(); row < range.getEnd(); ++row)
            if (const auto* song = songAtRow (row))
                if (song->trackId >= 0)
                    ids.add (song->trackId);
    }

    if (ids.isEmpty())
        return {};

    const auto row = rows.getRange (0).getStart();
    const auto* songPtr = songAtRow (row);
    if (songPtr == nullptr)
        return {};

    const auto& song = *songPtr;
    auto* payload = new PlaylistDragPayload (song.file, song.bpm, song.title, song.artist,
                                             song.key, song.trackId, loadActiveGrid (song.trackId),
                                             song.keyCamelot);
    payload->trackIds = ids;
    return juce::var (payload);
}

//==============================================================================
// Task 9: lê do banco a grade ATIVA da faixa (a que o deck deve desenhar).
//
// A coluna active_grid é a fonte da verdade: é o que o utilizador vê e o
// que pode ter editado. Se não houver active (faixa ainda não analisada),
// devolve uma grade inválida — o deck simplesmente não desenha grade.
BeatGrid PlaylistComponent::loadActiveGrid (juce::int64 trackId) const
{
    if (trackId < 0)
        return {};

    BeatGrid detected, active;

    if (! libraryDb.loadBeatGrids (trackId, detected, active))
        return {};

    return active;
}

//==============================================================================
void PlaylistComponent::loadSongAtRow(int row)
{
    loadSongAtRow (row, 1);
}

void PlaylistComponent::loadSongAtRow (int row, int targetDeckId)
{
    const auto* songPtr = songAtRow (row);
    if (songPtr == nullptr)
        return;

    const auto& song = *songPtr;

    // Passamos o BPM, título, artista e tom lidos pelo TagLib, para o deck
    // exibir metadados reais no cabeçalho. O trackId e a grade ATIVA do banco
    // vao juntos: e aqui que o PlaylistComponent resolve a grade, porque tem
    // o LibraryDatabase e o song.trackId.
    if (onSongSelected)
        onSongSelected (juce::URL { song.file }, song.bpm, song.title, song.artist, song.key,
                        targetDeckId, song.trackId, loadActiveGrid (song.trackId), song.keyCamelot);
}

//==============================================================================
int PlaylistComponent::indexOfFile (const juce::File& file) const
{
    const auto wanted = file.getFullPathName();

    for (int i = 0; i < songs.size(); ++i)
        if (songs.getUnchecked (i).file.getFullPathName().equalsIgnoreCase (wanted))
            return i;

    return -1;
}

void PlaylistComponent::loadSongByFile (const juce::File& file, int targetDeckId)
{
    int row = indexOfFile (file);

    // Arquivo novo: registra na biblioteca (TagLib + upsert no SQLite) e
    // reaproveita exactamente o caminho do duplo-clique dali em diante.
    if (row < 0)
    {
        filesDropped ({ file.getFullPathName() }, 0, 0);
        row = indexOfFile (file);
    }

    if (row < 0)
        return;

    playlistTable.selectRow (row, true, true);
    selectedRow = row;
    loadSongAtRow (row, targetDeckId);
}

//==============================================================================
void PlaylistComponent::mouseDoubleClick (const juce::MouseEvent& event)
{
    // Forma segura e nativa do JUCE de obter a linha sob o mouse,
    // convertendo coordenadas de tela para locais da tabela.
    const auto localPos = playlistTable.getLocalPoint (nullptr, event.getScreenPosition());
    const int row = playlistTable.getRowContainingPosition (localPos.x, localPos.y);

    if (songAtRow (row) != nullptr)
    {
        // Seleciona a linha para dar feedback visual e carrega no deck 1.
        playlistTable.selectRow (row, true, true);
        selectedRow = row;
        loadSongAtRow (row);
    }
}

//==============================================================================
const Song* PlaylistComponent::getSelectedSong() const
{
    // ATENÇÃO (JUCE 9): juce::Array::getUnchecked() e operator[] retornam o
    // elemento POR VALOR. Pegar o endereço de um deles devolveria o endereço de
    // um temporário (dangling pointer). getReference() devolve a referência real.
    return songAtRow (selectedRow);
}

//==============================================================================
// Menu de contexto da faixa (Task 8, Step 5).
//
// Botao DIREITO numa linha abre este menu. A acao opera sobre a faixa
// clicada: "Verificar" para uma faixa ainda nao verificada (not_analyzed,
// failed, cancelled) e "Verificar novamente" para uma faixa ja verificada
// (done).
void PlaylistComponent::mouseDown (const juce::MouseEvent& event)
{
    // So o botao direito abre o menu; o esquerdo e o duplo-clique ja tratam
    // da selecao e do carregamento no deck.
    if (! event.mods.isPopupMenu())
        return;

    const auto localPos = playlistTable.getLocalPoint (nullptr, event.getScreenPosition());
    const int row = playlistTable.getRowContainingPosition (localPos.x, localPos.y);

    if (songAtRow (row) == nullptr)
        return;

    // Mixxx: clicar direito DENTRO de uma selecao multipla nao pode
    // colapsar a selecao a uma so linha — o "Adicionar a playlist" tem de
    // levar todas as faixas escolhidas.
    if (! playlistTable.isRowSelected (row))
        playlistTable.selectRow (row, true, false);
    selectedRow = row;

    showVerificationMenu (row, event.getScreenPosition());
}

//==============================================================================
void PlaylistComponent::showVerificationMenu (int row, const juce::Point<int>& screenPosition)
{
    const auto* songPtr = songAtRow (row);
    if (songPtr == nullptr)
        return;

    const auto& song = *songPtr;

    // O rotulo depende do estado: uma faixa ja verificada oferece
    // "Verificar novamente".
    const bool alreadyAnalysed = song.analysisStatus == "done";

    juce::PopupMenu menu;
    menu.addItem (1, alreadyAnalysed ? "Verificar novamente" : "Verificar");

    // T12: adicionar/remover da playlist pelo menu da linha. Capturamos o
    // trackId POR VALOR — capturar o ponteiro para `songs` seria dangling se
    // a tabela recarregasse enquanto o menu esta aberto.
    const auto trackId = song.trackId;

    // T13: levar TODAS as faixas selecionadas, nao so a linha clicada
    // (comportamento do Mixxx). Capturamos IDs por valor para sobreviver a
    // um recarregamento da tabela enquanto o menu esta aberto.
    juce::Array<juce::int64> selectedTrackIds;
    const auto selectedRows = playlistTable.getSelectedRows();
    for (int i = 0; i < selectedRows.size(); ++i)
        if (const auto* s = songAtRow (selectedRows[i]))
            if (s->trackId >= 0)
                selectedTrackIds.add (s->trackId);
    if (selectedTrackIds.isEmpty() && trackId >= 0)
        selectedTrackIds.add (trackId);

    const auto playlists = libraryDb.loadPlaylists();
    if (trackId >= 0)
    {
        // O JUCE 9 nao aceita callback em addSubMenu: usamos IDs 1000+n e
        // tratamos a escolha no callback do showMenuAsync.
        juce::PopupMenu sub;
        int idx = 1;
        for (const auto& p : playlists)
            sub.addItem (1000 + idx++, p.name);
        menu.addSubMenu (juce::String::fromUTF8 (u8"Adicionar à playlist"), sub);
    }

    // Remocao da playlist. Dentro de uma playlist o destino e conhecido e o
        // item fica directo (um clique). Fora dela — vista "Biblioteca", uniao de
        // pastas ou Explorer — a faixa pode estar em varias playlists, e o menu
        // tem de perguntar DE QUAL. O plano decide isso sem a GUI.
        juce::Array<PlaylistRemovalTarget> removalTargets;
        if (trackId >= 0)
            for (const auto& p : libraryDb.loadPlaylistsForTrack (trackId))
                removalTargets.add ({ p.id, p.name });

        const auto removalPlan = planPlaylistRemoval (viewMode, activeId, removalTargets);
        constexpr int removeFromBase = 2000;   // IDs do submenu "Remover de"

        if (removalPlan.kind == RemovalMenuKind::direct)
        {
            menu.addItem (2, juce::String::fromUTF8 (u8"Remover da playlist"));
        }
        else if (removalPlan.kind == RemovalMenuKind::submenu)
        {
            // Mesma tecnica do "Adicionar a playlist": o JUCE 9 nao aceita
            // callback em addSubMenu, usamos IDs 2000+n.
            juce::PopupMenu removeSub;
            int idx = 1;
            for (const auto& target : removalPlan.submenuTargets)
                removeSub.addItem (removeFromBase + idx++, target.name);
            menu.addSubMenu (juce::String::fromUTF8 (u8"Remover da playlist"), removeSub);
        }

    // O menu aparece junto da linha clicada (com o botao direito). A area de
    // ecrã e a do rato neste momento.
    menu.showMenuAsync (juce::PopupMenu::Options()
                            .withTargetComponent (&playlistTable)
                            .withTargetScreenArea (juce::Rectangle<int> (screenPosition.x,
                                                                          screenPosition.y,
                                                                          1, 1)),
                        [this, row, playlists, trackId, selectedTrackIds,
                                                 alreadyAnalysed, playlistId = activeId,
                                                 removalTargets, removeFromBase] (int result)
                                                {
                                                    if (result == 1)
                                                        // "Verificar novamente" tem de REEXECUTAR o
                                                        // detector: sem a forca, o servico devolvia o
                                                        // resultado em cache e nada era recalculado.
                                                        submitVerificationFor (row, alreadyAnalysed);
                                                    else if (result == 2 && ! selectedTrackIds.isEmpty())
                                                    {
                                                        for (const auto id : selectedTrackIds)
                                                        {
                                                            if (! libraryDb.removeTrackFromPlaylist (playlistId, id))
                                                                juce::Logger::writeToLog ("[djdeck] falha ao remover a faixa da playlist");
                                                        }

                                                        refresh();
                                                    }
                                                    // Submenu "Remover de": remove as faixas
                                                    // SELECIONADAS da playlist escolhida — o destino
                                                    // vem do banco, que sabe onde a faixa esta.
                                                    else if (result >= removeFromBase && ! selectedTrackIds.isEmpty())
                                                    {
                                                        const int chosen = result - removeFromBase;
                                                        if (chosen > 0 && removalTargets.size() > chosen - 1)
                                                        {
                                                            const auto targetId = removalTargets[chosen - 1].playlistId;
                                                            for (const auto id : selectedTrackIds)
                                                            {
                                                                if (! libraryDb.removeTrackFromPlaylist (targetId, id))
                                                                    juce::Logger::writeToLog ("[djdeck] falha ao remover a faixa da playlist");
                                                            }

                                                            refresh();
                                                        }
                                                    }
                                                    else if (result >= 1000 && result < 2000 && ! selectedTrackIds.isEmpty())
                            {
                                const auto chosen = result - 1000;
                                if (chosen > 0 && static_cast<int> (playlists.size()) > chosen - 1)
                                {
                                    if (! libraryDb.addTracksToPlaylist (playlists[(size_t) (chosen - 1)].id,
                                                                       selectedTrackIds))
                                        juce::Logger::writeToLog ("[djdeck] falha ao adicionar as faixas a playlist");
                                }

                                refresh();
                            }
                        });
}

//==============================================================================
// Submete a faixa `row` para analise.
//
// Task 8, Step 5: SOMENTE este comando explicito atualiza o status para
// 'queued' e submete o job ao AnalysisService. A importacao e a reabertura
// nunca disparam analise.
void PlaylistComponent::submitVerificationFor (int row, bool forceReanalysis)
{
    auto* songPtr = const_cast<Song*> (songAtRow (row));
    if (songPtr == nullptr)
        return;

    auto& song = *songPtr;

    if (song.trackId < 0)
        return;

    // Status 'queued' na conexao GUI: a worker tem a sua propria conexao
    // para o mesmo ficheiro e so vera este valor depois do COMMIT.
    (void) libraryDb.updateAnalysisStatus (song.trackId, "queued", "");

    song.analysisStatus = "queued";
    song.analysisError.clear();

    playlistTable.updateContent();
    if (! isTimerRunning())
        startTimerHz (12);   // ~83 ms por quadro do indicador

    // Entrega o job ao servico: corre na worker e devolve o resultado na
    // message thread (callback instalado no construtor).
    //
    // A3: o servico PODE recusar a submissao (conexao da worker indisponivel
    // — AnalysisService::submit devolve false). Ignorar o retorno deixava a
    // faixa presa em 'queued' para sempre: o indicador girava e nada nunca
    // terminava. O estado final tem de ser 'failed' com um erro legivel, na
    // memoria E no banco (a cache e a reabertura leem o banco).
    if (! analysisService.submit (song.trackId, song.file, song.file.getFullPathName(), forceReanalysis))
    {
        song.analysisStatus = "failed";
        song.analysisError = juce::String::fromUTF8 (u8"servico de analise indisponivel");
        (void) libraryDb.updateAnalysisStatus (song.trackId, song.analysisStatus, song.analysisError);

        playlistTable.updateContent();
        if (! hasActiveVerification())
            stopTimer();
        return;
    }
}

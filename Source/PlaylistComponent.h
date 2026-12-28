#pragma once

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_core/juce_core.h>
#include <juce_events/juce_events.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>
#include "Song.h"
#include "PlaylistDragPayload.h"
#include "LibraryVisibleRows.h"
#include "TagLibReader.h"
#include "LibraryDatabase.h"
#include "AnalysisService.h"

// Componente de biblioteca/playlist.
// Exibe uma TableListBox de faixas importadas e permite arrastar uma faixa
// para um deck (drag-and-drop interno do app).
//
// NOTA: juce::Component já herda de juce::MouseListener, por isso não
// declaramos essa base aqui de novo (o compilador emitiria C4584).
class PlaylistComponent : public juce::Component,
                          public juce::TableListBoxModel,
                          public juce::Button::Listener,
                          public juce::FileDragAndDropTarget,
                          public juce::Timer
{
public:
    // Modo de visao da tabela. A biblioteca vem de `libraryDb.loadTracks()`
    // e uma vista filtra linhas sem duplicar metadados: visibleRows mapeia
    // linha visivel -> indice em `songs`.
    using ViewMode = LibraryViewMode;
    void setView (ViewMode mode, juce::int64 id = -1, const juce::File& directory = {});
    void refresh();
    [[nodiscard]] bool isShowingPlaylist (juce::int64 playlistId) const noexcept
    { return viewMode == ViewMode::playlist && activeId == playlistId; }

    // O formatManager e usado para decodificar o audio na deteccao de BPM por
    // analise, que roda na thread de fundo (nunca na thread de GUI).
    //
    // A conexao GUI do LibraryDatabase e recebida por REFERENCIA: e o
    // MainComponent que a possui (Task 8, Step 5). O AnalysisService abre uma
    // conexao SEPARADA para o mesmo ficheiro e corre na worker.
    PlaylistComponent (juce::AudioFormatManager& formatManagerToUse,
                       LibraryDatabase& guiDatabase,
                       AnalysisService& analysisServiceToUse);
    ~PlaylistComponent() override;

    void paint(juce::Graphics&) override;
    void resized() override;

    // Animação da verificação em andamento: só ativa enquanto houver
    // faixa 'queued' ou 'analyzing'; para sozinha quando a última termina.
    void timerCallback() override;

    // TableListBoxModel
    int getNumRows() override;
    void paintRowBackground(juce::Graphics&, int rowNumber, int width, int height,
                            bool rowIsSelected) override;
    void paintCell(juce::Graphics&, int rowNumber, int columnId, int width, int height,
                   bool rowIsSelected) override;
    juce::Component* refreshComponentForCell(int rowNumber, int columnId,
                                             bool rowIsSelected,
                                             juce::Component* existingComponentToUpdate) override;
    void selectedRowsChanged(int lastRowSelected) override;
    void sortOrderChanged(int newSortColumnId, bool isForwards) override;

    // TableListBoxModel - drag-and-drop.
    // O JUCE já implementa o arraste nativamente na ListBox: basta devolver
    // aqui a descrição do que está sendo arrastado. O ListBox cuida do
    // snapshot, do "ghost" e do rastreio do mouse; o DragAndDropContainer
    // (MainComponent) entrega os eventos de drop nos decks.
    juce::var getDragSourceDescription (const juce::SparseSet<int>& rows) override;
    bool mayDragToExternalWindows() const override { return false; }

    // Button::Listener
    void buttonClicked(juce::Button* button) override;

    // FileDragAndDropTarget
    bool isInterestedInFileDrag(const juce::StringArray& files) override;
    void filesDropped(const juce::StringArray& files, int /*x*/, int /*y*/) override;

    // Retorna a faixa atualmente selecionada (ou nenhuma)
    const Song* getSelectedSong() const;

    // Faixa na linha visivel `row` (nullptr se fora do intervalo).
    // Publico porque e a leitura da tabela que o utilizador ve: o numero da
    // linha, o titulo e a ordem dependem deste mapa.
    const Song* songAtRow (int row) const;

    // Callback chamado quando o usuário seleciona uma faixa para carregar em um deck.
    //
    // Parâmetros: URL, BPM, título, artista, tom musical, ID do deck alvo
    // (1 = deck 1, padrão), trackId da faixa na biblioteca (-1 se ainda não
    // persistida) e a grade de batidas ATIVA lida do banco (vazia se a faixa
    // ainda não foi analisada).
    //
    // Task 9: a grade e os picos persistidos são lidos pelo PlaylistComponent
    // (que tem o LibraryDatabase e o song.trackId) e entregues JÁ RESOLVIDOS
    // — assim o MainComponent não precisa de saber do banco.
    std::function<void(juce::URL, double, const juce::String&, const juce::String&,
                       const juce::String&, int, juce::int64, const BeatGrid&,
                       const juce::String&)> onSongSelected;

    // Carrega a faixa de um indice (usado no duplo-clique)
    void loadSongAtRow(int row);

    // Carrega um arquivo do sistema (arraste do Explorer) no deck indicado.
    // O arquivo e registrado na biblioteca se ainda nao estiver, e a grade
    // ativa e lida do banco da MESMA forma do duplo-clique — sem isso o drop
    // externo tocava a faixa com BPM/TagLib mas SEM barras de beat.
    void loadSongByFile (const juce::File& file, int targetDeckId);

    // Submete a faixa da linha `row` para analise: atualiza o status para
    // 'queued' e entrega o job ao AnalysisService. `forceReanalysis` ignora
    // o resultado em cache (e' o que "Verificar novamente" faz).
    // Publico por testabilidade (A3): o caminho "Verificar" do menu de
    // contexto e interativo, e o teste exercita a funcao directamente.
    void submitVerificationFor (int row, bool forceReanalysis = false);

    // MouseListener - duplo-clique numa linha carrega a faixa no deck 1
    void mouseDoubleClick (const juce::MouseEvent& event) override;

    // MouseListener - botao direito numa linha abre o menu de verificacao
    // (Task 8, Step 5).
    void mouseDown (const juce::MouseEvent& event) override;

private:
    juce::AudioFormatManager& formatManager;

    // Conexao GUI do banco (propriedade do MainComponent).
    LibraryDatabase& libraryDb;

    // A1: so e seguro deixar `replaceTracks` remover linhas do banco quando
    // a leitura anterior realmente completou. Uma leitura falha devolve um
    // array vazio que, sem este guard, apagaria toda a biblioteca no fechamento.
    bool libraryReadSucceeded = false;

    // Servico de analise offline (Task 8).
    AnalysisService& analysisService;

    // Rating: 5 estrelas preenchidas, em ambar.
    void drawRating (juce::Graphics& g, int rating, const juce::Rectangle<int>& area);

    // Le os metadados do arquivo com o TagLib e aplica na faixa.
    void readMetadataFor (Song& song);

    // Task 9: lê do banco a grade ATIVA da faixa (vazia se não houver).
    BeatGrid loadActiveGrid (juce::int64 trackId) const;

    // Abre o menu de contexto da faixa na linha `row` e executa a acao
    // escolhida (Task 8, Step 5).
    void showVerificationMenu (int row, const juce::Point<int>& screenPosition);

    // (declarado como publico acima: `submitVerificationFor`)

    // Verdadeiro enquanto alguma faixa esta enfileirada ou em analise.
    bool hasActiveVerification() const;

    // Desenha o indicador de atividade (pontos giratorios) na coluna de BPM.
    void drawActivityIndicator (juce::Graphics& g, int width, int height);

    // Indice da faixa pelo caminho do arquivo (-1 se ausente). Comparacao
    // case-insensitive: no Windows o Explorer pode mudar apenas a caixa.
    int indexOfFile (const juce::File& file) const;

    // Carrega a linha `row` no deck `targetDeckId`.
    void loadSongAtRow (int row, int targetDeckId);

    // Carrega a biblioteca persistida do disco.
    void loadLibrary();

    // Reconstrói o mapa linha visível -> índice em `songs` conforme a vista.
    void rebuildVisibleRows();

    // M8: ordenacao ativa. A ordenacao e aplicada sobre `visibleRows` (a
    // ordem que o utilizador ve), nao sobre `songs` (a ordem persistida) —
    // assim a ordem guardada de uma playlist nao e destruida por um clique
    // num cabecalho.
    int activeSortColumn = -1;
    bool activeSortAscending = true;

    // Aplica a ordenacao ativa a `visibleRows`. E chamado no fim de
    // `rebuildVisibleRows()`, para a ordenacao sobreviver a uma atualizacao
    // da lista.
    void applySortToVisibleRows();

    // (declarado como publico acima: `songAtRow`)

    // Grava a biblioteca no disco.
    void saveLibrary();

    juce::TableListBox playlistTable;
    juce::TextButton addButton{ "Adicionar faixa" };

    juce::Array<Song> songs;
    juce::Array<int> visibleRows;     // linha visível -> índice em `songs`
    ViewMode viewMode = ViewMode::all;
    juce::int64 activeId = -1;        // id de playlist/pasta conforme o modo
    juce::File activeDirectory;       // usado no modo path
    int selectedRow = -1;
    int animationFrame = 0;   // fase do indicador de atividade

    // Leitor de metadados (TagLib). Compartilhado entre as faixas.
    TagLibReader metadataReader;

    juce::FileChooser fileChooser{ juce::String::fromUTF8 (u8"Selecione arquivos de áudio"),
                                   juce::File(),
                                   "*.wav;*.aiff;*.flac;*.ogg;*.mp3" };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PlaylistComponent)
};

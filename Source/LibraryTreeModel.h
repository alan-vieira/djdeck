#pragma once

#include <functional>

#include <juce_gui_basics/juce_gui_basics.h>

//==============================================================================
// No da arvore de navegacao da biblioteca.
//
// Deriva de juce::TreeViewItem. NOTA: o metodo de desenho chama-se
// `paintItem`, nao `paintTreeItem`.
//
// O TreeView NAO tem posse do root — quem o cria precisa guarda-lo como
// member.
//
// Ver docs/DOCUMENTACAO_LAYOUT_UI.md §8.2.
class LibraryTreeModel : public juce::TreeViewItem,
                         public juce::ChangeListener
{
public:
    enum class NodeType
    {
        collection,
        playlists,
        playlistFolder,
        playlist,
        explorer,
        diskFolder,
        devices,
        histories,
        recordings
    };

    LibraryTreeModel (const juce::String& nameToUse, NodeType typeToUse,
                      juce::int64 databaseIdToUse = -1,
                      const juce::File& directoryToUse = {},
                      juce::TimeSliceThread* threadToUse = nullptr);
    ~LibraryTreeModel() override;

    void paintItem (juce::Graphics& g, int width, int height) override;
    void itemClicked (const juce::MouseEvent& event) override;

    // Explorer assincrono (T8).
    void itemOpennessChanged (bool isNowOpen) override;
    void changeListenerCallback (juce::ChangeBroadcaster*) override;

    // Alias usado no plano; delega para changeListenerCallback.
    void changeListCallback();

    // Largura real do contentor da arvore: o TreeView do JUCE passa uma
    // largura de linha curta ao paintItem (a linha e' pintada dentro de um
    // wrapper), o que truncava "Collection" a ~50px. Quando definido, o
    // paintItem usa o maximo desta largura com a recebida.
    std::function<int ()> widthProvider;

    // TreeViewItem exige esta implementacao: sem ela a classe fica
    // abstrata e nao pode ser instanciada. NAO e const — a assinatura da
    // base e `virtual bool mightContainSubItems() = 0`.
    bool mightContainSubItems() override;

    juce::String getTitle() const { return title; }
    NodeType getNodeType() const { return nodeType; }

    // -1 para nos que nao correspondem a um registro do banco.
    juce::int64 getDatabaseId() const noexcept { return databaseId; }

    // Pasta onde a playlist mora hoje (0 = raiz). So' valido nos nos
    // `playlist`; serve o menu "mover para pasta" para excluir o destino
    // onde a playlist ja esta'.
    juce::int64 getFolderId() const noexcept { return folderId; }
    void setFolderId (juce::int64 id) noexcept { folderId = id; }

    // Valido nos nos do Explorer; vazio nos restantes.
    juce::File getDirectory() const { return directory; }

    // Devices/Histories/Recordings sao inertes: nao recebem selecao.
    bool isSelectable() const noexcept;

    // Notificado quando o usuario clica num no selecionavel.
    std::function<void (LibraryTreeModel*)> onSelected;

    // Arrastar faixas da tabela para uma playlist (implementado em T11).
    std::function<void (LibraryTreeModel*, const juce::Array<juce::int64>&)> onTracksDropped;

    // Botao direito sobre o no (implementado em T10).
    std::function<void (LibraryTreeModel*, const juce::Point<int>&)> onContextMenu;

    // TreeViewItem drag target (T11). A assinatura de itemDropped e' a do
    // TreeViewItem (com insertIndex) — e' essa que o TreeView chama.
    bool isInterestedInDragSource (const juce::DragAndDropTarget::SourceDetails& details) override;
    void itemDropped (const juce::DragAndDropTarget::SourceDetails& details, int insertIndex) override;

private:
    juce::String title;
    NodeType nodeType;
    juce::int64 databaseId = -1;
    juce::int64 folderId = 0;
    juce::File directory;
    juce::TimeSliceThread* threadToUse = nullptr;

    // O scanner de disco e criado em T8, quando a pasta e aberta.
    std::unique_ptr<juce::DirectoryContentsList> directoryList;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LibraryTreeModel)
};

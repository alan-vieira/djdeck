#include "LibraryComponent.h"
#include "LayoutConfig.hpp"
#include "PlaylistRecords.h"

#include <functional>

namespace
{
// Procura a pasta de playlists com o id `id` dentro da subarvore `node`.
// Funcao livre (e nao lambda) porque a recursao a captura implicitamente —
// uma lambda que se chama a si propria sem captura nao compila (C3493).
LibraryTreeModel* findFolderNode (LibraryTreeModel* node, juce::int64 id)
{
    if (node == nullptr)
        return nullptr;

    if (node->getNodeType() == LibraryTreeModel::NodeType::playlistFolder
        && node->getDatabaseId() == id)
        return node;

    for (int i = 0; i < node->getNumSubItems(); ++i)
        if (auto* found = findFolderNode (dynamic_cast<LibraryTreeModel*> (node->getSubItem (i)), id))
            return found;

    return nullptr;
}
// Adiciona recursivamente as pastas cujo pai e' `parentId`.
void addFolderChildren (LibraryTreeModel* parent, juce::int64 parentId,
                        const juce::Array<PlaylistFolderRecord>& folders)
{
    for (const auto& folder : folders)
    {
        if (folder.parentId != parentId)
            continue;
        auto* node = new LibraryTreeModel (folder.name,
                                           LibraryTreeModel::NodeType::playlistFolder,
                                           folder.id);
        parent->addSubItem (node);
        addFolderChildren (node, folder.id, folders);
    }
}
} // namespace

//==============================================================================
LibraryComponent::LibraryComponent (juce::AudioFormatManager& formatManagerToUse,
                                    LibraryDatabase& guiDatabaseToUse,
                                    AnalysisService& analysisServiceToUse)
    : formatManager (formatManagerToUse),
      guiDatabase (guiDatabaseToUse),
      trackList (std::make_unique<PlaylistComponent> (formatManager, guiDatabase,
                                                     analysisServiceToUse))
{
    addAndMakeVisible (treeView);
    addAndMakeVisible (*trackList);

    treeView.setRootItemVisible (true);
    treeView.setIndentSize (14);

    directoryThread.startThread();
    buildTree();
}

LibraryComponent::~LibraryComponent()
{
    // Ordem de destruicao (T8): o TreeView tem de soltar os nos ANTES de a
    // thread de scanner ser parada. Inverter isto e' use-after-free.
    treeView.setRootItem (nullptr);   // 1. desliga a arvore
    treeRoot.reset();                  // 2. nos soltam os DirectoryContentsList
    directoryThread.stopThread (2000); // 3. thread por ultimo
}

//==============================================================================
void LibraryComponent::buildTree()
{
    auto root = std::make_unique<LibraryTreeModel> ("Collection", LibraryTreeModel::NodeType::collection);

    //--------------------------------------------------------------------------
    // Playlists — pastas e playlists reais do banco (T7).
    auto playlists = std::make_unique<LibraryTreeModel> ("Playlists",
                                                         LibraryTreeModel::NodeType::playlists);

    const auto folders = guiDatabase.loadFolderTree();

    // Monta as pastas recursivamente: um no por registro, ligado ao pai pelo
    // parentId. parentId == 0 significa filha direta de "Playlists".
    addFolderChildren (playlists.get(), 0, folders);

    for (const auto& playlist : guiDatabase.loadPlaylists())
    {
        LibraryTreeModel* parent = playlists.get();
        if (playlist.folderId > 0)
        {
            // Procura a pasta pelo id (a arvore ja' esta montada).
            parent = findFolderNode (playlists.get(), playlist.folderId);
            if (parent == nullptr)
                parent = playlists.get();
        }
        parent->addSubItem (new LibraryTreeModel (playlist.name,
                                                  LibraryTreeModel::NodeType::playlist,
                                                  playlist.id));
    }

    root->addSubItem (playlists.release());

    //--------------------------------------------------------------------------
    // Explorer — nos de disco. A leitura e assincrona: um DirectoryContentsList
    // por pasta aberta, todos partilhando `directoryThread`.
    auto* explorer = new LibraryTreeModel ("Explorer", LibraryTreeModel::NodeType::explorer);

    const auto musicDir = juce::File::getSpecialLocation (juce::File::userMusicDirectory);
    explorer->addSubItem (new LibraryTreeModel (juce::String::fromUTF8 (u8"Músicas"),
                                                LibraryTreeModel::NodeType::diskFolder,
                                                -1, musicDir, &directoryThread));

    juce::Array<juce::File> roots;
    juce::File::findFileSystemRoots (roots);
    for (const auto& diskRoot : roots)
        explorer->addSubItem (new LibraryTreeModel (diskRoot.getFileName(),
                                                    LibraryTreeModel::NodeType::diskFolder,
                                                    -1, diskRoot, &directoryThread));

    root->addSubItem (explorer);

    // Nos inertes: nao selecionaveis, texto apagado (decisao v1.1).
    root->addSubItem (new LibraryTreeModel ("Devices", LibraryTreeModel::NodeType::devices));
    root->addSubItem (new LibraryTreeModel ("Histories", LibraryTreeModel::NodeType::histories));
    root->addSubItem (new LibraryTreeModel ("Recordings", LibraryTreeModel::NodeType::recordings));

    wireAll (root.get());
    treeView.setRootItem (root.get());

    // O TreeView nao tem posse do root — guardamos como member.
    treeRoot = std::move (root);
}

//==============================================================================
// Ligacao selecao -> tabela (T9). O criterio e uniforme: no com conteudo
// muda a vista; no sem implementacao nao e selecionavel.
void LibraryComponent::onTreeSelected (LibraryTreeModel* node)
{
    if (node == nullptr || ! node->isSelectable())
        return;

    switch (node->getNodeType())
    {
        case LibraryTreeModel::NodeType::collection:
            trackList->setView (PlaylistComponent::ViewMode::all);
            break;
        case LibraryTreeModel::NodeType::playlist:
            trackList->setView (PlaylistComponent::ViewMode::playlist,
                                node->getDatabaseId());
            break;
        case LibraryTreeModel::NodeType::playlistFolder:
            trackList->setView (PlaylistComponent::ViewMode::playlistFolderUnion,
                                node->getDatabaseId());
            break;
        case LibraryTreeModel::NodeType::diskFolder:
            trackList->setView (PlaylistComponent::ViewMode::path, -1,
                                node->getDirectory());
            break;
        default:
            // Playlists, Explorer, Devices, Histories, Recordings:
            // nao alteram a tabela.
            break;
    }
}

void LibraryComponent::wireAll (LibraryTreeModel* node)
{
    if (node == nullptr)
        return;

    node->onSelected = [this] (LibraryTreeModel* selected) { onTreeSelected (selected); };

    for (int i = 0; i < node->getNumSubItems(); ++i)
        wireAll (dynamic_cast<LibraryTreeModel*> (node->getSubItem (i)));
}

//==============================================================================
void LibraryComponent::paint (juce::Graphics& g)
{
    g.fillAll (djdeck::layout::colours::Background);
}

//==============================================================================
void LibraryComponent::resized()
{
    // Divisao de largura EXATA do Figma (no "arvore": x=0, w=249; no
    // "biblioteca de faixas": x=249, w=1203) — e a mesma do prototipo HTML
    // (.folder-tree { width: 249px; flex-shrink: 0 }).
    //
    // Antes o StretchableLayoutManager recebia (min=100, max=400,
    // preferred=0.25): o "0.25" e um valor ABSOLUTO em pixels (proporcao
    // exige sinal negativo), entao a arvore colapsava no minimo de 100 px
    // e a lista comecava em x=100, 149 px antes da posicao do Figma.
    const auto treeWidth = juce::jmin (djdeck::layout::figmaNodelibraryTree::widthPx, getWidth());

    treeView.setBounds (0, 0, treeWidth, getHeight());
    trackList->setBounds (treeWidth, 0, getWidth() - treeWidth, getHeight());
}

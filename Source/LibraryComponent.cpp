#include "LibraryComponent.h"
#include "RegionLayouts.h"
#include "ResponsiveLayout.h"
#include "LayoutConfig.hpp"
#include "MockColors.h"
#include "PlaylistMoveMenu.h"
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
    // Playlists — pastas e playlists reais do banco (T7/T10).
    playlistsNode = new LibraryTreeModel ("Playlists", LibraryTreeModel::NodeType::playlists);
    root->addSubItem (playlistsNode);
    rebuildPlaylistTree();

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

    // Fase 6: a sidebar mostra os nos expandidos (Collection, Playlists,
    // Recordings...) como no sandbox, com a paleta do mock 11. O JUCE 9
    // so expoe setOpen/setOpenness por item: abrimos recursivamente nos
    // sub-itens (nao ha expandAll nem setOpenRecursively).
    {
        std::function<void (LibraryTreeModel*)> openRec = [&] (LibraryTreeModel* n)
        {
            n->setOpen (true);
            for (int i = 0; i < n->getNumSubItems (); ++i)
                if (auto* child = dynamic_cast<LibraryTreeModel*> (n->getSubItem (i)))
                    openRec (child);
        };
        openRec (root.get ());
    }
    treeView.setColour (juce::TreeView::backgroundColourId, mock::sidebarBackground);
    treeView.setColour (juce::TreeView::oddItemsColourId, mock::sidebarBackground);
    treeView.setColour (juce::TreeView::evenItemsColourId, mock::sidebarBackground);
    treeView.setColour (juce::TreeView::selectedItemBackgroundColourId, mock::trackRowSelected);
    treeView.setColour (juce::TreeView::linesColourId, mock::trackRowBorder);

    // O TreeView nao tem posse do root — guardamos como member.
    treeRoot = std::move (root);

    // JUCE 9 nao tem updateContent(): reassinalar o root reconstrui a lista
    // de linhas (e os wrappers de clip) com o estado de expansao acima.
    treeView.setRootItem (treeView.getRootItem ());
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

    // Fase 6: o paintItem usa esta largura real para nao truncar os nos.
    node->widthProvider = [this] { return treeView.getWidth (); };

    node->onSelected = [this] (LibraryTreeModel* selected) { onTreeSelected (selected); };
    node->onContextMenu = [this] (LibraryTreeModel* n, const juce::Point<int>& p) { onTreeContextMenu (n, p); };
    node->onTracksDropped = [this] (LibraryTreeModel* n, const juce::Array<juce::int64>& ids)
    {
        if (n == nullptr || n->getNodeType() != LibraryTreeModel::NodeType::playlist)
            return;
        const auto playlistId = n->getDatabaseId();
        if (! guiDatabase.addTracksToPlaylist (playlistId, ids))
            juce::Logger::writeToLog ("[djdeck] falha ao adicionar faixas: " + guiDatabase.getLastError());
        if (trackList->isShowingPlaylist (playlistId))
            trackList->refresh();
    };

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
    // Layout desktop (design 1440x900, decisao 2026-12-22): a sidebar da
    // biblioteca e' FIXA em 218 px (djdeck::layout::treeWidthPx, gerado de
    // Source/layout.json); a tracklist e' o resto (flex). Ja nao existe
    // modo estreito (threshold 1200 px) no layout novo.
    //
    // Flex Box horizontal: arvore (largura fixa) | tabela (flex: 1).
    auto libBounds = getLocalBounds();
    const auto treeWidth = djdeck::layout::treeWidthPx;

    auto treeArea = libBounds.removeFromLeft (treeWidth);
    treeView.setBounds (treeArea);
    trackList->setBounds (libBounds);

}


//==============================================================================
// T10: menu de contexto na arvore. Fronteira de seguranca — nenhuma destas
// acoes toca ficheiros de audio no disco; excluir e so um registro virtual.
void LibraryComponent::rebuildPlaylistTree()
{
    if (playlistsNode == nullptr)
        return;

    playlistsNode->clearSubItems();

    const auto folders = guiDatabase.loadFolderTree();
    juce::HashMap<juce::int64, LibraryTreeModel*> byId;

    // loadFolderTree devolve ORDER BY id; um filho tem sempre id maior que
    // o pai, por isso esta ordem garante que o pai ja existe no mapa.
    for (const auto& folder : folders)
    {
        auto* node = new LibraryTreeModel (folder.name,
                                           LibraryTreeModel::NodeType::playlistFolder,
                                           folder.id);
        wireAll (node);
        byId.set (folder.id, node);

        if (folder.parentId == 0)
            playlistsNode->addSubItem (node);
        else if (auto* parent = byId[folder.parentId])
            parent->addSubItem (node);
        else
            playlistsNode->addSubItem (node);
    }

    for (const auto& playlist : guiDatabase.loadPlaylists())
    {
        auto* node = new LibraryTreeModel (playlist.name,
                                           LibraryTreeModel::NodeType::playlist,
                                           playlist.id);
        node->setFolderId (playlist.folderId);   // pasta onde a playlist mora
        wireAll (node);

        auto* parent = (playlist.folderId > 0) ? byId[playlist.folderId] : nullptr;
        if (parent == nullptr)
            parent = playlistsNode;
        parent->addSubItem (node);
    }

    treeView.repaint();
}

void LibraryComponent::promptForName (const juce::String& title,
                                      const juce::String& initialValue,
                                      std::function<void (const juce::String&)> onAccept)
{
    auto* window = new juce::AlertWindow (title, {}, juce::MessageBoxIconType::QuestionIcon);
    window->addTextEditor ("name", initialValue, juce::String::fromUTF8 (u8"Nome"));

    window->addButton (juce::String::fromUTF8 (u8"OK"), 1, juce::KeyPress (juce::KeyPress::returnKey));
    window->addButton (juce::String::fromUTF8 (u8"Cancelar"), 0, juce::KeyPress (juce::KeyPress::escapeKey));

    window->enterModalState (true,
        juce::ModalCallbackFunction::create ([window, onAccept] (int result)
        {
            if (result == 1)
            {
                const auto name = window->getTextEditorContents ("name").trim();
                if (name.isNotEmpty())
                    onAccept (name);
            }
            delete window;
        }), true);
}

void LibraryComponent::onTreeContextMenu (LibraryTreeModel* node, const juce::Point<int>& pos)
{
    if (node == nullptr)
        return;

    juce::PopupMenu menu;
    const auto type = node->getNodeType();
    constexpr int newFolderId = 1, newPlaylistId = 2, renameId = 3, deleteId = 4;
    constexpr int moveBase = 3000;   // IDs do submenu "Mover para pasta" (3000+n,
                                   // distintos dos 1000+n do menu da tabela)

    // Plano do "mover": a raiz e cada pasta, EXCEPTO a actual. Vazio quando
    // nao ha destino diferente — e a logica e' pura (PlaylistMoveMenu.h).
    juce::Array<MoveTarget> moveTargets;
    juce::int64 currentFolderId = 0;
    if (type == LibraryTreeModel::NodeType::playlist)
    {
        currentFolderId = node->getFolderId();
        for (const auto& f : guiDatabase.loadFolderTree())
            moveTargets.add ({ f.id, f.name });
    }

    const auto movePlan = planPlaylistMove (moveTargets, currentFolderId);

    if (type == LibraryTreeModel::NodeType::playlists
        || type == LibraryTreeModel::NodeType::playlistFolder)
    {
        menu.addItem (newFolderId, juce::String::fromUTF8 (u8"Nova pasta…"));
        menu.addItem (newPlaylistId, juce::String::fromUTF8 (u8"Nova playlist…"));
        if (type == LibraryTreeModel::NodeType::playlistFolder)
        {
            menu.addItem (renameId, juce::String::fromUTF8 (u8"Renomear…"));
            menu.addItem (deleteId, juce::String::fromUTF8 (u8"Excluir"));
        }
    }
    else if (type == LibraryTreeModel::NodeType::playlist)
    {
        menu.addItem (renameId, juce::String::fromUTF8 (u8"Renomear…"));

        // Mesma tecnica do "Adicionar a playlist": o JUCE 9 nao aceita
        // callback em addSubMenu, usamos IDs 1000+n.
        if (movePlan.kind == MoveMenuKind::submenu)
        {
            juce::PopupMenu moveSub;
            int idx = 1;
            for (const auto& target : movePlan.targets)
                moveSub.addItem (moveBase + idx++, target.name);
            menu.addSubMenu (juce::String::fromUTF8 (u8"Mover para pasta…"), moveSub);
        }

        menu.addItem (deleteId, juce::String::fromUTF8 (u8"Excluir"));
    }
    else
        return;

    menu.showMenuAsync (
        juce::PopupMenu::Options().withTargetScreenArea (juce::Rectangle<int> (pos, { 1, 1 })),
        [this, node, type, movePlan, moveBase] (int result)
        {
            const auto id = node->getDatabaseId();

            if (result == 1) // nova pasta dentro do no (ou raiz)
            {
                const auto parentId = (type == LibraryTreeModel::NodeType::playlistFolder) ? id : 0;
                promptForName (juce::String::fromUTF8 (u8"Nova pasta"), {},
                    [this, parentId] (const juce::String& name)
                    {
                        if (guiDatabase.createFolder (name, parentId) > 0)
                        {
                            rebuildPlaylistTree();
                            treeView.repaint();
                        }
                    });
            }
            else if (result == 2) // nova playlist dentro do no (ou raiz)
            {
                const auto folderId = (type == LibraryTreeModel::NodeType::playlistFolder) ? id : 0;
                promptForName (juce::String::fromUTF8 (u8"Nova playlist"), {},
                    [this, folderId] (const juce::String& name)
                    {
                        if (guiDatabase.createPlaylist (name, folderId) > 0)
                        {
                            rebuildPlaylistTree();
                            trackList->refresh();
                        }
                    });
            }
            else if (result == 3) // renomear
            {
                promptForName (juce::String::fromUTF8 (u8"Renomear"), node->getTitle(),
                    [this, node, type, id] (const juce::String& name)
                    {
                        const bool ok = (type == LibraryTreeModel::NodeType::playlist)
                                      ? guiDatabase.renamePlaylist (id, name)
                                      : guiDatabase.renameFolder (id, name);
                        if (ok)
                        {
                            rebuildPlaylistTree();
                            trackList->refresh();
                        }
                    });
            }
            // Mover para pasta: submenu "Mover para pasta…" (IDs 1000+n). O destino
            // vem do plano, que exclui a pasta onde a playlist ja esta'.
            else if (result >= moveBase && movePlan.kind == MoveMenuKind::submenu)
            {
                const int chosen = result - moveBase;
                if (chosen > 0 && movePlan.targets.size() > chosen - 1)
                {
                    const auto targetId = movePlan.targets[chosen - 1].folderId;
                    if (guiDatabase.movePlaylist (id, targetId))
                    {
                        rebuildPlaylistTree();
                        trackList->refresh();
                    }
                    else
                        juce::Logger::writeToLog ("[djdeck] falha ao mover a playlist: "
                                                 + guiDatabase.getLastError());
                }
            }
            else if (result == 4) // excluir — so registro virtual
            {
                const auto options = juce::MessageBoxOptions()
                       .withTitle (juce::String::fromUTF8 (u8"Excluir"))
                       .withMessage (juce::String::fromUTF8 (u8"Excluir apenas o registro virtual? Os arquivos de audio nao serao tocados."))
                       .withButton (juce::String::fromUTF8 (u8"Cancelar"), 0)
                       .withButton (juce::String::fromUTF8 (u8"Excluir"), 1);
                juce::AlertWindow::showAsync (options, [this, type, id] (int answer)
                {
                    if (answer != 1)
                        return;
                    const bool ok = (type == LibraryTreeModel::NodeType::playlist)
                                  ? guiDatabase.deletePlaylist (id)
                                  : guiDatabase.deleteFolder (id);
                    if (ok)
                    {
                        rebuildPlaylistTree();
                        trackList->refresh();
                    }
                });
            }
        });
}

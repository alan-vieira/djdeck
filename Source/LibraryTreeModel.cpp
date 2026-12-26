#include "LibraryTreeModel.h"
#include "LayoutConfig.hpp"
#include "PlaylistDragPayload.h"

#include <juce_gui_basics/juce_gui_basics.h>

//==============================================================================
LibraryTreeModel::LibraryTreeModel (const juce::String& nameToUse, NodeType typeToUse,
                                    juce::int64 databaseIdToUse, const juce::File& directoryToUse,
                                    juce::TimeSliceThread* threadToUseIn)
    : title (nameToUse),
      nodeType (typeToUse),
      databaseId (databaseIdToUse),
      directory (directoryToUse),
      threadToUse (threadToUseIn)
{
}

LibraryTreeModel::~LibraryTreeModel()
{
    // Ordem de destruicao (T8): o scanner e descartado ANTES da thread ser
    // parada pelo dono (LibraryComponent). Nunca inverter.
    directoryList.reset();
}

//==============================================================================
bool LibraryTreeModel::isSelectable() const noexcept
{
    switch (nodeType)
    {
        case NodeType::devices:
        case NodeType::histories:
        case NodeType::recordings:
            return false;
        default:
            return true;
    }
}

bool LibraryTreeModel::mightContainSubItems()
{
    switch (nodeType)
    {
        case NodeType::collection:
        case NodeType::playlists:
        case NodeType::playlistFolder:
        case NodeType::explorer:
        case NodeType::diskFolder:
            return true;
        default:
            return false;
    }
}

//==============================================================================
void LibraryTreeModel::paintItem (juce::Graphics& g, int width, int height)
{
    // TreeViewItem NAO e um Component: nao tem getLocalBounds(). A area vem
    // nos parametros da propria funcao. O TreeView passa uma largura curta
    // (wrapper da linha); o widthProvider traz a largura real do contentor
    // para o texto nao truncar (Fase 6).
    const int effW = widthProvider != nullptr
                         ? juce::jmax (width, widthProvider () - 32)
                         : width;
    juce::Rectangle<float> area (0.0f, 0.0f,
                                 static_cast<float> (effW),
                                 static_cast<float> (height));

    // Icone, desenhado como um quadrado colorido com o tipo do no.
    constexpr float iconSize = 10.0f;
    const auto iconY = (area.getHeight() - iconSize) * 0.5f;

    juce::Colour iconColour = djdeck::layout::colours::Tertiary;

    switch (nodeType)
    {
        case NodeType::collection:      iconColour = djdeck::layout::colours::Accent;   break;
        case NodeType::playlists:       iconColour = djdeck::layout::colours::Loop;     break;
        case NodeType::playlistFolder:  iconColour = djdeck::layout::colours::Loop;     break;
        case NodeType::playlist:        iconColour = djdeck::layout::colours::Accent;   break;
        case NodeType::explorer:        iconColour = djdeck::layout::colours::Tertiary; break;
        case NodeType::diskFolder:      iconColour = djdeck::layout::colours::Tertiary; break;
        case NodeType::devices:         iconColour = djdeck::layout::colours::Tertiary; break;
        case NodeType::histories:       iconColour = djdeck::layout::colours::Tertiary; break;
        case NodeType::recordings:      iconColour = djdeck::layout::colours::Cue;      break;
    }

    g.setColour (iconColour);
    g.fillRoundedRectangle (area.getX(), iconY, iconSize, iconSize, 2.0f);

    // Texto do no. Nos inertes (Devices/Histories/Recordings) ficam com
    // texto apagado: e um estado visual, nao um "clicar e nada acontece".
    g.setFont (juce::Font (juce::FontOptions (djdeck::layout::typography::fontFamily,
                                              static_cast<float> (djdeck::layout::typography::libraryRowSizePx),
                                              juce::Font::plain)));
    auto textColour = isSelected() ? djdeck::layout::colours::Primary
                                   : djdeck::layout::colours::Secondary;
    if (! isSelectable())
        textColour = textColour.withAlpha (0.5f);
    g.setColour (textColour);

    // Rectangle::removeFromLeft devolve a FAIXA REMOVIDA e encolhe `area`.
    // Usar o valor devolvido desenhava o texto num rect de ~12px sobre o
    // icone — a arvore parecia vazia. O texto vai no RESTANTE de `area`.
    area.removeFromLeft (iconSize + 6.0f);
    g.drawText (title, area.withTrimmedRight (4.0f),
                juce::Justification::centredLeft, true);

    // Realce de drag sobre uma playlist implementado em T11.
}

//==============================================================================
void LibraryTreeModel::itemClicked (const juce::MouseEvent& event)
{
    if (! isSelectable())
        return;

    if (event.mods.isRightButtonDown())
    {
        if (onContextMenu != nullptr)
            onContextMenu (this, event.getScreenPosition());
        return;
    }

    if (onSelected != nullptr)
        onSelected (this);
}

//==============================================================================
// T11: destino de drag da tabela -> playlist. O payload e TIPADO (nao uma
// String crua): texto externo arrastado para a arvore e ignorado.
bool LibraryTreeModel::isInterestedInDragSource (const juce::DragAndDropTarget::SourceDetails& details)
{
    return nodeType == NodeType::playlist && PlaylistDragPayload::isPayload (details.description);
}

void LibraryTreeModel::itemDropped (const juce::DragAndDropTarget::SourceDetails& details, int /*insertIndex*/)
{
    if (! isInterestedInDragSource (details))
        return;

    juce::Array<juce::int64> ids;
    if (auto* payload = PlaylistDragPayload::getFrom (details.description))
    {
        if (! payload->trackIds.isEmpty())
            ids = payload->trackIds;
        else if (payload->trackId >= 0)
            ids.add (payload->trackId);
    }

    if (ids.isEmpty() || onTracksDropped == nullptr)
        return;

    onTracksDropped (this, ids);
}



//==============================================================================
// Explorer assincrono (T8). Um DirectoryContentsList por pasta aberta, todos
// partilhando a TimeSliceThread do LibraryComponent. A callback do JUCE e
// entregue na message thread, por isso atualizar o TreeView e seguro.
void LibraryTreeModel::itemOpennessChanged (bool isNowOpen)
{
    if (nodeType != NodeType::diskFolder || threadToUse == nullptr)
        return;

    if (isNowOpen)
    {
        if (directoryList == nullptr)
        {
            directoryList = std::make_unique<juce::DirectoryContentsList> (nullptr, *threadToUse);
            directoryList->addChangeListener (this);
        }
        directoryList->setDirectory (directory, true, false); // so diretorios, sem filtro
    }
    else if (directoryList != nullptr)
    {
        // Colapso descarta o scanner; reexpandir revarre. Aceitavel e evita
        // acumular um list por cada pasta que ja foi aberta.
        directoryList->removeChangeListener (this);
        directoryList->clear();
        directoryList.reset();
    }
}

void LibraryTreeModel::changeListenerCallback (juce::ChangeBroadcaster*)
{
    changeListCallback();
}

void LibraryTreeModel::changeListCallback()
{
    if (directoryList == nullptr)
        return;

    clearSubItems();

    juce::DirectoryContentsList::FileInfo info;
    for (int i = 0; i < directoryList->getNumFiles(); ++i)
    {
        if (! directoryList->getFileInfo (i, info) || ! info.isDirectory)
            continue;

        addSubItem (new LibraryTreeModel (info.filename,
                                          NodeType::diskFolder,
                                          -1,
                                          directory.getChildFile (info.filename),
                                          threadToUse));
    }
}

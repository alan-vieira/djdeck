#include "LibraryTreeModel.h"
#include "LayoutConfig.hpp"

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
    // nos parametros da propria funcao.
    juce::Rectangle<float> area (0.0f, 0.0f,
                                 static_cast<float> (width),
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
    g.setFont (juce::Font (juce::FontOptions (13.0f)));
    auto textColour = isSelected() ? djdeck::layout::colours::Primary
                                   : djdeck::layout::colours::Secondary;
    if (! isSelectable())
        textColour = textColour.withAlpha (0.5f);
    g.setColour (textColour);

    // removeFromLeft devolve um Rectangle<float>; drawText aceita essa forma.
    g.drawText (title,
                area.removeFromLeft (iconSize + 6.0f).withTrimmedRight (4.0f),
                juce::Justification::centredLeft, true);

    // Realce de drag sobre uma playlist implementado em T11.
    if (dragOver)
    {
        g.setColour (djdeck::layout::colours::Accent.withAlpha (0.35f));
        g.fillRoundedRectangle (area, 3.0f);
    }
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
// Corpos padrao de DragAndDropTarget — T11 implementa o filtro do payload
// tipado e a chamada a onTracksDropped.
bool LibraryTreeModel::isInterestedInDragSource (const juce::DragAndDropTarget::SourceDetails&)
{
    return false;
}

void LibraryTreeModel::itemDropped (const juce::DragAndDropTarget::SourceDetails&)
{
}

void LibraryTreeModel::itemDragEnter (const juce::DragAndDropTarget::SourceDetails&)
{
}

void LibraryTreeModel::itemDragExit (const juce::DragAndDropTarget::SourceDetails&)
{
}

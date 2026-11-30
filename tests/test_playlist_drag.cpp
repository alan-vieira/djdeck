#include <catch2/catch_test_macros.hpp>

#include "LibraryTreeModel.h"
#include "PlaylistDragPayload.h"

namespace
{
juce::DragAndDropTarget::SourceDetails makeDetails (PlaylistDragPayload* payload)
{
    return { juce::var (payload), nullptr, { 0, 0 } };
}
} // namespace

// Regressao T13: arrastar uma selecao de faixas para uma playlist tem de
// inserir TODAS. Antes o payload transportava so a primeira linha.
TEST_CASE ("drop numa playlist insere todas as faixas do payload", "[Tree][drag][regressao]")
{
    LibraryTreeModel node (juce::String ("teste"),
                           LibraryTreeModel::NodeType::playlist, 7);

    juce::Array<juce::int64> received;
    node.onTracksDropped = [&received] (LibraryTreeModel*, const juce::Array<juce::int64>& ids)
    {
        received = ids;
    };

    auto* payload = new PlaylistDragPayload (juce::File(), 0.0, "a", "b", "c", 11);
    payload->trackIds = { 11, 4, 9, 2 };

    const auto details = makeDetails (payload);
    REQUIRE (node.isInterestedInDragSource (details));
    node.itemDropped (details, 0);

    REQUIRE (received.size() == 4);
    REQUIRE (received[0] == 11);
    REQUIRE (received[1] == 4);
    REQUIRE (received[2] == 9);
    REQUIRE (received[3] == 2);
}

// Compatibilidade: payload antigo (sem a lista) continua a inserir a faixa
// unica, para nao quebrar o caminho deck <- tabela.
TEST_CASE ("drop com payload de uma faixa mantem compatibilidade", "[Tree][drag]")
{
    LibraryTreeModel node (juce::String ("teste"),
                           LibraryTreeModel::NodeType::playlist, 7);

    juce::Array<juce::int64> received;
    node.onTracksDropped = [&received] (LibraryTreeModel*, const juce::Array<juce::int64>& ids)
    {
        received = ids;
    };

    const auto details = makeDetails (new PlaylistDragPayload (juce::File(), 0.0,
                                                               "a", "b", "c", 23));
    node.itemDropped (details, 0);

    REQUIRE (received.size() == 1);
    REQUIRE (received[0] == 23);
}

TEST_CASE ("no que nao e playlist ignora o drop", "[Tree][drag]")
{
    LibraryTreeModel node (juce::String ("Playlists"),
                           LibraryTreeModel::NodeType::playlists);

    bool called = false;
    node.onTracksDropped = [&called] (LibraryTreeModel*, const juce::Array<juce::int64>&)
    {
        called = true;
    };

    auto* payload = new PlaylistDragPayload (juce::File(), 0.0, "a", "b", "c", 11);
    payload->trackIds = { 11, 12 };

    const auto details = makeDetails (payload);
    REQUIRE_FALSE (node.isInterestedInDragSource (details));
    node.itemDropped (details, 0);
    REQUIRE_FALSE (called);
}

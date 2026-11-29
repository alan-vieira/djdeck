#include <catch2/catch_test_macros.hpp>

#include "LibraryVisibleRows.h"

//==============================================================================
// Regressao do T6: visibleRows mapeia linha visivel -> indice em songs.
// O ponto que quebra silenciosamente e o drag para os decks: se ele usar a
// linha visivel como indice em songs, arrastar a linha 2 de uma playlist
// carrega a faixa 2 da biblioteca inteira.

TEST_CASE ("visibleRows: playlist devolve osIndices na ordem do banco", "[VisibleRows]")
{
    const juce::Array<juce::int64> ids { 10, 20, 30, 40 };
    const juce::Array<juce::File> files { juce::File ("a.wav"), juce::File ("b.wav"),
                                          juce::File ("c.wav"), juce::File ("d.wav") };

    // A playlist tem as faixas 10, 30 e 40 — a biblioteca tem 20 no meio.
    const juce::Array<juce::int64> playlistIds { 40, 10, 30 }; // ordem do banco

    const auto rows = buildVisibleRows (ids, files, LibraryViewMode::playlist,
                                        playlistIds, {});
    REQUIRE (rows == juce::Array<int> { 3, 0, 2 });

    // A linha 1 da vista e' o indice 0 em songs: e' isso que o drag usa.
    REQUIRE (rows[1] == 0);
    REQUIRE (rows[0] != 1); // nao e' a faixa da linha 1 da lista cheia
}

TEST_CASE ("visibleRows: all e playlistFolderUnion", "[VisibleRows]")
{
    const juce::Array<juce::int64> ids { 10, 20, 30 };
    const juce::Array<juce::File> files { juce::File ("a.wav"), juce::File ("b.wav"),
                                          juce::File ("c.wav") };

    REQUIRE (buildVisibleRows (ids, files, LibraryViewMode::all, {}, {})
             == juce::Array<int> { 0, 1, 2 });

    // A uniao da pasta vem deduplicada do banco; o mapa respeita a ordem.
    const juce::Array<juce::int64> unionIds { 30, 10 };
    REQUIRE (buildVisibleRows (ids, files, LibraryViewMode::playlistFolderUnion,
                               unionIds, {}) == juce::Array<int> { 2, 0 });
}

TEST_CASE ("visibleRows: path filtra com limite de separador", "[VisibleRows]")
{
    const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory)
                         .getChildFile ("djdeck_visible_rows_path");
    dir.createDirectory();
    const auto sibling = dir.getSiblingFile (dir.getFileName() + "2");
    sibling.createDirectory();

    const juce::Array<juce::int64> ids { 1, 2, 3 };
    const juce::Array<juce::File> files { dir.getChildFile ("a.wav"),
                                          sibling.getChildFile ("b.wav"),
                                          dir.getChildFile ("c.wav") };

    REQUIRE (buildVisibleRows (ids, files, LibraryViewMode::path, {}, dir)
             == juce::Array<int> { 0, 2 });
    REQUIRE (buildVisibleRows (ids, files, LibraryViewMode::path, {}, sibling)
             == juce::Array<int> { 1 });

    dir.getChildFile ("a.wav").deleteFile();
    dir.getChildFile ("c.wav").deleteFile();
    sibling.getChildFile ("b.wav").deleteFile();
    dir.deleteRecursively();
    sibling.deleteRecursively();
}

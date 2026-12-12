#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include <vector>

#include "LibraryDatabase.h"
#include "PlaylistRecords.h"
#include "PlaylistMoveMenu.h"
#include "PlaylistRemovalMenu.h"
#include "Song.h"

#include <juce_core/juce_core.h>

using Catch::Approx;

//==============================================================================
// Mover uma playlist entre pastas.
//
// O banco tem movePlaylist (id, newFolderId) — declarado, implementado e
// testado — com ZERO chamadas na UI: a unica forma de por uma playlist numa
// pasta era cria-la la' dentro. Este ficheiro fecha essa metade: a logica
// do menu (pura) e a escrita no banco.
//==============================================================================

namespace
{
juce::File tempDbFile (const juce::String& name)
{
    auto file = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile (name);
    file.deleteFile();
    return file;
}

std::vector<juce::String> namesOf (const juce::Array<MoveTarget>& targets)
{
    std::vector<juce::String> names;
    for (const auto& t : targets)
        names.push_back (t.name);
    return names;
}
} // namespace

//==============================================================================
// Banco: mover muda a pasta da playlist e nada mais.
//==============================================================================
TEST_CASE ("movePlaylist muda a pasta e preserva a associacao faixa-playlist",
           "[Database][playlist][mover]")
{
    auto file = tempDbFile ("djdeck_playlist_move.sqlite");
    LibraryDatabase db;
    REQUIRE (db.open (file));

    Song a { juce::File ("C:/musicas/mover_a.mp3") };
    a.title = "A";
    Song b { juce::File ("C:/musicas/mover_b.mp3") };
    b.title = "B";
    const auto idA = db.upsertTrack (a);
    const auto idB = db.upsertTrack (b);
    REQUIRE (idA > 0);
    REQUIRE (idB > 0);

    const auto rootId = db.createFolder (juce::String::fromUTF8 (u8"Raiz"), 0);
    const auto destId = db.createFolder (juce::String::fromUTF8 (u8"Destino"), rootId);
    REQUIRE (rootId > 0);
    REQUIRE (destId > 0);

    const auto playlistId = db.createPlaylist ("Lista", rootId);
    REQUIRE (playlistId > 0);

    // As faixas entram na playlist ANTES de mover.
    REQUIRE (db.addTracksToPlaylist (playlistId, { idA, idB }));

    // Antes: a playlist esta em Raiz, com as duas faixas.
    auto before = db.loadPlaylists();
    REQUIRE (before.size() == 1);
    REQUIRE (before[0].folderId == rootId);
    REQUIRE (db.loadPlaylistTrackIds (playlistId).size() == 2);

    // Move para Destino.
    REQUIRE (db.movePlaylist (playlistId, destId));

    // Depois: a pasta mudou, as faixas ficaram.
    auto after = db.loadPlaylists();
    REQUIRE (after.size() == 1);                       // nao duplicou
    REQUIRE (after[0].folderId == destId);
    REQUIRE (db.loadPlaylistTrackIds (playlistId).size() == 2);

    // Mover para a raiz (folderId 0) volta ao topo da arvore.
    REQUIRE (db.movePlaylist (playlistId, 0));
    auto atRoot = db.loadPlaylists();
    REQUIRE (atRoot.size() == 1);
    REQUIRE (atRoot[0].folderId == 0);

    // Ids invalidos: falham sem lancar.
    REQUIRE (! db.movePlaylist (-1, destId));
    REQUIRE (! db.movePlaylist (playlistId, -1));

    db.close ();
    file.deleteFile ();
}

//==============================================================================
// Logica pura: destinos possiveis do menu.
//==============================================================================
TEST_CASE ("Plano de mover: a raiz e todas as pastas, menos a actual",
           "[playlist][mover]")
{
    // A raiz NAO entra na lista de pastas: o helper acrescenta-a so'
    // quando o destino difere do actual. Inclui-la aqui duplicaria o item.
    const MoveTarget dez  { 10, "Dez" };
    const MoveTarget vinte { 20, "Vinte" };
    const juce::Array<MoveTarget> folders { dez, vinte };

    // Playlist na raiz: pode ir para qualquer pasta.
    const auto fromRoot = planPlaylistMove (folders, 0);
    REQUIRE (fromRoot.kind == MoveMenuKind::submenu);
    REQUIRE (namesOf (fromRoot.targets) ==
             (std::vector<juce::String> { "Dez", "Vinte" }));

    // Playlist dentro de Dez: pode voltar a raiz e ir para Vinte — nunca
    // para Dez (mover para onde ja esta' nao faz nada).
    const auto fromDez = planPlaylistMove (folders, 10);
    REQUIRE (fromDez.kind == MoveMenuKind::submenu);
    REQUIRE (namesOf (fromDez.targets) ==
             (std::vector<juce::String> { "Playlists", "Vinte" }));

    // Playlist dentro de Vinte: raiz e Dez.
    const auto fromVinte = planPlaylistMove (folders, 20);
    REQUIRE (fromVinte.kind == MoveMenuKind::submenu);
    REQUIRE (namesOf (fromVinte.targets) ==
             (std::vector<juce::String> { "Playlists", "Dez" }));
}

//==============================================================================
TEST_CASE ("Plano de mover: sem destinos possiveis, nada a mostrar",
           "[playlist][mover]")
{
    // So existe a pasta onde a playlist ja esta: nenhum destino diferente.
    const MoveTarget actual { 7, "Unica" };
    const juce::Array<MoveTarget> folders { actual };

    // A playlist esta na unica pasta existente, mas A RAIZ continua a ser
    // destino: submenu com um so' item.
    const auto plan = planPlaylistMove (folders, 7);
    REQUIRE (plan.kind == MoveMenuKind::submenu);
    REQUIRE (plan.targets.size() == 1);
    REQUIRE (plan.targets[0].folderId == 0);

    // Sem nenhuma pasta e com a playlist na raiz: tambem nao ha destino.
    const juce::Array<MoveTarget> none {};
    const auto plan2 = planPlaylistMove (none, 0);
    REQUIRE (plan2.kind == MoveMenuKind::none);
}

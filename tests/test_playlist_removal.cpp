#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include <vector>

#include "LibraryDatabase.h"
#include "LibraryVisibleRows.h"
#include "PlaylistRecords.h"
#include "PlaylistRemovalMenu.h"
#include "Song.h"

#include <juce_core/juce_core.h>

using Catch::Approx;

//==============================================================================
// Remover uma faixa de uma playlist, a partir de QUALQUER vista.
//
// Hoje o item so existe dentro de uma playlist (o menu de linha so o oferece
// quando `viewMode == playlist`). Na vista "Biblioteca" — o estado inicial da
// app, e aquele em que uma pessoa passa a maior parte do tempo — o clique
// direito nao oferece remocao, embora a faixa possa estar em playlists.
//
// A logica (que vistas mostram o quê) e' pura e testada aqui; a consulta ao
// banco tambem. O menu e' montado por cima delas.
//==============================================================================

namespace
{
juce::File tempDbFile (const juce::String& name)
{
    auto file = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile (name);
    file.deleteFile();
    return file;
}

// Comparacao sem operator== entre juce::Array e juce::StringArray: os dois
// lados vao para std::vector<juce::String> (o operador do JUCE instancia uma
// especializacao que nao compila).
std::vector<juce::String> namesOf (const juce::Array<PlaylistRemovalTarget>& targets)
{
    std::vector<juce::String> names;
    for (const auto& t : targets)
        names.push_back (t.name);
    return names;
}

// Mesma coisa para a saida do banco (PlaylistRecord).
std::vector<juce::String> namesOfRecords (const juce::Array<PlaylistRecord>& records)
{
    std::vector<juce::String> names;
    for (const auto& r : records)
        names.push_back (r.name);
    return names;
}
} // namespace

//==============================================================================
// Banco: quais as playlists que contem a faixa.
//==============================================================================
TEST_CASE ("loadPlaylistsForTrack devolve as playlists da faixa, por ordem",
           "[Database][playlist][remocao]")
{
    auto file = tempDbFile ("djdeck_playlist_removal.sqlite");
    LibraryDatabase db;
    REQUIRE (db.open (file));

    Song a { juce::File ("C:/musicas/remocao_a.mp3") };
    a.title = "A";
    Song b { juce::File ("C:/musicas/remocao_b.mp3") };
    b.title = "B";
    const auto idA = db.upsertTrack (a);
    const auto idB = db.upsertTrack (b);
    REQUIRE (idA > 0);
    REQUIRE (idB > 0);

    REQUIRE (db.createPlaylist ("Zul", 0) > 0);
    REQUIRE (db.createPlaylist ("Aleph", 0) > 0);
    REQUIRE (db.createPlaylist ("Sozinha", 0) > 0);

    auto playlists = db.loadPlaylists();
    REQUIRE (playlists.size() == 3);

    juce::int64 zul = -1, aleph = -1, sozinha = -1;
    for (const auto& p : playlists)
    {
        if (p.name == "Zul")      zul = p.id;
        else if (p.name == "Aleph")  aleph = p.id;
        else if (p.name == "Sozinha") sozinha = p.id;
    }
    REQUIRE (zul > 0);
    REQUIRE (aleph > 0);
    REQUIRE (sozinha > 0);

    // A esta em Zul e Aleph; B nao esta em nenhuma.
    REQUIRE (db.addTracksToPlaylist (zul, { idA }));
    REQUIRE (db.addTracksToPlaylist (aleph, { idA }));

    const auto forA = db.loadPlaylistsForTrack (idA);
    REQUIRE (forA.size() == 2);
    REQUIRE (namesOfRecords (forA)[0] == "Aleph");   // ordem alfabetica
    REQUIRE (namesOfRecords (forA)[1] == "Zul");

    const auto forB = db.loadPlaylistsForTrack (idB);
    REQUIRE (forB.isEmpty());                   // nao pertence a nenhuma

    // A faixa so sai de onde esta: remover de Zul deixa-A em Aleph.
    REQUIRE (db.removeTrackFromPlaylist (zul, idA));
    const auto afterRemoval = db.loadPlaylistsForTrack (idA);
    REQUIRE (afterRemoval.size() == 1);
    REQUIRE (namesOfRecords (afterRemoval)[0] == "Aleph");

    // Id invalido: lista vazia, sem excecao.
    REQUIRE (db.loadPlaylistsForTrack (-1).isEmpty());

    db.close ();
    file.deleteFile ();
}

//==============================================================================
// Logica pura: que o menu oferece, em cada vista.
//==============================================================================
TEST_CASE ("Plano de remocao: directa so dentro da playlist visivel",
           "[playlist][remocao]")
{
    const PlaylistRemovalTarget aleph { 10, "Aleph" };
    const PlaylistRemovalTarget zul   { 20, "Zul" };
    const juce::Array<PlaylistRemovalTarget> both { aleph, zul };


    // Dentro da playlist: item directo, um clique (como hoje).
    const auto inside = planPlaylistRemoval (LibraryViewMode::playlist, 20, both);
    REQUIRE (inside.kind == RemovalMenuKind::direct);
    REQUIRE (inside.directPlaylistId == 20);

    // Fora de uma playlist concreta, com a faixa em playlists: submenu.
    const auto outside = planPlaylistRemoval (LibraryViewMode::all, -1, both);
    REQUIRE (outside.kind == RemovalMenuKind::submenu);
    REQUIRE (namesOf (outside.submenuTargets) ==
             (std::vector<juce::String> { "Aleph", "Zul" }));

    // Uniao de pastas: tambem fora de uma playlist concreta -> submenu.
    const auto folderUnion = planPlaylistRemoval (LibraryViewMode::playlistFolderUnion, 3, both);
    REQUIRE (folderUnion.kind == RemovalMenuKind::submenu);

    // Explorador (por caminho): submenu.
    const auto byPath = planPlaylistRemoval (LibraryViewMode::path, -1, both);
    REQUIRE (byPath.kind == RemovalMenuKind::submenu);
    REQUIRE (byPath.submenuTargets.size() == 2);
}

//==============================================================================
TEST_CASE ("Plano de remocao: nada a remover, nada a mostrar",
           "[playlist][remocao]")
{
    const juce::Array<PlaylistRemovalTarget> none {};

    // Faixa que nao esta em nenhuma playlist: nao ha item de remocao.
    for (const auto mode : { LibraryViewMode::all,
                            LibraryViewMode::path,
                            LibraryViewMode::playlistFolderUnion })
    {
        const auto plan = planPlaylistRemoval (mode, -1, none);
        REQUIRE (plan.kind == RemovalMenuKind::none);
    }

    // Dentro de uma playlist vazia... nao pode acontecer (nao haveria linha),
    // mas o contrato e' o mesmo: sem alvo, sem item.
    const auto insideEmpty = planPlaylistRemoval (LibraryViewMode::playlist, 20, none);
    REQUIRE (insideEmpty.kind == RemovalMenuKind::none);
}

//==============================================================================
TEST_CASE ("Plano de remocao: submenu com uma so playlist, sem ambiguidade",
           "[playlist][remocao]")
{
    const PlaylistRemovalTarget only { 7, "Unica" };
    const juce::Array<PlaylistRemovalTarget> targets { only };

    const auto plan = planPlaylistRemoval (LibraryViewMode::all, -1, targets);
    REQUIRE (plan.kind == RemovalMenuKind::submenu);
    REQUIRE (plan.submenuTargets.size() == 1);
    REQUIRE (plan.submenuTargets[0].playlistId == 7);
    REQUIRE (plan.submenuTargets[0].name == "Unica");
}
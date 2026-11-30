//==============================================================================
// Testes de regressao do PlaylistComponent (achados M6 e M8 da auditoria
// 2026-11-30). Escritos ANTES do codigo de producao (RED -> GREEN).
//
// M6 — a tabela mantem um cache de "linha visivel -> indice em `songs`".
//      Os caminhos de importacao acrescentavam a faixa a `songs` mas so
//      chamavam `updateContent()`, sem reconstruir esse mapa: a faixa
//      importada nao aparecia na tabela.
//
// M8 — `sortOrderChanged` ignorava a coluna e a direcao: clicar num
//      cabecalho nao ordenava nada.
//==============================================================================
#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include "PlaylistComponent.h"
#include "LibraryDatabase.h"
#include "AnalysisService.h"
#include "Song.h"

#include <juce_audio_formats/juce_audio_formats.h>

using Catch::Approx;

namespace
{
juce::File tempFile (const juce::String& name)
{
    auto f = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile (name);
    if (f.existsAsFile())
        f.deleteFile();
    return f;
}

// Cria uma faixa persistida com titulo e artista conhecidos.
juce::int64 insertTrack (LibraryDatabase& db, const juce::String& path,
                         const juce::String& title, const juce::String& artist)
{
    Song song { juce::File (path) };
    song.title = title;
    song.artist = artist;
    return db.upsertTrack (song);
}
}

TEST_CASE ("M6: faixa importada aparece na tabela", "[hotfix][M6]")
{
    auto dbFile = tempFile ("djdeck_hotfix_m6.sqlite");
    LibraryDatabase db;
    REQUIRE (db.open (dbFile));

    juce::AudioFormatManager formatManager;
    formatManager.registerBasicFormats();

    AnalysisService service { dbFile };

    PlaylistComponent component (formatManager, db, service);
    REQUIRE (component.getNumRows() == 0);

    juce::StringArray dropped;
    dropped.add ("C:/musicas/importada_m6.wav");
    component.filesDropped (dropped, 0, 0);

    // A faixa foi para o banco e para `songs`; a tabela tem de mostrar 1 linha.
    REQUIRE (db.loadTracks().size() == 1);
    REQUIRE (component.getNumRows() == 1);   // <- RED: hoje fica 0
}

TEST_CASE ("M8: ordenar por coluna reordena as linhas", "[hotfix][M8]")
{
    auto dbFile = tempFile ("djdeck_hotfix_m8.sqlite");
    LibraryDatabase db;
    REQUIRE (db.open (dbFile));

    REQUIRE (insertTrack (db, "C:/musicas/c.wav", "C", "Zeta") > 0);
    REQUIRE (insertTrack (db, "C:/musicas/a.wav", "A", "Alfa") > 0);
    REQUIRE (insertTrack (db, "C:/musicas/b.wav", "B", "Medio") > 0);

    juce::AudioFormatManager formatManager;
    formatManager.registerBasicFormats();

    AnalysisService service { dbFile };

    PlaylistComponent component (formatManager, db, service);
    REQUIRE (component.getNumRows() == 3);

    // Titulo (id 1) ascendente.
    component.sortOrderChanged (1, true);
    REQUIRE (component.getNumRows() == 3);
    REQUIRE (component.songAtRow (0) != nullptr);
    REQUIRE (component.songAtRow (0)->title == "A");   // <- RED: hoje nao ordena
    REQUIRE (component.songAtRow (1)->title == "B");
    REQUIRE (component.songAtRow (2)->title == "C");

    // Titulo descendente.
    component.sortOrderChanged (1, false);
    REQUIRE (component.songAtRow (0)->title == "C");
    REQUIRE (component.songAtRow (1)->title == "B");
    REQUIRE (component.songAtRow (2)->title == "A");
}

TEST_CASE ("M8: ordenar por BPM e por artista", "[hotfix][M8]")
{
    auto dbFile = tempFile ("djdeck_hotfix_m8b.sqlite");
    LibraryDatabase db;
    REQUIRE (db.open (dbFile));

    {
        Song a { juce::File ("C:/musicas/a.wav") };
        a.title = "A"; a.artist = "Zeta"; a.bpm = 90.0;
        REQUIRE (db.upsertTrack (a) > 0);

        Song b { juce::File ("C:/musicas/b.wav") };
        b.title = "B"; b.artist = "Alfa"; b.bpm = 140.0;
        REQUIRE (db.upsertTrack (b) > 0);
    }

    juce::AudioFormatManager formatManager;
    formatManager.registerBasicFormats();

    AnalysisService service { dbFile };

    PlaylistComponent component (formatManager, db, service);
    REQUIRE (component.getNumRows() == 2);

    // BPM (id 4) ascendente: 90 antes de 140.
    component.sortOrderChanged (4, true);
    REQUIRE (component.songAtRow (0)->bpm == Approx (90.0));
    REQUIRE (component.songAtRow (1)->bpm == Approx (140.0));

    // Artista (id 2) ascendente: Alfa antes de Zeta.
    component.sortOrderChanged (2, true);
    REQUIRE (component.songAtRow (0)->artist == "Alfa");
    REQUIRE (component.songAtRow (1)->artist == "Zeta");
}

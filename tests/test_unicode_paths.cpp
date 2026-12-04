//==============================================================================
// O caminho Unicode no Windows.
//
// O `TagLib` abre os ficheiros com `fopen(const char*)`, que depende da
// codepage ANSI do Windows: um caminho com acentos ou caracteres fora do
// ASCII falha. O djdeck usa um adaptador proprio (`TagLibFileStream`) que
// abre por caminho LARGO (`_wfopen`).
//
// Este teste valida o adaptador com uma faixa real num caminho acentuado:
// um directório com acentos E um nome de ficheiro com acentos, com um
// título que tambem tem acentos.
//
// Nao havia NENHUM teste do `TagLibReader` — o caminho Unicode nunca foi
// exercitado. Este e' o primeiro.
//
// O ficheiro e' apagado antes e depois (o `juce::File::createOutputStream()`
// nao trunca) e o directório temporario e' removido no fim.
//==============================================================================

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include "LibraryDatabase.h"
#include "Song.h"
#include "TagLibReader.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <filesystem>

using Catch::Approx;

namespace
{
    // Directório e ficheiro com acentos (e um caractere fora do Latin-1, que
    // o ANSI nunca representaria).
    //
    // `u8` + `fromUTF8`: um literal CRU com acentos e' lido pelo MSVC na
    // codepage do sistema — o caminho nasceria ja em mojibake e o teste
    // deixaria de provar o que diz provar.
    const juce::String nomePasta = juce::String::fromUTF8 (u8"Musicas_Acucar_Ç_ü_日本");
    const juce::String nomeFicheiro = juce::String::fromUTF8 (u8"Faixa_Áéíóú_Ç_日本.wav");

    juce::File criarWavComTags (const juce::File& ficheiro,
                                const juce::String& titulo,
                                const juce::String& artista)
    {
        // 1 segundo de silencio a 44100, estéreo.
        juce::AudioBuffer<float> buffer (2, 44100);
        buffer.clear();

        juce::WavAudioFormat wav;
        juce::AudioFormatWriterOptions options;
        options = options.withSampleRate (44100.0).withNumChannels (2).withBitsPerSample (16);

        if (ficheiro.existsAsFile())
            ficheiro.deleteFile();

        std::unique_ptr<juce::OutputStream> stream { ficheiro.createOutputStream().release() };
        auto writer = wav.createWriterFor (stream, options);
        REQUIRE (writer != nullptr);
        writer->writeFromAudioSampleBuffer (buffer, 0, buffer.getNumSamples());
        writer = nullptr;
        stream.reset();

        // As tags vao pelo mesmo caminho (com o caminho acentuado) — e' metade
        // do que se esta a validar.
        TagLibReader reader;
        TrackMetadata metadata;
        metadata.title = titulo;
        metadata.artist = artista;
        // `u8` + `fromUTF8`: um literal CRU com acentos e' lido pelo MSVC na
        // codepage do sistema e ja nasce em mojibake — o mesmo bug que a
        // guarda de UTF-8 do projecto existe para apanhar.
        metadata.album = juce::String::fromUTF8 (u8"Álbum Ç_ü");
        metadata.hasTags = true;

        REQUIRE (reader.writeMetadata (ficheiro, metadata));

        return ficheiro;
    }
}

//==============================================================================
TEST_CASE ("TagLib: um caminho acentuado e' lido e escrito sem perder nada",
           "[Unicode][TagLib]")
{
    const auto base = juce::File::getSpecialLocation (juce::File::tempDirectory);
    const auto pasta = base.getChildFile (nomePasta);
    pasta.createDirectory();

    const auto ficheiro = pasta.getChildFile (nomeFicheiro);
    REQUIRE (ficheiro.getFullPathName().contains (juce::String::fromUTF8 (u8"Á")));

    const auto titulo = juce::String::fromUTF8 (u8"Ç_ü — Café 日本");
    const auto artista = juce::String::fromUTF8 (u8"Artista Áéíóú");

    criarWavComTags (ficheiro, titulo, artista);
    REQUIRE (ficheiro.existsAsFile());

    TagLibReader reader;

    // ---- LEITURA: o caminho tem de abrir e as tags tem de vir intactas ----
    const auto metadata = reader.readMetadata (ficheiro);

    REQUIRE (metadata.isValid);
    REQUIRE (metadata.title == titulo);
    REQUIRE (metadata.artist == artista);
    REQUIRE (metadata.album == juce::String::fromUTF8 (u8"Álbum Ç_ü"));

    // A duracao tambem vem pelo mesmo caminho.
    REQUIRE (reader.readDurationSeconds (ficheiro) == Approx (1.0).margin (0.05));

    // ---- A ESCRITA: reescrever as tags no MESMO caminho acentuado ----
    TrackMetadata nova;
    nova.title = juce::String::fromUTF8 (u8"Ñovo Título");
    nova.artist = artista;
    nova.hasTags = true;

    REQUIRE (reader.writeMetadata (ficheiro, nova));

    const auto relido = reader.readMetadata (ficheiro);
    REQUIRE (relido.isValid);
    REQUIRE (relido.title == juce::String::fromUTF8 (u8"Ñovo Título"));

    // ---- Limpeza ----
    ficheiro.deleteFile();
    std::error_code ec;
    std::filesystem::remove_all (pasta.getFullPathName().toStdString(), ec);
}

//==============================================================================
TEST_CASE ("TagLib: o caminho acentuado sobrevive a ir e vir ao banco",
           "[Unicode][TagLib][Database]")
{
    // A biblioteca guarda o caminho como TEXT no SQLite. O caminho tem de
    // entrar e sair do banco igual — nem com mojibake, nem truncado.
    const auto base = juce::File::getSpecialLocation (juce::File::tempDirectory);
    const auto pasta = base.getChildFile (nomePasta);
    pasta.createDirectory();

    const auto ficheiro = pasta.getChildFile (nomeFicheiro);
    criarWavComTags (ficheiro, juce::String::fromUTF8 (u8"Ç_ü"), juce::String::fromUTF8 (u8"日本"));

    // ---- O banco ----
    auto dbFile = base.getChildFile ("djdeck_unicode_paths_test.sqlite");
    if (dbFile.existsAsFile())
        dbFile.deleteFile();

    LibraryDatabase db;
    REQUIRE (db.open (dbFile));

    Song song;
    song.file = ficheiro;
    song.title = juce::String::fromUTF8 (u8"Ç_ü — Café 日本");
    song.artist = juce::String::fromUTF8 (u8"Artista Áéíóú");
    song.album = juce::String::fromUTF8 (u8"Álbum Ç_ü");
    song.lengthInSeconds = 1.0;

    juce::Array<Song> songs;
    songs.add (song);

    REQUIRE (db.replaceTracks (songs));

    // ---- A leitura: o caminho tem de voltar EXACTAMENTE como foi ----
    const auto lidas = db.loadTracks();
    REQUIRE (lidas.size() == 1);

    const auto caminhoOriginal = song.file.getFullPathName();
    const auto caminhoLido = lidas[0].file.getFullPathName();

    INFO ("caminho original = " << caminhoOriginal);
    INFO ("caminho lido     = " << caminhoLido);

    REQUIRE (caminhoLido == caminhoOriginal);
    REQUIRE (caminhoLido.contains (juce::String::fromUTF8 (u8"Á")));
    REQUIRE (caminhoLido.contains (juce::String::fromUTF8 (u8"日本")));
    REQUIRE (lidas[0].title == song.title);
    REQUIRE (lidas[0].artist == song.artist);
    REQUIRE (lidas[0].album == song.album);

    // E o ficheiro tem de continuar a ser encontrado pelo caminho que o banco
    // devolve — e' o que acontece quando a app reabre a biblioteca.
    REQUIRE (juce::File (caminhoLido).existsAsFile());

    db.close();
    dbFile.deleteFile();
    ficheiro.deleteFile();

    std::error_code ec;
    std::filesystem::remove_all (pasta.getFullPathName().toStdString(), ec);
}

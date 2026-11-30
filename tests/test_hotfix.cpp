//==============================================================================
// Testes de regressao dos hotfixes A1 e A2 da auditoria 2026-11-30.
// Escritos ANTES do codigo de producao (RED -> GREEN).
//==============================================================================
#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include "LibraryDatabase.h"
#include "Song.h"
#include "DeckPlayer.h"

#include <juce_audio_formats/juce_audio_formats.h>
#include <cmath>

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

juce::int64 countTracks (LibraryDatabase& db)
{
    Statement s;
    if (! db.prepare ("SELECT COUNT(*) FROM tracks", s))
        return -1;

    juce::int64 n = -1;
    if (s.step())
        n = s.columnInt64 (0);

    s.reset();
    return n;
}

void addThreeTracks (LibraryDatabase& db)
{
    for (int i = 1; i <= 3; ++i)
    {
        Song song { juce::File ("C:/musicas/hotfix/faixa" + juce::String (i) + ".mp3") };
        song.title = "Faixa " + juce::String (i);
        REQUIRE (db.upsertTrack (song) > 0);
    }
}

// Cria um WAV ESTEREO com sinal IDENTICO nos dois canais.
juce::File writeIdenticalStereoWav()
{
    const double rate = 44100.0;
    const int n = 44100;

    juce::AudioBuffer<float> buffer (2, n);
    for (int i = 0; i < n; ++i)
    {
        const float v = 0.5f * std::sin (2.0 * juce::MathConstants<double>::pi * 440.0 * i / rate);
        buffer.setSample (0, i, v);
        buffer.setSample (1, i, v);
    }

    auto file = tempFile ("djdeck_hotfix_a2_estéreo.wav");

    juce::WavAudioFormat wav;
    juce::AudioFormatWriterOptions options;
    options = options.withSampleRate (rate).withNumChannels (2).withBitsPerSample (16);

    std::unique_ptr<juce::OutputStream> stream { file.createOutputStream().release() };
    REQUIRE (stream != nullptr);

    auto writer = wav.createWriterFor (stream, options);
    REQUIRE (writer != nullptr);
    REQUIRE (writer->writeFromAudioSampleBuffer (buffer, 0, n));
    writer.reset();

    return file;
}

juce::AudioFormatManager& formatManager()
{
    static juce::AudioFormatManager fm;
    static bool registered = false;
    if (! registered)
    {
        fm.registerBasicFormats();
        registered = true;
    }
    return fm;
}
}

//==============================================================================
// A1 — protecao contra apagar a biblioteca quando a leitura falhou
//==============================================================================
TEST_CASE ("A1: persistencia segura com lista vazia NAO apaga faixas do banco",
           "[hotfix][A1]")
{
    auto file = tempFile ("djdeck_hotfix_a1.sqlite");
    LibraryDatabase db;
    REQUIRE (db.open (file));
    addThreeTracks (db);
    REQUIRE (countTracks (db) == juce::int64 (3));

    // Isto e o que acontece quando loadTracks() falha e `songs` fica vazio.
    // A chamada segura (allowRemovals=false) deve UPSERT o que ha e NAO deletar.
    const juce::Array<Song> listaVazia;
    REQUIRE (db.replaceTracks (listaVazia, false));

    REQUIRE (countTracks (db) == juce::int64 (3));
}

TEST_CASE ("A1: remocao explicita continua funcionando quando permitida",
           "[hotfix][A1]")
{
    auto file = tempFile ("djdeck_hotfix_a1_remocao.sqlite");
    LibraryDatabase db;
    REQUIRE (db.open (file));
    addThreeTracks (db);

    const juce::Array<Song> listaVazia;
    REQUIRE (db.replaceTracks (listaVazia, true));
    REQUIRE (countTracks (db) == juce::int64 (0));
}

TEST_CASE ("A1: loadTracks informa falha quando a conexao nao esta aberta",
           "[hotfix][A1]")
{
    LibraryDatabase db;   // deliberadamente NAO aberta

    juce::Array<Song> out;
    REQUIRE_FALSE (db.loadTracks (out));
    REQUIRE (out.isEmpty());
}

//==============================================================================
// A2 — isolamento estereo do EQ
//==============================================================================
TEST_CASE ("A2: EQ com sinal identico em L e R mantem os canais iguais",
           "[hotfix][A2]")
{
    const double rate = 44100.0;
    const int block = 512;

    const auto wav = writeIdenticalStereoWav();
    REQUIRE (wav.existsAsFile());

    DeckPlayer player { formatManager() };
    player.prepareToPlay (block, rate);
    player.setEqLowDb (-6.0);
    player.setEqMidDb (0.0);
    player.setEqHighDb (0.0);

    player.loadURL (juce::URL (wav));
    player.start();

    // Descarta os primeiros blocos (estabilizacao do transporte/reader).
    juce::AudioBuffer<float> descarta (2, block);
    for (int b = 0; b < 4; ++b)
    {
        descarta.clear();
        juce::AudioSourceChannelInfo infoDescarta { &descarta, 0, block };
        player.getNextAudioBlock (infoDescarta);
    }

    juce::AudioBuffer<float> buffer (2, block);
    buffer.clear();

    juce::AudioSourceChannelInfo info { &buffer, 0, block };
    player.getNextAudioBlock (info);

    float maxDiff = 0.0f;
    for (int i = 0; i < block; ++i)
        maxDiff = juce::jmax (maxDiff, std::abs (buffer.getSample (0, i) - buffer.getSample (1, i)));

    // Com a mesma instancia de IIRFilter nos dois canais este valor era ~0.357.
    REQUIRE (maxDiff < 1.0e-5f);

    player.stop();
    wav.deleteFile();
}

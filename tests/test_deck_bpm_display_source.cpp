//==============================================================================
// O BPM que o jog/cabecalho mostram: a FONTE certa.
//
// PORQUE ESTE TESTE EXISTE
//
// O utilizador reportou: "o BPM que aparece no jog nao e o mesmo que esta na
// tabela da biblioteca". A captura de 2026-12-09 mostra os dois decks:
//
//   faixa                         tabela (banco)   jog
//   Apollo Four Forty / 139.98    139.98           145.20
//   Chemical Brothers / 131.95    131.95           130.86
//
// A causa raiz, MEDIDA em %APPDATA%/djdeck/library.sqlite (read-only): a
// tabela le `analysis_results.bpm` (o BPM persistido pela analise, priorizado
// sobre a tag pelo LEFT JOIN de `loadTracks`), enquanto o deck convergia para
// `active_grid.bpm` — o BPM da grade ATIVA. Em 7 das 17 faixas da biblioteca
// a activa e' uma grade `userEdited` com BPM proprio:
//
//   id  faixa                        analysis.bpm   grid.bpm   delta
//   1   Freed From Desire             128.98        130.86     +1.88
//   6   One More Time                 122.99        126.40     +3.41
//   9   Apollo Four Forty (na capt.)  139.98        145.20     +5.22
//   10  Hey Boy Hey Girl              127.01        126.40     -0.60
//   11  Chemical Brothers  (capt.)    131.95        130.86     -1.08
//   12  Pump Up The Jam               124.77        126.40     +1.64
//   17  Show Me (The Nest Mix)        114.94        113.92     -1.02
//
// O caminho que trocava a exibicao: `DeckComponent::loadFile` punha o BPM
// persistido no player/jog/header, e logo a seguir `loadFileURL` chamava
// `applyBeatGrid (grid)`, que SOBRESCREVIA os tres com `grid.bpm`. O mesmo
// acontecia no caminho tardio: `MainComponent::addCompletionListener` punha
// `result.bpm` com `applyLateBpm` e `applyLateGrid` desfazia-o.
//
// A REGRA (pedido do utilizador, literal): o BPM do jog deve ser o que esta
// persistido no banco para a faixa carregada — o mesmo numero da tabela — e
// so muda temporariamente enquanto se mexe no pitch. A grade continua a ser a
// fonte dos MARCADORES (beat jump, fase do sync); o que nao pode e' o BPM da
// grade substituir o BPM persistido na EXIBICAO.
//
// Este teste fixa a separacao em tres frentes: o caminho de carga, o caminho
// tardio (analise que termina com a faixa ja no deck) e o pitch.
//==============================================================================

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>
#include "DeckComponent.h"
#include "DeckPlayer.h"
#include "BeatGrid.h"
#include "LayoutConfig.hpp"

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_events/juce_events.h>
#include <chrono>
#include <thread>

namespace
{
    // WAV deterministico de 2 s (silencioso: o BPM detectado nao interessa
    // aqui, so interessa haver um ficheiro audio valido para carregar).
    juce::File silentAudioFile()
    {
        static juce::File cached;

        if (cached.existsAsFile() && cached.getSize() > 0)
            return cached;

        cached = juce::File::getSpecialLocation (juce::File::tempDirectory)
                     .getChildFile ("djdeck_bpm_display_source.wav");

        const double rate = 44100.0;
        const int n = static_cast<int> (rate * 2.0);

        juce::AudioBuffer<float> buffer (1, n);
        buffer.clear();

        juce::WavAudioFormat wav;
        juce::AudioFormatWriterOptions options;
        options = options.withSampleRate (rate).withNumChannels (1).withBitsPerSample (16);

        if (cached.existsAsFile())
            cached.deleteFile();

        std::unique_ptr<juce::OutputStream> stream { cached.createOutputStream().release() };
        auto writer = wav.createWriterFor (stream, options);

        if (writer != nullptr)
        {
            writer->writeFromAudioSampleBuffer (buffer, 0, n);
            writer.reset();
        }

        return cached;
    }

    //==========================================================================
    // Anda pela message thread durante `ms` (o DeckComponent publica parte do
    // estado por callAsync; sem isto a leitura pode apanhar o valor antigo).
    void pumpMessageThread (int ms)
    {
        const auto deadline = juce::Time::currentTimeMillis() + ms;
        while (juce::Time::currentTimeMillis() < deadline)
        {
            juce::MessageManager::getInstance()->runDispatchLoopUntil (10);
            std::this_thread::sleep_for (std::chrono::milliseconds (2));
        }
    }

    struct DeckFixture
    {
        juce::AudioFormatManager formatManager;
        juce::AudioThumbnailCache cache;
        DeckPlayer player;
        DeckComponent deck;

        DeckFixture()
            : cache (2), player (formatManager),
              deck (1, false, false, &player, formatManager, cache)
        {
            formatManager.registerBasicFormats();
            deck.setSize (600, 700);
        }
    };

    //==========================================================================
    // A grade do cenario real: uma grade LINEAR `userEdited` a 145,1993 BPM
    // (o valor medido da faixa 9, "Apollo Four Forty - Charlie's Angels 2000"),
    // com marcadores coerentes com esse BPM — exatamente o que o banco tem.
    // O BPM que a analise persistiu para a MESMA faixa e 139.9827.
    BeatGrid userEditedGridAt145()
    {
        BeatGrid grid;
        grid.mode = BeatGridMode::linear;
        grid.source = BeatGridSource::userEdited;
        grid.bpm = 145.1993;
        grid.confidence = 0.9;

        const double periodMs = 60000.0 / 145.1993;
        const int n = 400;
        grid.beatTimesMs.ensureStorageAllocated (n);
        for (int i = 0; i < n; ++i)
            grid.beatTimesMs.add (juce::roundToInt (periodMs * static_cast<double> (i)));
        grid.firstDownbeatMs = 0;

        // CONTRATO: `BeatGrid::isValid()` exige tantas flags quantos beats.
        // Sem este preenchimento a grade e' INVALIDA — e um teste com grade
        // invalida nao testa o que diz testar (o caminho `grid.isValid() &&
        // grid.bpm > 0.0` do `applyBeatGrid` nem entra).
        grid.downbeatFlags.ensureStorageAllocated (n);
        for (int i = 0; i < n; ++i)
            grid.downbeatFlags.add (false);

        return grid;
    }
}

//==============================================================================
TEST_CASE ("BPM exibido: a grade nao substitui o BPM persistido no caminho de carga",
           "[deck][bpm][display]")
{
    DeckFixture fixture;

    const double persistedBpm = 139.9827536648462;   // analysis_results.bpm da faixa 9
    const auto grid = userEditedGridAt145();

    // O caminho real do duplo-clique na playlist: a playlist entrega o BPM
    // persistido E a grade ativa do banco.
    fixture.deck.loadFile (juce::URL (silentAudioFile()), persistedBpm,
                           juce::String ("Apollo Four Forty"),
                           juce::String ("Charlie's Angels 2000"),
                           juce::String ("9A"), grid);

    pumpMessageThread (300);

    // O jog mostra o BPM persistido (o mesmo numero da tabela), nao o da grade.
    REQUIRE (fixture.player.getBpm() == Catch::Approx (persistedBpm));
    REQUIRE (fixture.deck.getEffectiveBpm() == Catch::Approx (persistedBpm));

    // ...e a grade continua la, com o seu BPM proprio, para os marcadores
    // (beat jump e fase do sync leem os marcadores, nao este numero).
    REQUIRE (fixture.deck.getActiveGrid().isValid());
    REQUIRE (fixture.deck.getActiveGrid().bpm == Catch::Approx (145.1993));
    REQUIRE (fixture.deck.getActiveGrid().beatTimesMs.size() > 0);
}

//==============================================================================
TEST_CASE ("BPM exibido: o pitch muda temporariamente e volta ao persistido",
           "[deck][bpm][display]")
{
    DeckFixture fixture;

    const double persistedBpm = 139.9827536648462;
    const auto grid = userEditedGridAt145();

    fixture.deck.loadFile (juce::URL (silentAudioFile()), persistedBpm,
                           juce::String ("Apollo Four Forty"),
                           juce::String ("Charlie's Angels 2000"),
                           juce::String ("9A"), grid);
    pumpMessageThread (300);

    // O pitch e sempre reposto a 0% no carregamento.
    REQUIRE (fixture.deck.getPitchPercent() == Catch::Approx (0.0));

    // Mexer no pitch escala o BPM mostrado — temporariamente.
    // `Slider::setValue` notifica de forma ASSINCRONA (sendNotificationAsync e'
    // a omissao em JUCE 9): a bomba da message thread e' parte do caso, nao um
    // detalhe — sem ela a assercao le o valor anterior a mudanca.
    fixture.deck.setPitchPercent (10.0);
    pumpMessageThread (150);
    REQUIRE (fixture.deck.getPitchPercent() == Catch::Approx (10.0));
    REQUIRE (fixture.deck.getEffectiveBpm() == Catch::Approx (persistedBpm * 1.10));

    fixture.deck.setPitchPercent (-5.0);
    pumpMessageThread (150);
    REQUIRE (fixture.deck.getEffectiveBpm() == Catch::Approx (persistedBpm * 0.95));

    // De volta a zero, volta ao valor persistido no banco.
    fixture.deck.setPitchPercent (0.0);
    pumpMessageThread (150);
    REQUIRE (fixture.deck.getPitchPercent() == Catch::Approx (0.0));
    REQUIRE (fixture.deck.getEffectiveBpm() == Catch::Approx (persistedBpm));
}

//==============================================================================
TEST_CASE ("BPM exibido: o caminho tardio nao e desfeito pela grade",
           "[deck][bpm][display]")
{
    DeckFixture fixture;

    const double persistedBpm = 139.9827536648462;

    // Faixa carregada no deck (o BPM persistido ja entrou pelo caminho normal).
    fixture.deck.loadFile (juce::URL (silentAudioFile()), persistedBpm,
                           juce::String ("Apollo Four Forty"),
                           juce::String ("Charlie's Angels 2000"),
                           juce::String ("9A"));
    pumpMessageThread (300);

    // A analise termina com a faixa ja no deck: o MainComponent publica o
    // resultado novo (BPM persistido) e a grade activa. Antes esta sequencia
    // acabava SEMPRE no BPM da grade.
    fixture.deck.applyLateBpm (persistedBpm);
    fixture.deck.applyLateGrid (userEditedGridAt145());
    pumpMessageThread (100);

    REQUIRE (fixture.player.getBpm() == Catch::Approx (persistedBpm));
    REQUIRE (fixture.deck.getEffectiveBpm() == Catch::Approx (persistedBpm));
}

//==============================================================================
TEST_CASE ("BPM exibido: sem grade o jog mantem o BPM persistido",
           "[deck][bpm][display]")
{
    DeckFixture fixture;

    const double persistedBpm = 131.94546254214927;   // faixa 11, a outra da captura

    // Grade vazia = faixa sem grade no banco (possivel e normal).
    fixture.deck.loadFile (juce::URL (silentAudioFile()), persistedBpm,
                           juce::String ("Chemical Brothers"),
                           juce::String ("Out Of Control"),
                           juce::String ("5A"), BeatGrid {});
    pumpMessageThread (300);

    REQUIRE (fixture.player.getBpm() == Catch::Approx (persistedBpm));
    REQUIRE (fixture.deck.getEffectiveBpm() == Catch::Approx (persistedBpm));
    REQUIRE (! fixture.deck.getActiveGrid().isValid());
}

//==============================================================================
// A4 (plano de correcoes 2026-12-28): o contrato que o callback tardio do
// MainComponent depende — grade INVALIDA recebida no caminho tardio LIMPA a
// grade antiga do deck, em vez de a manter.
//
// Com a correcao A4 na base de dados, uma reanalise de conteudo alterado
// sem grade nova REMOVE a grade antiga; o callback tardio le a grade do
// banco (fonte da verdade) e entrega uma grade invalida ao deck. Antes
// disso, a linha mista do banco fazia o callback aplicar BPM novo + grade
// antiga ao deck — a incoerencia concreta que o plano descreve.
//
// GUARDA (sem RED neste TU): o comportamento do deck ja era este —
// `applyBeatGrid` atribui a grade recebida incondicionalmente. O RED do A4
// vive na base de dados (tests/test_library_database.cpp, [A4-mista]);
// este caso fixa o contrato de que a correcao la depende, e foi verificado
// por inspecao + execucao, nao por falha previa.
TEST_CASE ("A4: caminho tardio sem grade no banco limpa a grade antiga do deck",
           "[deck][bpm][display][A4-guard]")
{
    DeckFixture fixture;

    const double oldBpm = 139.9827536648462;

    // Faixa carregada COM a grade antiga (o estado do deck antes da
    // reanalise do conteudo alterado terminar).
    fixture.deck.loadFile (juce::URL (silentAudioFile()), oldBpm,
                           juce::String ("Apollo Four Forty"),
                           juce::String ("Charlie's Angels 2000"),
                           juce::String ("9A"), userEditedGridAt145());
    pumpMessageThread (300);
    REQUIRE (fixture.deck.getActiveGrid().isValid());

    // A analise termina: BPM novo + SEM grade (o banco ja nao tem a grade
    // antiga — ela descrevia outro conteudo e foi removida pela correcao
    // A4; o callback entrega exatamente o que le do banco).
    const double newBpm = 90.0;
    fixture.deck.applyLateBpm (newBpm);
    fixture.deck.applyLateGrid (BeatGrid {});
    pumpMessageThread (100);

    REQUIRE (fixture.player.getBpm() == Catch::Approx (newBpm));
    REQUIRE (fixture.deck.getEffectiveBpm() == Catch::Approx (newBpm));
    REQUIRE_FALSE (fixture.deck.getActiveGrid().isValid());   // grade antiga limpa
}
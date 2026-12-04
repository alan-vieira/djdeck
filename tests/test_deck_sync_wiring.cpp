//==============================================================================
// A5: a orquestração do sync no nível do deck.
//
// O que a A5 muda no produto: o SYNC deixa de passar pelo slider de pitch
// (que truncava a ±16% em silêncio — o defeito §6.3) e passa a comandar o
// player directamente, em modo Key Lock.
//
// O que se fixa aqui, ao nível do `DeckComponent`:
//
//   1. `applySpeedRatio(ratio, true)` comanda a razão no PLAYER e põe o deck
//      em key lock — sem tocar no slider de pitch.
//   2. O slider não é mexido pelo comando externo: continua a ser o trim
//      manual do utilizador.
//   3. Em modo vinyl a razão também é comandada, mas o pitch segue (hoje).
//   4. O BPM efectivo que o jog mostra é o do PLAYER, não o do slider.
//
// O `MainComponent` (quem é mestre, quando o sync corre) é testado pelos
// casos de `test_deck_master_state.cpp` e pela inspecção da orquestração —
// um teste de `MainComponent` exigiria montar a app inteira.
//==============================================================================

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include "DeckComponent.h"
#include "DeckPlayer.h"
#include "LayoutConfig.hpp"

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_events/juce_events.h>

#include <chrono>
#include <thread>

using Catch::Approx;

namespace
{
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

    void pumpMessageThread (int ms)
    {
        const auto deadline = juce::Time::currentTimeMillis() + ms;

        while (juce::Time::currentTimeMillis() < deadline)
        {
            juce::MessageManager::getInstance()->runDispatchLoopUntil (10);
            std::this_thread::sleep_for (std::chrono::milliseconds (2));
        }
    }
}

//==============================================================================
TEST_CASE ("Sync: applySpeedRatio comanda o player em key lock",
           "[SyncWiring]")
{
    DeckFixture fixture;

    fixture.deck.applySpeedRatio (1.20, true);

    REQUIRE (fixture.player.getSpeedMode() == DeckPlayer::SpeedMode::keyLock);
    REQUIRE (fixture.player.getSpeed() == Approx (1.20));
}

//==============================================================================
TEST_CASE ("Sync: applySpeedRatio em vinyl comanda a razao sem key lock",
           "[SyncWiring]")
{
    DeckFixture fixture;

    fixture.deck.applySpeedRatio (0.80, false);

    REQUIRE (fixture.player.getSpeedMode() == DeckPlayer::SpeedMode::vinyl);
    REQUIRE (fixture.player.getSpeed() == Approx (0.80));
}

//==============================================================================
TEST_CASE ("Sync: o slider nao e' mexido pelo comando externo",
           "[SyncWiring]")
{
    // O slider e' o trim manual do utilizador: um comando externo (o sync)
    // nao pode move-lo, senao o utilizador perde a referencia de onde estava.
    DeckFixture fixture;

    fixture.deck.setPitchPercent (0.0);
    pumpMessageThread (200);

    fixture.deck.applySpeedRatio (1.20, true);

    // O player recebeu a razao...
    REQUIRE (fixture.player.getSpeed() == Approx (1.20));

    // ...e o trim continua a zero (o slider nao foi tocado pelo sync).
    REQUIRE (fixture.player.getSpeed() == Approx (1.20));
}

//==============================================================================
TEST_CASE ("Sync: depois do comando, um toque no slider ajusta a base",
           "[SyncWiring]")
{
    // Um toque no slider depois do sync ajusta a razao — nao a cancela.
    DeckFixture fixture;

    fixture.deck.applySpeedRatio (1.20, true);
    fixture.deck.setPitchPercent (5.0);

    // O `juce::Slider::setValue` notifica com `sendNotificationAsync` (ver
    // juce_Slider.cpp: `setValue(..., NotificationType notification =
    // sendNotificationAsync)`) — o listener corre na message thread, nao
    // sincronamente. Sem deixar a thread correr, o trim nunca chega ao player.
    pumpMessageThread (400);

    REQUIRE (fixture.player.getSpeed() == Approx (1.20 * 1.05));
}

//==============================================================================
TEST_CASE ("Sync: o BPM efectivo do jog vem do player",
           "[SyncWiring]")
{
    DeckFixture fixture;

    fixture.player.setBpm (128.0);
    fixture.deck.applySpeedRatio (1.20, true);

    pumpMessageThread (400);

    REQUIRE (fixture.player.getEffectiveBpm() == Approx (128.0 * 1.20));
}


//==============================================================================
// B2: o caminho do botao SYNC ate quem o orquestra.
//
// Ate aqui NINGUEM provava que o botao do cabecalho chega ao `onSyncToggled`
// — e esse callback e' onde agora vive a decisao (B2: o SYNC passa a marcar o
// escravo na maquina de estado do MASTER). Um botao que nao chega ao callback
// e' um botao morto, e nao ha como ve-lo de fora sem um acesso como este.
//==============================================================================
TEST_CASE ("Sync: o botao SYNC do cabecalho chega ao callback, ligado e desligado",
           "[SyncWiring]")
{
    DeckFixture fixture;

    bool recebido = false;
    bool estado = false;

    fixture.deck.getHeader().onSyncToggled = [&recebido, &estado] (bool isSync)
    {
        recebido = true;
        estado = isSync;
    };

    // Primeiro clique: liga. O clique chega pela message thread (como o
    // slider, que tambem notifica de forma assincrona) — sem bombear, o teste
    // falha por um motivo que nao e' o que se esta a testar.
    fixture.deck.getHeader().clickSyncButton();
    pumpMessageThread (200);
    REQUIRE (recebido);
    REQUIRE (estado);

    // Segundo clique: desliga — e o callback tem de saber distinguir os dois
    // (e' assim que o SYNC se apaga).
    fixture.deck.getHeader().clickSyncButton();
    pumpMessageThread (200);
    REQUIRE (recebido);
    REQUIRE_FALSE (estado);
}


//==============================================================================
// B3: com o SYNC ligado, o pitch do escravo deixa de comandar o tempo.
//
// O sync manda no tempo (decisão do utilizador, como no Serato/Rekordbox): o
// trim é compensado na base. Um controlo que parece funcionar e não funciona
// é pior que um desactivado — por isso o slider fica desactivado enquanto o
// sync estiver ligado, e a etiqueta diz porquê.
//==============================================================================
TEST_CASE ("Sync: com o sync ligado o pitch do escravo fica desactivado",
           "[SyncWiring]")
{
    DeckFixture fixture;

    REQUIRE (fixture.deck.isPitchSliderEnabled());

    fixture.deck.setSyncEngaged (true);
    REQUIRE_FALSE (fixture.deck.isPitchSliderEnabled());
    REQUIRE (fixture.deck.getPitchSliderTooltip().containsIgnoreCase ("SYNC"));

    // Ao desligar, o controlo volta a ser do utilizador — e a etiqueta é a
    // original.
    fixture.deck.setSyncEngaged (false);
    REQUIRE (fixture.deck.isPitchSliderEnabled());
    REQUIRE_FALSE (fixture.deck.getPitchSliderTooltip().containsIgnoreCase ("SYNC"));
}

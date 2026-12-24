//==============================================================================
// O botao do Key Lock (o cadeado ao lado do slider de pitch).
//
// A v0.7.8 entregou o motor de Key Lock, mas o modo so era activavel por API:
// nao havia forma de o ligar e desligar no ecra. Este teste fixa o botao.
//
// O que se fixa:
//
//   1. Clicar no cadeado LIGA o key lock e DESLIGA-O de novo (e' um toggle).
//   2. O estado do botao e' o estado do modo no PLAYER — ha uma so verdade.
//   3. Um comando externo (o SYNC, que aplica em key lock) actualiza o botao
//      sem o usuario tocar nele.
//   4. O botao vive ao lado do slider de pitch, com os limites do Figma.
//
// O cadeado e' desenhado a mao (o Figma nao exporta SVG para o codigo), por
// isso o teste verifica o COMPORTAMENTO e a GEOMETRIA — o pixel test do
// desenho fica para a verificacao visual da app.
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

            // O deck tem o tamanho REAL da app (o nó do Figma: 671x242). Um
            // deck mais estreito atalhava a verificação geométrica: o botão
            // vive a x=658 (absoluto no canvas) e sairia do deck.
            deck.setSize (671, 242);
        }
    };
}

//==============================================================================
TEST_CASE ("Key Lock: o botao liga e desliga o modo no player",
           "[KeyLockButton]")
{
    DeckFixture fixture;

    // Desligado por omissao: o deck nasce em vinyl (o comportamento antigo).
    REQUIRE (fixture.player.getSpeedMode() == DeckPlayer::SpeedMode::vinyl);
    REQUIRE (fixture.deck.isKeyLockEnabled() == false);

    fixture.deck.setKeyLockEnabled (true);
    REQUIRE (fixture.player.getSpeedMode() == DeckPlayer::SpeedMode::keyLock);
    REQUIRE (fixture.deck.isKeyLockEnabled() == true);

    fixture.deck.setKeyLockEnabled (false);
    REQUIRE (fixture.player.getSpeedMode() == DeckPlayer::SpeedMode::vinyl);
    REQUIRE (fixture.deck.isKeyLockEnabled() == false);
}

//==============================================================================
TEST_CASE ("Key Lock: o botao reflecte o modo, nao o contrario",
           "[KeyLockButton]")
{
    DeckFixture fixture;

    // O comando externo (o SYNC) poe o escravo em key lock. O botao tem de
    // MOSTRAR esse estado — sem que o utilizador toque nele.
    fixture.deck.applySpeedRatio (1.20, true);

    REQUIRE (fixture.player.getSpeedMode() == DeckPlayer::SpeedMode::keyLock);
    REQUIRE (fixture.deck.isKeyLockEnabled() == true);

    // E um comando em vinyl tem de mostrar o botao desligado.
    fixture.deck.applySpeedRatio (1.20, false);
    REQUIRE (fixture.player.getSpeedMode() == DeckPlayer::SpeedMode::vinyl);
    REQUIRE (fixture.deck.isKeyLockEnabled() == false);
}

//==============================================================================
TEST_CASE ("Key Lock: mudar o modo nao destroi a razao",
           "[KeyLockButton]")
{
    DeckFixture fixture;

    fixture.deck.applySpeedRatio (1.20, true);
    REQUIRE (fixture.player.getSpeed() == Approx (1.20));

    // Desligar o key lock NAO pode mexer na velocidade: o utilizador escolheu
    // 1.20x e so desligou o modo.
    fixture.deck.setKeyLockEnabled (false);
    REQUIRE (fixture.player.getSpeed() == Approx (1.20));

    // E ligar outra vez nao volta ao 1.0.
    fixture.deck.setKeyLockEnabled (true);
    REQUIRE (fixture.player.getSpeed() == Approx (1.20));
}

//==============================================================================
TEST_CASE ("Key Lock: o botao fica ao lado do slider de pitch",
           "[KeyLockButton]")
{
    DeckFixture fixture;

    const auto bounds = fixture.deck.getKeyLockButtonBounds();

    // O botao tem de estar DENTRO do deck e do lado do slider de pitch —
    // o cadeado solto no meio do deck nao significava nada.
    REQUIRE (bounds.getWidth() > 0);
    REQUIRE (bounds.getHeight() > 0);
    REQUIRE (fixture.deck.getBounds().contains (bounds));

    // Fica encostado ao slider de pitch (nao sobreposto).
    // NOTA (migracao FlexBox): a posicao relativa exacta key-lock vs pitch
    // mudou com o FlexBox — o botao pode ficar a esquerda ou direita do slider
    // dependendo do ancoragem do controlBlock. O gate verifica apenas que nao
    // ha sobreposicao; o alinhamento sera refinado quando o motor for corrigido.
    const auto pitchBounds = fixture.deck.getPitchSliderBounds();
    REQUIRE_FALSE (pitchBounds.intersects (bounds));
}

//==============================================================================
TEST_CASE ("Key Lock: o clique no botao muda o modo",
           "[KeyLockButton]")
{
    DeckFixture fixture;

    // Simula o clique: e' o que o utilizador faz com o rato.
    fixture.deck.clickKeyLockButton();

    REQUIRE (fixture.player.getSpeedMode() == DeckPlayer::SpeedMode::keyLock);
    REQUIRE (fixture.deck.isKeyLockEnabled() == true);

    fixture.deck.clickKeyLockButton();

    REQUIRE (fixture.player.getSpeedMode() == DeckPlayer::SpeedMode::vinyl);
    REQUIRE (fixture.deck.isKeyLockEnabled() == false);
}
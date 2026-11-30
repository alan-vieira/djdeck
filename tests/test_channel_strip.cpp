//==============================================================================
// Testes de regressao do botao CUE (achado M2 da auditoria 2026-11-30).
// Escritos ANTES do codigo de producao (RED -> GREEN).
//
// M2 — o botao CUE do canal do mixer nao tinha nenhum listener: o clique
//      nao mudava o estado de PFL do deck, e `setCueActive()` nao tinha
//      chamadores.
//==============================================================================
#include <catch2/catch_test_macros.hpp>

#include "ChannelStripComponent.h"
#include "DeckPlayer.h"

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_events/juce_events.h>

namespace
{
juce::AudioFormatManager& formatManager()
{
    static juce::AudioFormatManager manager;
    manager.registerBasicFormats();
    return manager;
}

juce::TextButton* findButton (juce::Component& parent, const juce::String& text)
{
    for (auto* child : parent.getChildren())
    {
        if (auto* button = dynamic_cast<juce::TextButton*> (child))
            if (button->getButtonText() == text)
                return button;
    }

    return nullptr;
}

// Um clique e um clique: alterna o estado e entrega a notificacao.
void pumpMessages()
{
    juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
}
}

TEST_CASE ("M2: o botao CUE alterna o estado de PFL do deck", "[hotfix][M2]")
{
    DeckPlayer player { formatManager() };
    ChannelStripComponent strip { &player, false, 0 };

    auto* cue = findButton (strip, "CUE");
    REQUIRE (cue != nullptr);

    // O clique do utilizador tem de chegar ao deck.
    cue->triggerClick();
    pumpMessages();

    REQUIRE (player.isCue());          // <- RED: hoje o deck nunca fica em PFL
    REQUIRE (strip.isCueActive());

    // E um segundo clique volta a desligar.
    cue->triggerClick();
    pumpMessages();

    REQUIRE_FALSE (player.isCue());
    REQUIRE_FALSE (strip.isCueActive());
}

TEST_CASE ("M2: setCueActive propaga o estado ao deck", "[hotfix][M2]")
{
    DeckPlayer player { formatManager() };
    ChannelStripComponent strip { &player, false, 0 };

    strip.setCueActive (true);

    REQUIRE (strip.isCueActive());
    REQUIRE (player.isCue());   // <- RED: hoje so muda o botao

    strip.setCueActive (false);

    REQUIRE_FALSE (strip.isCueActive());
    REQUIRE_FALSE (player.isCue());
}

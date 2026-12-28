//==============================================================================
// Gate de PARIDADE: a geometria que a app executa (resized() dos componentes
// reais) tem de ser EXACTAMENTE a geometria que os testes gateiam
// (DeckLayout / MixerLayout / ChannelStripLayout :: calculate).
//
// Achado 3.1 da auditoria de layout (2026-12-27): o resized() de cada
// componente duplicava a geometria inline e divergia dos motores — reduced(2)
// e arredondamento de zonas diferentes no deck; e nos motores do mixer e do
// canal a geometria era ainda a do modelo Figma antigo, enquanto os
// componentes corriam o mock 10. O gate de pixeis validava codigo que a app
// nao executava.
//
// Este teste fecha o circulo: instancia os componentes REAIS, redimensiona-os
// ao tamanho real da app e compara os bounds de cada filho com a saida do
// motor correspondente. Se alguém voltar a inliner geometria num resized(),
// a paridade rompe e este teste falha.
//==============================================================================

#include <catch2/catch_test_macros.hpp>

#include "DeckComponent.h"
#include "MixerComponent.h"
#include "ChannelStripComponent.h"
#include "DeckLayout.h"
#include "MixerLayout.h"

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_events/juce_events.h>

#include <vector>

namespace
{
    juce::AudioFormatManager& formatManager()
    {
        static juce::AudioFormatManager manager;
        manager.registerBasicFormats();
        return manager;
    }

    template <typename T>
    T* findChild (juce::Component& parent)
    {
        for (auto* child : parent.getChildren())
            if (auto* found = dynamic_cast<T*> (child))
                return found;
        return nullptr;
    }

    juce::Component* findByName (juce::Component& parent, const juce::String& name)
    {
        for (auto* child : parent.getChildren())
            if (child->getName() == name)
                return child;
        return nullptr;
    }
}

//==============================================================================
TEST_CASE ("Paridade: o DeckComponent corre o DeckLayout::calculate",
           "[hotfix][layout-parity]")
{
    juce::AudioThumbnailCache cache { 2 };
    DeckPlayer player { formatManager() };
    DeckComponent deck { 1, false, true, &player, formatManager(), cache };

    // Tamanho REAL do deck no layout desktop (banda 232..506, 1440x900).
    deck.setSize (673, 274);

    // A MESMA chamada que o resized() delega: margem reduced(2) e escala 1.0
    // (a escala global nao e' aplicada — achado 3.2 da auditoria, decisao
    // pendente: remover vs. aplicar).
    const auto expected = djdeck::DeckLayout::calculate (
        deck.getLocalBounds().reduced (2), false, 1.0f);

    auto* header = findChild<DeckHeaderComponent> (deck);
    auto* mini   = findChild<MiniWaveformComponent> (deck);
    auto* jog    = findChild<JogWheelComponent> (deck);
    auto* keyLock = findChild<KeyLockButton> (deck);
    auto* pads   = findChild<HotCuePadsComponent> (deck);

    REQUIRE (header != nullptr);
    REQUIRE (mini != nullptr);
    REQUIRE (jog != nullptr);
    REQUIRE (keyLock != nullptr);
    REQUIRE (pads != nullptr);

    INFO ("header");
    CHECK (header->getBounds() == expected.header);
    INFO ("miniWaveform");
    CHECK (mini->getBounds() == expected.miniWaveform);
    INFO ("jog");
    CHECK (jog->getBounds() == expected.jog);
    INFO ("keyLock");
    CHECK (keyLock->getBounds() == expected.keyLock);
    INFO ("padsZone");
    CHECK (pads->getBounds() == expected.padsZone);

    auto* play  = findByName (deck, "deckPlay");
    auto* cue   = findByName (deck, "deckCue");
    auto* pitch = findByName (deck, "pitch");
    REQUIRE (play != nullptr);
    REQUIRE (cue != nullptr);
    REQUIRE (pitch != nullptr);

    INFO ("play");
    CHECK (play->getBounds() == expected.play);
    INFO ("cue");
    CHECK (cue->getBounds() == expected.cue);
    INFO ("pitch");
    CHECK (pitch->getBounds() == expected.pitch);
}

//==============================================================================
TEST_CASE ("Paridade: o MixerComponent corre o MixerLayout::calculate",
           "[hotfix][layout-parity]")
{
    DeckPlayer playerA { formatManager() };
    DeckPlayer playerB { formatManager() };
    MixerComponent mixer { &playerA, &playerB };

    // Largura REAL do mixer no layout desktop (fixa 94 px, decisao 2026-12-22).
    mixer.setSize (94, 274);

    const auto expected = djdeck::MixerLayout::calculate (mixer.getLocalBounds(), 1.0f);

    // Filhos por tipo (a ordem de getChildren() e' a de addAndMakeVisible:
    // channelA, channelB, crossfader, vuA, vuB).
    std::vector<juce::Component*> strips;
    std::vector<juce::Component*> meters;
    for (auto* child : mixer.getChildren())
    {
        if (dynamic_cast<ChannelStripComponent*> (child) != nullptr)
            strips.push_back (child);
        else if (dynamic_cast<VUMeterComponent*> (child) != nullptr)
            meters.push_back (child);
    }

    REQUIRE (strips.size() == 2);
    REQUIRE (meters.size() == 2);

    auto* cross = findChild<CrossfaderComponent> (mixer);
    REQUIRE (cross != nullptr);

    INFO ("channelA");
    CHECK (strips[0]->getBounds() == expected.channelA);
    INFO ("channelB");
    CHECK (strips[1]->getBounds() == expected.channelB);
    INFO ("vuA");
    CHECK (meters[0]->getBounds() == expected.vuA);
    INFO ("vuB");
    CHECK (meters[1]->getBounds() == expected.vuB);
    INFO ("crossfader");
    CHECK (cross->getBounds() == expected.crossfader);
}

//==============================================================================
TEST_CASE ("Paridade: o ChannelStripComponent corre o ChannelStripLayout::calculate",
           "[hotfix][layout-parity]")
{
    DeckPlayer player { formatManager() };
    ChannelStripComponent strip { &player, false, 0 };

    // Canal REAL do mixer de 94 px: 40 de largura, 274 - 37 (crossfader) de
    // altura.
    strip.setSize (40, 237);

    const auto expected =
        djdeck::ChannelStripLayout::calculate (strip.getLocalBounds(), false, 1.0f);

    // Os cinco knobs, por ordem de insercao: TRIM HIGH MID LOW FILTER.
    std::vector<KnobComponent*> knobs;
    for (auto* child : strip.getChildren())
        if (auto* knob = dynamic_cast<KnobComponent*> (child))
            knobs.push_back (knob);
    REQUIRE (knobs.size() == 5);

    INFO ("knobTrim");
    CHECK (knobs[0]->getBounds() == expected.knobTrim);
    INFO ("knobHigh");
    CHECK (knobs[1]->getBounds() == expected.knobHigh);
    INFO ("knobMid");
    CHECK (knobs[2]->getBounds() == expected.knobMid);
    INFO ("knobLow");
    CHECK (knobs[3]->getBounds() == expected.knobLow);
    INFO ("knobFilter");
    CHECK (knobs[4]->getBounds() == expected.knobFilter);

    // CUE (unico TextButton) e o fader de volume (unico Slider).
    juce::TextButton* cue = nullptr;
    juce::Slider* volume = nullptr;
    for (auto* child : strip.getChildren())
    {
        if (auto* button = dynamic_cast<juce::TextButton*> (child))
            cue = button;
        else if (auto* slider = dynamic_cast<juce::Slider*> (child))
            volume = slider;
    }
    REQUIRE (cue != nullptr);
    REQUIRE (volume != nullptr);

    INFO ("cue");
    CHECK (cue->getBounds() == expected.cue);
    INFO ("volume");
    CHECK (volume->getBounds() == expected.volume);
}
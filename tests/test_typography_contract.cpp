#include <catch2/catch_test_macros.hpp>

#include "LayoutConfig.hpp"

#include <juce_core/juce_core.h>

#ifndef DJDECK_SOURCE_DIR
#error "DJDECK_SOURCE_DIR tem de estar definido no target de testes (CMakeLists)"
#endif

// ============================================================================
// Contrato de tipografia (decisao do utilizador 2026-12-26):
//   familias: Segoe UI (texto) + Consolas (numeros tabulares);
//   jog: BPM 24 bold + pitch 14;
//   display: numero/titulo 16 bold, artista 13, BPM 16 mono bold, tempos 11 mono;
//   browser: linhas 14.
//
// Dois gates: (1) os valores pinados no header gerado -- apanha quem mexer
// nos tokens sem decidir; (2) o layout.json continua a concordar com o header
// -- apanha "editou o JSON mas nao regenerou o LayoutConfig.hpp".
//
// O acesso ao JSON segue o padrao do codebase (BeatThisDetector.cpp):
// juce::var + getDynamicObject()->getProperty().
// ============================================================================

namespace
{
    int weightFor (const juce::String& w)
    {
        return w == "bold" ? static_cast<int> (juce::Font::bold)
                           : static_cast<int> (juce::Font::plain);
    }

    // Propriedade de um objecto JSON; var void se o pai nao for objecto.
    juce::var objAt (const juce::var& parent, const char* name)
    {
        auto* o = parent.getDynamicObject ();
        if (o == nullptr)
            return {};
        return o->getProperty (name);
    }

    void checkRoleSync (const juce::var& roles, const char* name,
                        int headerSize, int headerWeight)
    {
        const auto role = objAt (roles, name);
        INFO ("role " << name);
        CHECK (static_cast<int> (static_cast<double> (objAt (role, "sizePx"))) == headerSize);
        CHECK (weightFor (objAt (role, "weight").toString()) == headerWeight);
    }
}

TEST_CASE ("tipografia: decisoes pinadas no header gerado", "[typography][contract]")
{
    using namespace djdeck::layout;

    CHECK (juce::String (typography::fontFamily) == "Segoe UI");
    CHECK (juce::String (typography::monoFontFamily) == "Consolas");

    CHECK (typography::deckNumberSizePx == 16);
    CHECK (typography::titleSizePx == 16);
    CHECK (typography::artistSizePx == 13);
    CHECK (typography::bpmSizePx == 16);
    CHECK (typography::timeSizePx == 11);
    CHECK (typography::jogBpmSizePx == 24);
    CHECK (typography::jogPitchSizePx == 14);
    CHECK (typography::libraryRowSizePx == 14);

    CHECK (typography::deckNumberWeight == static_cast<int> (juce::Font::bold));
    CHECK (typography::titleWeight == static_cast<int> (juce::Font::bold));
    CHECK (typography::bpmWeight == static_cast<int> (juce::Font::bold));
    CHECK (typography::artistWeight == static_cast<int> (juce::Font::plain));
    CHECK (typography::timeWeight == static_cast<int> (juce::Font::plain));
    CHECK (typography::jogPitchWeight == static_cast<int> (juce::Font::plain));

    // Tamanhos do jog (bloco components.jogWheel do layout.json).
    CHECK (jogWheel::bpm::sizePx == 24);
    CHECK (jogWheel::pitch::sizePx == 14);
}

TEST_CASE ("layout.json e o header gerado concordam (typography + jogWheel)",
           "[typography][codegen]")
{
    const auto file = juce::File (DJDECK_SOURCE_DIR "/layout.json");
    REQUIRE (file.existsAsFile ());

    const juce::var root = juce::JSON::parse (file.loadFileAsString ());
    REQUIRE (root.isObject ());

    using namespace djdeck::layout;

    const auto ty = objAt (root, "typography");
    REQUIRE (ty.isObject ());
    CHECK (objAt (ty, "fontFamily").toString() == juce::String (typography::fontFamily));
    CHECK (objAt (ty, "monoFontFamily").toString() == juce::String (typography::monoFontFamily));

    const auto roles = objAt (ty, "roles");
    REQUIRE (roles.isObject ());
    checkRoleSync (roles, "deckNumber", typography::deckNumberSizePx, typography::deckNumberWeight);
    checkRoleSync (roles, "title",      typography::titleSizePx,      typography::titleWeight);
    checkRoleSync (roles, "artist",     typography::artistSizePx,     typography::artistWeight);
    checkRoleSync (roles, "bpm",        typography::bpmSizePx,        typography::bpmWeight);
    checkRoleSync (roles, "time",       typography::timeSizePx,       typography::timeWeight);
    checkRoleSync (roles, "jogBpm",     typography::jogBpmSizePx,     typography::jogBpmWeight);
    checkRoleSync (roles, "jogPitch",   typography::jogPitchSizePx,   typography::jogPitchWeight);
    checkRoleSync (roles, "libraryRow", typography::libraryRowSizePx, typography::libraryRowWeight);

    const auto jw = objAt (objAt (root, "components"), "jogWheel");
    REQUIRE (jw.isObject ());
    INFO ("components.jogWheel.bpm");
    CHECK (static_cast<int> (static_cast<double> (objAt (objAt (jw, "bpm"), "sizePx"))) == jogWheel::bpm::sizePx);
    INFO ("components.jogWheel.pitch");
    CHECK (static_cast<int> (static_cast<double> (objAt (objAt (jw, "pitch"), "sizePx"))) == jogWheel::pitch::sizePx);
}
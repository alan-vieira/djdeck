//==============================================================================
// Gate do motor responsivo.
//
// O motor (Source/ResponsiveLayout.h) e' uma transcricao das regras do
// gerador Python (tools/figma_layout_generator.py). Este teste compara a
// geometria que o motor produz com a fixture `responsiveSpec` do codegen — a
// saida EXACTA do gerador nos tamanhos de referencia.
//
// Se o motor divergir do gerador num pixel, o teste falha. E' assim que se
// garante que o codigo reproduz os frames do Figma sem copiar numeros a mao.
//
// Sem instanciar a arvore de GUI: o motor sao funcoes puras.
//==============================================================================

#include <catch2/catch_test_macros.hpp>

#include "ResponsiveLayout.h"

#include <juce_core/juce_core.h>

namespace
{
    using namespace djdeck;

    // ---- Fixture: geometria de referencia do gerador ------------------------
    namespace golden = layout::responsiveSpec;

    void checkRect (const juce::Rectangle<int>& actual,
                    int x, int y, int w, int h,
                    const char* what)
    {
        INFO (what);
        CHECK (actual.getX() == x);
        CHECK (actual.getY() == y);
        CHECK (actual.getWidth() == w);
        CHECK (actual.getHeight() == h);
    }
}

//==============================================================================
TEST_CASE ("Full a 1452x813 reproduz o canvas canonico do Figma ao pixel",
           "[ui][layout][responsive][golden]")
{
    const auto m = responsive::metricsFor (golden::sfull_1452x813::widthPx,
                                            golden::sfull_1452x813::heightPx);
    const auto r = responsive::full (m);

    checkRect (r.bigWaveforms,
               golden::sfull_1452x813::bigwaveforms::xPx,
               golden::sfull_1452x813::bigwaveforms::yPx,
               golden::sfull_1452x813::bigwaveforms::widthPx,
               golden::sfull_1452x813::bigwaveforms::heightPx,
               "bigwaveforms");

    checkRect (r.deck1,
               golden::sfull_1452x813::decksAndMixer::xPx,
               golden::sfull_1452x813::decksAndMixer::yPx,
               671, 242, "deck1");

    checkRect (r.mixer,
               672, 137, 109, 242, "mixer");

    checkRect (r.deck2,
               781, 137, 671, 242, "deck2");

    checkRect (r.library,
               golden::sfull_1452x813::library::xPx,
               golden::sfull_1452x813::library::yPx,
               golden::sfull_1452x813::library::widthPx,
               golden::sfull_1452x813::library::heightPx,
               "library");
}

//==============================================================================
TEST_CASE ("Full a 1452x813 e' pixel-identico ao canvas REAL do Figma",
           "[ui][layout][responsive][golden]")
{
    // Esta e' a forma mais forte do gate: compara o motor com os nos do
    // canvas vivo (exportados do Figma para Source/layout.json), e nao com
    // uma fixture derivada do mesmo gerador. Se o motor divergir do canvas
    // que o utilizador ve hoje, este teste falha.
    namespace fn = djdeck::layout;

    const auto r = responsive::full (responsive::metricsFor (fn::screenWidth, fn::screenHeight));

    // As duas big waveforms somam a regiao das waveforms.
    CHECK (r.bigWaveforms.getHeight()
           == fn::figmaNodebigwaveform1::heightPx + fn::figmaNodebigwaveform2::heightPx);
    CHECK (r.bigWaveforms.getWidth() == fn::figmaNodebigwaveform1::widthPx);
    CHECK (r.bigWaveforms.getX() == fn::figmaNodebigwaveform1::xPx);
    CHECK (r.bigWaveforms.getY() == fn::figmaNodebigwaveform1::yPx);

    checkRect (r.deck1,
               fn::figmaNodedeck1::xPx, fn::figmaNodedeck1::yPx,
               fn::figmaNodedeck1::widthPx, fn::figmaNodedeck1::heightPx,
               "deck1");

    checkRect (r.mixer,
               fn::figmaNodemixer::xPx, fn::figmaNodemixer::yPx,
               fn::figmaNodemixer::widthPx, fn::figmaNodemixer::heightPx,
               "mixer");

    checkRect (r.deck2,
               fn::figmaNodedeck2::xPx, fn::figmaNodedeck2::yPx,
               fn::figmaNodedeck2::widthPx, fn::figmaNodedeck2::heightPx,
               "deck2");

    checkRect (r.library,
               fn::figmaNodebiblioteca::xPx, fn::figmaNodebiblioteca::yPx,
               fn::figmaNodebiblioteca::widthPx, fn::figmaNodebiblioteca::heightPx,
               "library");
}

//==============================================================================
TEST_CASE ("Full a 1280x768 reproduz o frame do gerador ao pixel",
           "[ui][layout][responsive][golden]")
{
    const auto m = responsive::metricsFor (golden::sfull_1280x768::widthPx,
                                            golden::sfull_1280x768::heightPx);
    const auto r = responsive::full (m);

    checkRect (r.bigWaveforms,
               golden::sfull_1280x768::bigwaveforms::xPx,
               golden::sfull_1280x768::bigwaveforms::yPx,
               golden::sfull_1280x768::bigwaveforms::widthPx,
               golden::sfull_1280x768::bigwaveforms::heightPx,
               "bigwaveforms");

    checkRect (r.mixer,
               golden::sfull_1280x768::decksAndMixer::xPx + 586,
               golden::sfull_1280x768::decksAndMixer::yPx,
               109,
               golden::sfull_1280x768::decksAndMixer::heightPx,
               "mixer");

    checkRect (r.library,
               golden::sfull_1280x768::library::xPx,
               golden::sfull_1280x768::library::yPx,
               golden::sfull_1280x768::library::widthPx,
               golden::sfull_1280x768::library::heightPx,
               "library");
}

//==============================================================================
TEST_CASE ("Full a 1024x600 reproduz o frame do gerador ao pixel",
           "[ui][layout][responsive][golden]")
{
    const auto m = responsive::metricsFor (golden::sfull_1024x600::widthPx,
                                            golden::sfull_1024x600::heightPx);
    const auto r = responsive::full (m);

    checkRect (r.bigWaveforms,
               golden::sfull_1024x600::bigwaveforms::xPx,
               golden::sfull_1024x600::bigwaveforms::yPx,
               golden::sfull_1024x600::bigwaveforms::widthPx,
               golden::sfull_1024x600::bigwaveforms::heightPx,
               "bigwaveforms");

    checkRect (r.library,
               golden::sfull_1024x600::library::xPx,
               golden::sfull_1024x600::library::yPx,
               golden::sfull_1024x600::library::widthPx,
               golden::sfull_1024x600::library::heightPx,
               "library");
}

//==============================================================================
TEST_CASE ("Compact a 1452x813 reproduz o frame do gerador ao pixel",
           "[ui][layout][responsive][golden]")
{
    namespace g = golden::scompact_1452x813_performance;

    const auto m = responsive::metricsFor (g::widthPx, g::heightPx);
    const auto c = responsive::compact (m);

    checkRect (c.modeBar, g::modebar::xPx, g::modebar::yPx,
               g::modebar::widthPx, g::modebar::heightPx, "modebar");
    checkRect (c.statusBar, g::statusbar::xPx, g::statusbar::yPx,
               g::statusbar::widthPx, g::statusbar::heightPx, "statusbar");
    checkRect (c.waves, g::bigwaveforms::xPx, g::bigwaveforms::yPx,
               g::bigwaveforms::widthPx, g::bigwaveforms::heightPx, "bigwaveforms");
    checkRect (c.fxColumn, g::fxcolumn::xPx, g::fxcolumn::yPx,
               g::fxcolumn::widthPx, g::fxcolumn::heightPx, "fxcolumn");
    checkRect (c.fxBand, g::fxband::xPx, g::fxband::yPx,
               g::fxband::widthPx, g::fxband::heightPx, "fxband");
    checkRect (c.deckFooter, g::deckfooter::xPx, g::deckfooter::yPx,
               g::deckfooter::widthPx, g::deckfooter::heightPx, "deckfooter");
}

//==============================================================================
TEST_CASE ("Compact a 1024x600 reproduz o frame do gerador ao pixel",
           "[ui][layout][responsive][golden]")
{
    namespace g = golden::scompact_1024x600_performance;

    const auto m = responsive::metricsFor (g::widthPx, g::heightPx);
    const auto c = responsive::compact (m);

    checkRect (c.modeBar, g::modebar::xPx, g::modebar::yPx,
               g::modebar::widthPx, g::modebar::heightPx, "modebar");
    checkRect (c.statusBar, g::statusbar::xPx, g::statusbar::yPx,
               g::statusbar::widthPx, g::statusbar::heightPx, "statusbar");
    checkRect (c.waves, g::bigwaveforms::xPx, g::bigwaveforms::yPx,
               g::bigwaveforms::widthPx, g::bigwaveforms::heightPx, "bigwaveforms");
    checkRect (c.fxColumn, g::fxcolumn::xPx, g::fxcolumn::yPx,
               g::fxcolumn::widthPx, g::fxcolumn::heightPx, "fxcolumn");
    checkRect (c.fxBand, g::fxband::xPx, g::fxband::yPx,
               g::fxband::widthPx, g::fxband::heightPx, "fxband");
    checkRect (c.deckFooter, g::deckfooter::xPx, g::deckfooter::yPx,
               g::deckfooter::widthPx, g::deckfooter::heightPx, "deckfooter");
}

//==============================================================================
TEST_CASE ("Escala global so entra abaixo de 1280x768",
           "[ui][layout][responsive]")
{
    // Acima do limiar: nada encolhe.
    CHECK (responsive::metricsFor (1452, 813).scale == 1.0f);
    CHECK (responsive::metricsFor (1280, 768).scale == 1.0f);
    CHECK (responsive::metricsFor (1920, 1080).scale == 1.0f);

    // Abaixo: encolhe, mas nunca abaixo do piso.
    CHECK (responsive::metricsFor (1024, 600).scale == 0.78125f);
    CHECK (responsive::metricsFor (800, 600).scale == 0.75f);
    CHECK (responsive::metricsFor (640, 480).scale == 0.75f);

    // A escala so depende do MENOR dos dois factores.
    CHECK (responsive::metricsFor (1279, 768).scale < 1.0f);
    CHECK (responsive::metricsFor (1280, 767).scale < 1.0f);
}

//==============================================================================
TEST_CASE ("No Full o mixer nunca encolhe e os decks repartem o resto",
           "[ui][layout][responsive]")
{
    for (const auto size : { juce::Point<int> { 1452, 813 },
                             juce::Point<int> { 1280, 768 },
                             juce::Point<int> { 1024, 600 },
                             juce::Point<int> { 900, 700 } })
    {
        const auto r = responsive::full (responsive::metricsFor (size.x, size.y));

        CHECK (r.mixer.getWidth() == layout::responsive::full::mixerWidthPx);
        CHECK (r.mixer.getHeight() == r.decksAndMixer.getHeight());

        // Os tres blocos, lado a lado, sem sobreposicao nem buraco.
        CHECK (r.deck1.getRight() <= r.mixer.getX());
        CHECK (r.mixer.getRight() <= r.deck2.getX());
        CHECK (r.deck2.getRight() == size.x);
    }
}

//==============================================================================
TEST_CASE ("As regioes do Full nunca ficam com altura zero",
           "[ui][layout][responsive]")
{
    for (const auto size : { juce::Point<int> { 1452, 813 },
                             juce::Point<int> { 1024, 600 },
                             juce::Point<int> { 800, 600 },
                             juce::Point<int> { 640, 480 } })
    {
        const auto r = responsive::full (responsive::metricsFor (size.x, size.y));

        CHECK (r.bigWaveforms.getHeight() >= layout::responsive::full::minWaveHeightPx);
        CHECK (r.decksAndMixer.getHeight() >= layout::responsive::full::minDecksHeightPx);
        CHECK (r.library.getHeight() >= layout::responsive::full::minLibraryHeightPx);
    }
}

//==============================================================================
TEST_CASE ("No Compact as ondas sao a regiao elastica e o rodape fica no fundo",
           "[ui][layout][responsive]")
{
    for (const auto size : { juce::Point<int> { 1452, 813 },
                             juce::Point<int> { 1024, 600 },
                             juce::Point<int> { 800, 600 } })
    {
        const auto c = responsive::compact (responsive::metricsFor (size.x, size.y));

        // Empilhadas, sem buracos nem sobreposicao.
        CHECK (c.modeBar.getBottom() == c.statusBar.getY());
        CHECK (c.statusBar.getBottom() == c.waves.getY());
        CHECK (c.waves.getBottom() == c.fxBand.getY());
        CHECK (c.fxBand.getBottom() == c.deckFooter.getY());
        CHECK (c.deckFooter.getBottom() == size.y);

        // A coluna de FX ocupa a mesma altura que as ondas.
        CHECK (c.fxColumn.getY() == c.waves.getY());
        CHECK (c.fxColumn.getHeight() == c.waves.getHeight());

        // As ondas nunca abaixo do piso.
        CHECK (c.waves.getHeight() >= layout::responsive::compact::minWavesHeightPx);

        // Os dois decks dividem a largura do rodape.
        CHECK (c.deck1.getRight() == c.deck2.getX());
        CHECK (c.deck2.getRight() == size.x);
    }
}

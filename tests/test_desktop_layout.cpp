#include <catch2/catch_test_macros.hpp>

#include "ResponsiveLayout.h"

#include <juce_gui_basics/juce_gui_basics.h>

// ============================================================================
// Fase 2 do plano de migracao (layout desktop 1440x900): gate estrutural das
// bandas raiz no padrao do sandbox flexbox_juce (tests/LayoutTests.cpp).
//
// NAO instancia o MainComponent real: o construtor abre a base de dados da
// biblioteca e inicializa audio. O gate usa componentes-standalone dentro de
// um host e o motor responsivo (responsive::RootLayout::full) — a mesma
// estrutura FlexBox que a producao posiciona (MainComponent::resized()
// delega no motor desde o commit 24cf7cf).
//
// Contrato (guia de migracao seccao 1 + HANDOFF sec. 4 do sandbox):
//   bigWaveforms  FIXA 232 (2 x 116)
//   decksAndMixer FIXA 274: deck (W-94)/2 | mixer 94 FIXO | deck (W-94)/2
//   biblioteca    FLEX  = resto da altura (piso 120), arvore 218 | tracklist
// ============================================================================

namespace
{
    using djdeck::responsive::LayoutMetrics;
    using djdeck::responsive::RootLayout;

    // Host + cinco standalone (bandas e decks), como os contentores do
    // sandbox; o motor posiciona-os via FlexBox dentro do host.
    struct BandRig
    {
        juce::Component host;
        juce::Component bigWaveforms, deck1, mixer, deck2, library;

        BandRig()
        {
            host.addAndMakeVisible (bigWaveforms);
            host.addAndMakeVisible (deck1);
            host.addAndMakeVisible (mixer);
            host.addAndMakeVisible (deck2);
            host.addAndMakeVisible (library);
        }

        RootLayout run (int w, int h)
        {
            host.setSize (w, h);
            const LayoutMetrics m = djdeck::responsive::metricsFor (w, h);
            return RootLayout::full (m, &bigWaveforms, &deck1, &mixer,
                                     &deck2, &library);
        }
    };
} // namespace

TEST_CASE ("Bandas raiz do layout desktop: 232 fixa | 274 fixa | biblioteca flex",
           "[ui][layout][desktop]")
{
    BandRig rig;

    // ---- 1440x900 (design canonico) ----
    {
        const auto r = rig.run (1440, 900);
        CHECK (r.bigWaveforms == juce::Rectangle<int> (0, 0, 1440, 232));
        CHECK (r.decksAndMixer == juce::Rectangle<int> (0, 232, 1440, 274));
        CHECK (r.library == juce::Rectangle<int> (0, 506, 1440, 394));
    }

    // ---- 1024x640 (piso de janela) ----
    {
        const auto r = rig.run (1024, 640);
        CHECK (r.bigWaveforms == juce::Rectangle<int> (0, 0, 1024, 232));
        CHECK (r.decksAndMixer == juce::Rectangle<int> (0, 232, 1024, 274));
        CHECK (r.library == juce::Rectangle<int> (0, 506, 1024, 134));
    }

    // ---- 800x600 e 640x480 (degradado: bandas mantem-se, biblioteca no
    // piso de 120 - o FlexBox sobrepoem-se de proposito nestes limites) ----
    {
        const auto r = rig.run (800, 600);
        CHECK (r.bigWaveforms.getHeight() == 232);
        CHECK (r.decksAndMixer.getHeight() == 274);
        CHECK (r.library.getHeight() >= 120);
    }
}

TEST_CASE ("Linha decks+mixer: mixer 94 FIXO, decks (W-94)/2, full bleed",
           "[ui][layout][desktop]")
{
    BandRig rig;

    struct Case { int width; int deck; };
    // Larguras pares apos subtrair o mixer (divisao exata, sem px impara).
    const Case cases[] = { { 1440, 673 }, { 1280, 593 }, { 1024, 465 },
                           { 1200, 553 }, { 1366, 636 }, { 1540, 723 } };

    for (const auto& c : cases)
    {
        const auto r = rig.run (c.width, 900);
        INFO ("largura " << c.width);

        CHECK (r.deck1 == juce::Rectangle<int> (0, 232, c.deck, 274));
        CHECK (r.mixer == juce::Rectangle<int> (c.deck, 232, 94, 274));
        CHECK (r.deck2 == juce::Rectangle<int> (c.deck + 94, 232, c.deck, 274));

        // Full bleed: sem margens nem gaps; a soma fecha a largura.
        CHECK (r.deck1.getWidth() + r.mixer.getWidth() + r.deck2.getWidth()
               == c.width);
        CHECK (r.deck1.getX() == 0);
        CHECK (r.deck2.getRight() == c.width);
    }
}

TEST_CASE ("Biblioteca: arvore 218 FIXA | tracklist flex (resto)",
           "[ui][layout][desktop]")
{
    BandRig rig;

    const auto r = rig.run (1440, 900);
    // A biblioteca e' um standalone neste gate; a divisao interna 218 | resto
    // vive no LibraryComponent::resized() (gate proprio via treeWidthPx).
    CHECK (r.library.getWidth() == 1440);
    CHECK (r.library.getHeight() == 394);

    // Piso de biblioteca em janelas baixas: nunca abaixo de 120.
    const auto small = rig.run (1024, 640);
    CHECK (small.library.getHeight() >= 120);
}

TEST_CASE ("O motor reproduz a fixture responsiveSpec ao pixel (bandas)",
           "[ui][layout][desktop][gate]")
{
    // Fixture do gerador (layout.json -> LayoutConfig.hpp): as tres seccoes
    // raiz nos tamanhos de referencia. O gate pixel completo (com filhos do
    // deck) vive em test_responsive_layout.cpp; aqui ficam as bandas.
    namespace S = djdeck::layout::responsiveSpec;
    using R = juce::Rectangle<int>;

    BandRig rig;
    const auto check = [](const R& got, int x, int y, int w, int h, const char* what)
    {
        INFO (what);
        CHECK (got == R (x, y, w, h));
    };

    {
        const auto r = rig.run (1440, 900);
        namespace F = S::sfull_1440x900;
        check (r.bigWaveforms,  F::bigwaveforms::xPx,  F::bigwaveforms::yPx,
                F::bigwaveforms::widthPx,  F::bigwaveforms::heightPx,  "bigWaveforms");
        check (r.decksAndMixer, F::decksAndMixer::xPx, F::decksAndMixer::yPx,
                F::decksAndMixer::widthPx, F::decksAndMixer::heightPx, "decksAndMixer");
        check (r.library,       F::library::xPx,       F::library::yPx,
                F::library::widthPx,       F::library::heightPx,       "library");
    }
    {
        const auto r = rig.run (1280, 768);
        namespace F = S::sfull_1280x768;
        check (r.bigWaveforms,  F::bigwaveforms::xPx,  F::bigwaveforms::yPx,
                F::bigwaveforms::widthPx,  F::bigwaveforms::heightPx,  "bigWaveforms");
        check (r.decksAndMixer, F::decksAndMixer::xPx, F::decksAndMixer::yPx,
                F::decksAndMixer::widthPx, F::decksAndMixer::heightPx, "decksAndMixer");
        check (r.library,       F::library::xPx,       F::library::yPx,
                F::library::widthPx,       F::library::heightPx,       "library");
    }
    {
        const auto r = rig.run (1024, 640);
        namespace F = S::sfull_1024x640;
        check (r.bigWaveforms,  F::bigwaveforms::xPx,  F::bigwaveforms::yPx,
                F::bigwaveforms::widthPx,  F::bigwaveforms::heightPx,  "bigWaveforms");
        check (r.decksAndMixer, F::decksAndMixer::xPx, F::decksAndMixer::yPx,
                F::decksAndMixer::widthPx, F::decksAndMixer::heightPx, "decksAndMixer");
        check (r.library,       F::library::xPx,       F::library::yPx,
                F::library::widthPx,       F::library::heightPx,       "library");
    }
}
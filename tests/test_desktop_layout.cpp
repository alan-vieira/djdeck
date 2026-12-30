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
//   decksAndMixer FIXA 274 (grade simetrica, gap=2): deck (W-98)/2 | 2px | mixer 94 FIXO | 2px | deck (W-98)/2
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

TEST_CASE ("Linha decks+mixer: mixer 94 FIXO, grade simetrica (costura 2px de cada lado)",
           "[ui][layout][desktop]")
{
    BandRig rig;

    // Grade simetrica (decisao 2026-12-28): costura de gap px em CADA lado do
    // mixer. decks = (W - 94 - 2*gap)/2; mixer a deck+gap; deck2 a deck+2*gap+94.
    constexpr int gap = 2; // = layout::responsive::full::columnGapPx
    struct Case { int width; int deck; };
    // Larguras inteiras apos subtrair o mixer + as duas costuras (divisao exata).
    const Case cases[] = { { 1440, 671 }, { 1280, 591 }, { 1024, 463 },
                           { 1200, 551 }, { 1366, 634 }, { 1540, 721 } };

    for (const auto& c : cases)
    {
        const auto r = rig.run (c.width, 900);
        INFO ("largura " << c.width);

        CHECK (r.deck1 == juce::Rectangle<int> (0, 232, c.deck, 274));
        CHECK (r.mixer == juce::Rectangle<int> (c.deck + gap, 232, 94, 274));
        CHECK (r.deck2 == juce::Rectangle<int> (c.deck + 2 * gap + 94, 232, c.deck, 274));

        // Grade: as duas costuras de gap px fecham a largura com decks + mixer.
        CHECK (r.deck1.getWidth() + r.mixer.getWidth() + r.deck2.getWidth()
               + 2 * gap == c.width);
        CHECK (r.deck1.getX() == 0);
        CHECK (r.deck2.getRight() == c.width);
        // Costuras explicitas: gap px de CADA lado do mixer.
        CHECK (r.mixer.getX() - r.deck1.getRight() == gap);
        CHECK (r.deck2.getX() - r.mixer.getRight() == gap);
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
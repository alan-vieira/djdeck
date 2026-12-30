#pragma once

//==============================================================================
// Motor de layout responsivo — Full (layout desktop) e Compact.
//
// Layout desktop (design 1440x900, decisao 2026-12-22, sandbox flexbox_juce):
//   Coluna raiz: bigWaveforms  (FIXA 232 = 2 x 116)
//                decksAndMixer (FIXA 274)
//                biblioteca    (flex = resto da altura, piso 120)
//   Linha decks:  deck1 (flex) | mixer (FIXO 94) | deck2 (flex), gap 0
//   Biblioteca:   arvore (FIXA 218) | tracklist (flex)
//
// As regras vivem em djdeck::layout::responsive::full (gerado de
// Source/layout.json via tools/layout_codegen.py) — nenhum numero de
// geometria vivo neste ficheiro.
//
//==============================================================================

#include <juce_graphics/juce_graphics.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "LayoutConfig.hpp"

namespace djdeck
{
    namespace responsive
    {
        //======================================================================
        enum class LayoutMode
        {
            Full,
            Compact
        };

        //======================================================================
        struct LayoutMetrics
        {
            int width = 0;
            int height = 0;
            // Consumido APENAS pelo CompactLayout::compact (alturas das
            // bandas do modo compacto). O encanamento de escala dos
            // COMPONENTES foi removido (achado 3.2 resolvido por remocao,
            // 2026-12-27): os motores de layout recebem 1.0 fixo.
            float scale = 1.0f;
        };

        //======================================================================
        inline LayoutMetrics metricsFor (int width, int height)
        {
            LayoutMetrics m;
            m.width = juce::jmax (1, width);
            m.height = juce::jmax (1, height);

            // Limiar de escala: abaixo de 1280x768 encolhe proporcionalmente.
            if (m.width >= 1280 && m.height >= 768)
            {
                m.scale = 1.0f;
            }
            else
            {
                const auto factor = juce::jmin ((float) m.width / 1280.0f,
                                                (float) m.height / 768.0f);
                m.scale = juce::jlimit (0.75f, 1.0f, factor);
            }

            return m;
        }

        //======================================================================
        /// Layout completo: coluna vertical header | bigWaveforms | decks+mixer | biblioteca.
        /// As secoes crescem proporcionalmente quando a janela e maior que o canonico.
        struct RootLayout
        {
            LayoutMetrics metrics;
            juce::Rectangle<int> bigWaveforms;
            juce::Rectangle<int> decksAndMixer;
            juce::Rectangle<int> deck1;
            juce::Rectangle<int> mixer;
            juce::Rectangle<int> deck2;
            juce::Rectangle<int> library;
            juce::Rectangle<int> libraryTree;
            juce::Rectangle<int> trackTable;

            //------------------------------------------------------------------
            static RootLayout full (const LayoutMetrics& m,
                                    juce::Component* bigWaveformsComp = nullptr,
                                    juce::Component* deck1Comp = nullptr,
                                    juce::Component* mixerComp = nullptr,
                                    juce::Component* deck2Comp = nullptr,
                                    juce::Component* libraryComp = nullptr,
                                    juce::Component* libraryTreeComp = nullptr,
                                    juce::Component* trackTableComp = nullptr)
            {
                RootLayout r;
                r.metrics = m;

                // ---- Bandas verticais (layout desktop 1440x900) ----
                // bigWaveforms e decksAndMixer sao FIXAS; a biblioteca e o
                // resto da altura (flex), com piso. Sem header global: o
                // topo novo tem exactamente tres bandas.
                const auto waveH  = layout::responsive::full::waveHeightPx;
                const auto decksH = layout::responsive::full::decksHeightPx;
                const auto libH   = juce::jmax (layout::responsive::full::minLibraryHeightPx,
                                                m.height - waveH - decksH);

                // ---- Coluna raiz (coluna vertical direcional) ----
                // bigWaveforms (fixa) | decksAndMixer (fixa) | library (flex)
                juce::Component bwPlaceholder;
                juce::Component decksPlaceholder;
                juce::Component libPlaceholder;

                juce::FlexBox root;
                root.flexDirection = juce::FlexBox::Direction::column;
                root.justifyContent = juce::FlexBox::JustifyContent::flexStart;
                root.alignItems = juce::FlexBox::AlignItems::stretch;

                // Big waveforms: FIXA (basis = 232, sem crescer/encolher)
                root.items.add (juce::FlexItem (bigWaveformsComp != nullptr
                                                    ? *bigWaveformsComp
                                                    : bwPlaceholder)
                                    .withFlex (0.0f, 0.0f, (float) waveH));

                // Decks+mixer: FIXA (basis = 274)
                root.items.add (juce::FlexItem (decksPlaceholder)
                                    .withFlex (0.0f, 0.0f, (float) decksH));

                // Biblioteca: flex (cresce/encolhe, basis 0) com piso
                root.items.add (juce::FlexItem (libraryComp != nullptr
                                                    ? *libraryComp
                                                    : libPlaceholder)
                                    .withFlex (1.0f, 1.0f, 0.0f)
                                    .withMinHeight ((float) libH));

                root.performLayout (juce::Rectangle<int> (0, 0, m.width, m.height));

                // ---- Captura bounds da coluna raiz ----
                r.bigWaveforms = bigWaveformsComp != nullptr ? bigWaveformsComp->getBounds()
                                                             : bwPlaceholder.getBounds();
                r.decksAndMixer = decksPlaceholder.getBounds();
                r.library = libraryComp != nullptr ? libraryComp->getBounds()
                                                   : libPlaceholder.getBounds();

                // ================================================================
                // Linha decks + mixer (linha horizontal direcional)
                // Dentro de r.decksAndMixer: deck1 | mixer (fixo 94px) | deck2
                // ================================================================
                const auto mixerW = layout::responsive::full::mixerWidthPx;
                // Separacao SIMETRICA tipo grade (decisao do utilizador
                // 2026-12-28, IMPLEMENTADA): "deck1 | costura 2px | mixer |
                // costura 2px | deck2" -- decks (W - mixer - 2*gap)/2 = 671px
                // a 1440. O fallback subtrai 2*gap; o FlexBox poe spacers de
                // gap (basis = gap) entre deck1|mixer e mixer|deck2; a fixture
                // (responsiveSpec) e regenerada com FULL_GAP = 2 no gerador; o
                // contrato de test_desktop_layout.cpp passou de "full bleed"
                // para grade. As linhas de 1px do MainComponent seguem os
                // bounds do motor (deck1.getRight()/mixer.getRight()).
                // Registado em CHANGELOG [0.10.6].
                const auto gap    = layout::responsive::full::columnGapPx;
                // Separacao simetrica "tipo grade" (decisao 2026-12-28): costura
                // de gap px em CADA lado do mixer -> decks (W - mixer - 2*gap)/2.
                const auto deckW = juce::jmax (0, (r.decksAndMixer.getWidth() - mixerW - 2 * gap) / 2);
                const auto deck2X = deckW + 2 * gap + mixerW;

                juce::FlexBox decksRow;
                decksRow.flexDirection = juce::FlexBox::Direction::row;
                decksRow.justifyContent = juce::FlexBox::JustifyContent::flexStart;
                decksRow.alignItems = juce::FlexBox::AlignItems::stretch;

                // Grade simetrica (decisao 2026-12-28): costura de gap px em
                // CADA lado do mixer. Spacers locais (basis = gap, flex 0) entre
                // deck1|mixer e mixer|deck2; decks (flex 1:1) = (W-mixer-2*gap)/2.
                juce::Component decksGapLeft, decksGapRight;

                // Padrao do sandbox flexbox_juce (LayoutPanels.h): decks com
                // flex 1:1:0 (repartem o resto), mixer FIXO (basis = 94).
                if (deck1Comp != nullptr)
                    decksRow.items.add (juce::FlexItem (*deck1Comp)
                                            .withFlex (1.0f, 1.0f, 0.0f));
                decksRow.items.add (juce::FlexItem (decksGapLeft)
                                        .withFlex (0.0f, 0.0f, (float) gap));
                if (mixerComp != nullptr)
                    decksRow.items.add (juce::FlexItem (*mixerComp)
                                            .withFlex (0.0f, 0.0f, (float) mixerW));
                decksRow.items.add (juce::FlexItem (decksGapRight)
                                        .withFlex (0.0f, 0.0f, (float) gap));
                if (deck2Comp != nullptr)
                    decksRow.items.add (juce::FlexItem (*deck2Comp)
                                            .withFlex (1.0f, 1.0f, 0.0f));

                decksRow.performLayout (r.decksAndMixer);

                r.deck1 = deck1Comp != nullptr ? deck1Comp->getBounds()
                                               : juce::Rectangle<int> (0, r.decksAndMixer.getY(), deckW, decksH);
                r.mixer = mixerComp != nullptr ? mixerComp->getBounds()
                                               : juce::Rectangle<int> (deckW + gap, r.decksAndMixer.getY(),
                                                                       mixerW, decksH);
                r.deck2 = deck2Comp != nullptr ? deck2Comp->getBounds()
                                               : juce::Rectangle<int> (deck2X, r.decksAndMixer.getY(),
                                                                       juce::jmax (0, m.width - deck2X), decksH);

                // ================================================================
                // Biblioteca (linha horizontal direcional)
                // Dentro de r.library: arvore (fixa 218px) | tabela (flex)
                // ================================================================
                const auto treeW = layout::responsive::full::treeWidthPx;

                juce::FlexBox libraryRow;
                libraryRow.flexDirection = juce::FlexBox::Direction::row;
                libraryRow.justifyContent = juce::FlexBox::JustifyContent::flexStart;
                libraryRow.alignItems = juce::FlexBox::AlignItems::stretch;

                // Padrao do sandbox (BrowserArea): sidebar FIXA (basis 218),
                // tracklist flex 1:1:0.
                if (libraryTreeComp != nullptr)
                    libraryRow.items.add (juce::FlexItem (*libraryTreeComp)
                                              .withFlex (0.0f, 0.0f, (float) treeW));
                if (trackTableComp != nullptr)
                    libraryRow.items.add (juce::FlexItem (*trackTableComp)
                                              .withFlex (1.0f, 1.0f, 0.0f));

                libraryRow.performLayout (r.library);

                r.libraryTree = libraryTreeComp != nullptr ? libraryTreeComp->getBounds()
                                                           : juce::Rectangle<int> (0, r.library.getY(),
                                                                                     juce::jmin (treeW, m.width), libH);
                r.trackTable = trackTableComp != nullptr ? trackTableComp->getBounds()
                                                         : juce::Rectangle<int> (r.libraryTree.getRight(), r.library.getY(),
                                                                                 juce::jmax (0, m.width - r.libraryTree.getRight()), libH);

                return r;
            }
        };

        //======================================================================
        /// Layout Compact — anatomia do XDJ-RX3 / Nexus DJ.
        struct CompactLayout
        {
            LayoutMetrics metrics;
            juce::Rectangle<int> modeBar;
            juce::Rectangle<int> statusBar;
            juce::Rectangle<int> waves;
            juce::Rectangle<int> fxColumn;
            juce::Rectangle<int> fxBand;
            juce::Rectangle<int> deckFooter;
            juce::Rectangle<int> deck1;
            juce::Rectangle<int> deck2;
            juce::Rectangle<int> browseOverlay;

            //------------------------------------------------------------------
            static CompactLayout compact (const LayoutMetrics& m,
                                          juce::Component* modeBarComp = nullptr,
                                          juce::Component* statusBarComp = nullptr,
                                          juce::Component* wavesComp = nullptr,
                                          juce::Component* fxColumnComp = nullptr,
                                          juce::Component* fxBandComp = nullptr,
                                          juce::Component* deckFooterComp = nullptr,
                                          juce::Component* deck1Comp = nullptr,
                                          juce::Component* deck2Comp = nullptr)
            {
                CompactLayout c;
                c.metrics = m;

                // modeBar/status/fx band/footer: o chamador posiciona estes
                // componentes a partir dos rectangles devolvidos; compact()
                // so calcula a geometria, por isso os punteiros ficam por usar.
                (void) modeBarComp;
                (void) statusBarComp;
                (void) fxBandComp;
                (void) deckFooterComp;

                const auto scale = m.scale;

                // Regras do gerador (tools/figma_layout_generator.py): fraccoes
                // medidas nas capturas do Nexus, com pisos - lidas de
                // djdeck::layout::responsive::compact (layout.json).
                namespace RC = layout::responsive::compact;

                const auto topbarH = juce::jmax (RC::minTopbarHeightPx,
                                 juce::roundToInt ((float) m.height * RC::topbarHeightFraction * scale));
                const auto statusH = juce::jmax (RC::minStatusHeightPx,
                                 juce::roundToInt ((float) m.height * RC::statusHeightFraction * scale));
                const auto fxbandH = juce::jmax (RC::minFxBandHeightPx,
                                 juce::roundToInt ((float) m.height * RC::fxBandHeightFraction * scale));
                auto       footerH = juce::jmax (RC::minFooterHeightPx,
                                 juce::roundToInt ((float) m.height * RC::footerHeightFraction * scale));

                auto wavesH = m.height - topbarH - statusH - fxbandH - footerH;
                if (wavesH < RC::minWavesHeightPx)
                {
                    wavesH = RC::minWavesHeightPx;
                    footerH = m.height - topbarH - statusH - fxbandH - wavesH;
                }

                const auto wavesTop = topbarH + statusH;
                const auto fxbandTop = wavesTop + wavesH;
                const auto footerTop = fxbandTop + fxbandH;

                const auto fxColW = juce::roundToInt ((float) m.width * RC::fxColumnWidthFraction);

                // ---- Posições verticais (calculadas manualmente, exatas) ----
                c.modeBar = { 0, 0, m.width, topbarH };
                c.statusBar = { 0, topbarH, m.width, statusH };
                c.waves = { 0, wavesTop, m.width, wavesH };
                c.fxBand = { 0, fxbandTop, m.width, fxbandH };
                c.deckFooter = { 0, footerTop, m.width, footerH };

                // ---- Flex Box horizontal: ondas | coluna FX ----
                juce::FlexBox wavesRow;
                wavesRow.flexDirection = juce::FlexBox::Direction::row;
                wavesRow.justifyContent = juce::FlexBox::JustifyContent::flexStart;
                wavesRow.alignItems = juce::FlexBox::AlignItems::stretch;

                juce::Component wavesPlaceholder;
                juce::Component fxColPlaceholder;

                if (wavesComp != nullptr)
                    wavesRow.items.add (juce::FlexItem (*wavesComp)
                                            .withFlex (0.0f)
                                            .withWidth (static_cast<float> (m.width - fxColW))
                                            .withHeight (static_cast<float> (wavesH)));
                else
                    wavesRow.items.add (juce::FlexItem (wavesPlaceholder)
                                            .withFlex (0.0f)
                                            .withWidth (static_cast<float> (m.width - fxColW))
                                            .withHeight (static_cast<float> (wavesH)));

                if (fxColumnComp != nullptr)
                    wavesRow.items.add (juce::FlexItem (*fxColumnComp)
                                            .withFlex (0.0f)
                                            .withWidth (static_cast<float> (fxColW))
                                            .withHeight (static_cast<float> (wavesH)));
                else
                    wavesRow.items.add (juce::FlexItem (fxColPlaceholder)
                                            .withFlex (0.0f)
                                            .withWidth (static_cast<float> (fxColW))
                                            .withHeight (static_cast<float> (wavesH)));

                wavesRow.performLayout (juce::Rectangle<int> (0, wavesTop, m.width, wavesH));

                c.fxColumn = fxColumnComp != nullptr ? fxColumnComp->getBounds()
                                                     : fxColPlaceholder.getBounds();
                // c.waves continua a banda COMPLETA (0, wavesTop, m.width,
                // wavesH): o inset da onda (info_w) e' geometria de FILHO,
                // nao da secao - a fixture compara a secao.

                // ---- Flex Box horizontal: deck1 | deck2 ----
                const auto deckW = m.width / 2;

                juce::FlexBox footerRow;
                footerRow.flexDirection = juce::FlexBox::Direction::row;
                footerRow.justifyContent = juce::FlexBox::JustifyContent::flexStart;
                footerRow.alignItems = juce::FlexBox::AlignItems::stretch;

                juce::Component deck1Placeholder;
                juce::Component deck2Placeholder;

                if (deck1Comp != nullptr)
                    footerRow.items.add (juce::FlexItem (*deck1Comp)
                                             .withFlex (0.0f)
                                             .withWidth (static_cast<float> (deckW))
                                             .withHeight (static_cast<float> (footerH)));
                else
                    footerRow.items.add (juce::FlexItem (deck1Placeholder)
                                             .withFlex (0.0f)
                                             .withWidth (static_cast<float> (deckW))
                                             .withHeight (static_cast<float> (footerH)));

                if (deck2Comp != nullptr)
                    footerRow.items.add (juce::FlexItem (*deck2Comp)
                                             .withFlex (1.0f)
                                             .withMinWidth (static_cast<float> (deckW))
                                             .withHeight (static_cast<float> (footerH)));
                else
                    footerRow.items.add (juce::FlexItem (deck2Placeholder)
                                             .withFlex (1.0f)
                                             .withMinWidth (static_cast<float> (deckW))
                                             .withHeight (static_cast<float> (footerH)));

                footerRow.performLayout (c.deckFooter);

                c.deck1 = deck1Comp != nullptr ? deck1Comp->getBounds()
                                               : deck1Placeholder.getBounds();
                c.deck2 = deck2Comp != nullptr ? deck2Comp->getBounds()
                                               : deck2Placeholder.getBounds();

                c.browseOverlay = c.deckFooter;

                return c;
            }
        };

        //======================================================================
        inline juce::Rectangle<int> browseOverlay (const CompactLayout& c)
        {
            return c.deckFooter;
        }
    }
} // namespace djdeck
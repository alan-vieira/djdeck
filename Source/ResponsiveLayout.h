#pragma once

//==============================================================================
// Motor de layout responsivo — Full (hibrido) e Compact.
//
// Medidas EXACTAS do Figma MainLayout_Full (1440x900):
//   Header Global: 113px
//   Big Waveforms: 119px
//   Performance (decks+mixer): 274px
//   Biblioteca: 375px
//   Mixer largura: 120px
//   Árvore largura: 220px
//
// Interior do Deck (654x274):
//   Header/Display:   46px
//   Mini Waveform:    34px
//   Seek Bar:         39px (na base)
//   Area de Controles: restante (~155px)
//   Jog Wheel:        137x137px (quadrado)
//   Pads (Hot Cue):   4x2, cada pad 87x44px, espacamento 4px
//   Pitch Slider:     30x165px
//
// Todas as geometrias sao calculadas com removeFromTop/removeFromBottom/
// removeFromLeft para ser deterministico e bater exatamente com o Figma.
//
//==============================================================================

#include <juce_graphics/juce_graphics.h>
#include <juce_gui_basics/juce_gui_basics.h>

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

                // ---- Alturas preferidas das secoes verticais (medidas do Figma) ----
                // Em janelas maiores que o canonico (1440x900), cada secao cresce
                // proporcionalmente ao espaco disponivel.
                const auto totalCanonH = 900;
                const auto waveH   = juce::jmax (60, 119);
                const auto decksH  = juce::jmax (150, 274);
                const auto libH    = juce::jmax (200, 375);
                const auto headerH = 113;

                const auto canonContentH = headerH + waveH + decksH + libH;

                // ---- Coluna raiz (coluna vertical direcional) ----
                // header (fixo) | bigWaveforms (flex) | decksAndMixer (flex) | library (flex)
                juce::Component headerPlaceholder;
                juce::Component bwPlaceholder;
                juce::Component decksPlaceholder;
                juce::Component libPlaceholder;

                juce::FlexBox root;
                root.flexDirection = juce::FlexBox::Direction::column;
                root.justifyContent = juce::FlexBox::JustifyContent::flexStart;
                root.alignItems = juce::FlexBox::AlignItems::stretch;

                // Header: altura fixa
                root.items.add (juce::FlexItem (headerPlaceholder)
                                        .withFlex (0.0f)
                                        .withHeight (headerH));

                // Big waveforms: flex (cresce com a janela)
                if (bigWaveformsComp != nullptr)
                    root.items.add (juce::FlexItem (*bigWaveformsComp)
                                        .withFlex (1.0f)
                                        .withMinHeight (waveH));
                else
                    root.items.add (juce::FlexItem (bwPlaceholder)
                                        .withFlex (1.0f)
                                        .withMinHeight (waveH));

                // Decks+mixer: flex (cresce com a janela)
                root.items.add (juce::FlexItem (decksPlaceholder)
                                        .withFlex (1.0f)
                                        .withMinHeight (decksH));

                // Biblioteca: flex (cresce com a janela)
                if (libraryComp != nullptr)
                    root.items.add (juce::FlexItem (*libraryComp)
                                        .withFlex (1.0f)
                                        .withMinHeight (libH));
                else
                    root.items.add (juce::FlexItem (libPlaceholder)
                                        .withFlex (1.0f)
                                        .withMinHeight (libH));

                root.performLayout (juce::Rectangle<int> (0, 0, m.width, m.height));

                // ---- Captura bounds da coluna raiz ----
                r.bigWaveforms = bigWaveformsComp != nullptr ? bigWaveformsComp->getBounds()
                                                             : bwPlaceholder.getBounds();
                r.decksAndMixer = decksPlaceholder.getBounds();
                r.library = libraryComp != nullptr ? libraryComp->getBounds()
                                                   : libPlaceholder.getBounds();

                // ================================================================
                // Linha decks + mixer (linha horizontal direcional)
                // Dentro de r.decksAndMixer: deck1 | mixer (fixo 120px) | deck2
                // ================================================================
                const auto mixerW = 120;
                const auto gap = 4;
                const auto deckW = juce::jmax (0, (r.decksAndMixer.getWidth() - mixerW - gap) / 2);
                const auto deck2X = deckW + gap + mixerW;

                juce::FlexBox decksRow;
                decksRow.flexDirection = juce::FlexBox::Direction::row;
                decksRow.justifyContent = juce::FlexBox::JustifyContent::flexStart;
                decksRow.alignItems = juce::FlexBox::AlignItems::stretch;

                if (deck1Comp != nullptr)
                    decksRow.items.add (juce::FlexItem (*deck1Comp)
                                            .withFlex (1.0f)
                                            .withMinWidth (deckW)
                                            .withHeight (decksH));
                if (mixerComp != nullptr)
                    decksRow.items.add (juce::FlexItem (*mixerComp)
                                            .withFlex (0.0f)
                                            .withWidth (mixerW)
                                            .withHeight (decksH));
                if (deck2Comp != nullptr)
                    decksRow.items.add (juce::FlexItem (*deck2Comp)
                                            .withFlex (1.0f)
                                            .withMinWidth (deckW)
                                            .withHeight (decksH));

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
                // Dentro de r.library: arvore (fixa 220px) | tabela (flex)
                // ================================================================
                const auto treeW = m.width >= 1200 ? 220 : 200;

                juce::FlexBox libraryRow;
                libraryRow.flexDirection = juce::FlexBox::Direction::row;
                libraryRow.justifyContent = juce::FlexBox::JustifyContent::flexStart;
                libraryRow.alignItems = juce::FlexBox::AlignItems::stretch;

                if (libraryTreeComp != nullptr)
                    libraryRow.items.add (juce::FlexItem (*libraryTreeComp)
                                              .withFlex (0.0f)
                                              .withWidth (treeW)
                                              .withHeight (libH));
                if (trackTableComp != nullptr)
                    libraryRow.items.add (juce::FlexItem (*trackTableComp)
                                              .withFlex (1.0f)
                                              .withMinWidth (0)
                                              .withHeight (libH));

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

                const auto scale = m.scale;

                const auto topbarH  = juce::roundToInt ((float) m.height * 0.053f);
                const auto statusH  = juce::roundToInt ((float) m.height * 0.05f);
                const auto fxbandH  = juce::roundToInt ((float) m.height * 0.071f);
                auto       footerH  = juce::jmax (150, juce::roundToInt ((float) m.height * 0.25f));

                auto wavesH = m.height - topbarH - statusH - fxbandH - footerH;
                if (wavesH < 120)
                {
                    wavesH = 120;
                    footerH = m.height - topbarH - statusH - fxbandH - wavesH;
                }

                const auto wavesTop = topbarH + statusH;
                const auto fxbandTop = wavesTop + wavesH;
                const auto footerTop = fxbandTop + fxbandH;

                const auto fxColW = juce::roundToInt ((float) m.width * 0.12f);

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
                                            .withWidth (m.width - fxColW)
                                            .withHeight (wavesH));
                else
                    wavesRow.items.add (juce::FlexItem (wavesPlaceholder)
                                            .withFlex (0.0f)
                                            .withWidth (m.width - fxColW)
                                            .withHeight (wavesH));

                if (fxColumnComp != nullptr)
                    wavesRow.items.add (juce::FlexItem (*fxColumnComp)
                                            .withFlex (0.0f)
                                            .withWidth (fxColW)
                                            .withHeight (wavesH));
                else
                    wavesRow.items.add (juce::FlexItem (fxColPlaceholder)
                                            .withFlex (0.0f)
                                            .withWidth (fxColW)
                                            .withHeight (wavesH));

                wavesRow.performLayout (juce::Rectangle<int> (0, wavesTop, m.width, wavesH));

                c.fxColumn = fxColumnComp != nullptr ? fxColumnComp->getBounds()
                                                     : fxColPlaceholder.getBounds();
                if (wavesComp == nullptr)
                    c.waves = wavesPlaceholder.getBounds();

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
                                             .withWidth (deckW)
                                             .withHeight (footerH));
                else
                    footerRow.items.add (juce::FlexItem (deck1Placeholder)
                                             .withFlex (0.0f)
                                             .withWidth (deckW)
                                             .withHeight (footerH));

                if (deck2Comp != nullptr)
                    footerRow.items.add (juce::FlexItem (*deck2Comp)
                                             .withFlex (1.0f)
                                             .withMinWidth (deckW)
                                             .withHeight (footerH));
                else
                    footerRow.items.add (juce::FlexItem (deck2Placeholder)
                                             .withFlex (1.0f)
                                             .withMinWidth (deckW)
                                             .withHeight (footerH));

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
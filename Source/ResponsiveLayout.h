#pragma once

//==============================================================================
// Motor de layout responsivo — Full (hibrido) e Compact.
//
// Funcoes PURAS: sem estado, sem arvore de GUI, testaveis directamente.
// O padrao e' o de DeckHeaderLayout.h / DeckTransportLayout.h.
//
// Duas anatomias, um motor:
//   - Full    — o layout completo actual, tornado responsivo. As regioes
//               (waveforms, decks, biblioteca) esticam; os controlos dentro
//               dos decks mantem o tamanho; a escala global so entra abaixo
//               de 1280x768.
//   - Compact — a tela reduzida para PC/tablet, com a anatomia do XDJ-RX3 /
//               Nexus DJ. Onde o Full tem mixer e biblioteca, o Compact tem
//               coluna de FX, faixa de efeitos e rodape com os dois decks.
//
// NENHUMA geometria esta escrita a mao aqui: as regras vem de
// `Source/layout.json` (bloco `responsive`, gerado por
// tools/figma_layout_generator.py) via Source/LayoutConfig.hpp.
//
// O gate: `tests/test_responsive_layout.cpp` compara esta geometria com a
// fixture `responsiveSpec` do codegen — a saida EXACTA do gerador nos
// tamanhos de referencia. Se o motor divergir do gerador num pixel, o teste
// falha.
//==============================================================================

#include <juce_graphics/juce_graphics.h>

#include "LayoutConfig.hpp"

namespace djdeck
{
    namespace responsive
    {
        //==========================================================================
        enum class LayoutMode
        {
            Full,
            Compact
        };

        //==========================================================================
        struct LayoutMetrics
        {
            int width = 0;
            int height = 0;
            float scale = 1.0f;   ///< escala global dos controlos (1.0 = sem escala)
        };

        //==========================================================================
        /// Escala global: 1.0 enquanto a janela for >= 1280x768; abaixo disso
        /// encolhe proporcionalmente ate minScale.
        inline LayoutMetrics metricsFor (int width, int height)
        {
            LayoutMetrics m;
            m.width = juce::jmax (1, width);
            m.height = juce::jmax (1, height);

            namespace rs = djdeck::layout::responsive::scale;

            if (m.width >= rs::thresholdWidthPx && m.height >= rs::thresholdHeightPx)
            {
                m.scale = 1.0f;
            }
            else
            {
                const auto factor = juce::jmin ((float) m.width / (float) rs::thresholdWidthPx,
                                                (float) m.height / (float) rs::thresholdHeightPx);
                m.scale = juce::jlimit (rs::minScale, 1.0f, factor);
            }

            return m;
        }

        //==========================================================================
        /// Layout completo: waveforms, decks+mixer, biblioteca.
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
        };

        /// Modo Full — hibrido: as regioes esticam em fracao da altura (com
        /// pisos), o mixer nunca encolhe, a arvore da biblioteca encolhe a
        /// partir de uma largura de referencia.
        inline RootLayout full (const LayoutMetrics& m)
        {
            namespace rf = djdeck::layout::responsive::full;

            RootLayout r;
            r.metrics = m;

            const auto waveH = juce::jmax (rf::minWaveHeightPx,
                                           juce::roundToInt ((float) m.height * rf::waveHeightFraction));
            const auto decksH = juce::jmax (rf::minDecksHeightPx,
                                            juce::roundToInt ((float) m.height * rf::decksHeightFraction));
            const auto libH = juce::jmax (rf::minLibraryHeightPx,
                                          m.height - waveH - decksH);

            r.bigWaveforms = { 0, 0, m.width, waveH };

            // O mixer tem largura FIXA: e' o mixer do DDJ-400, com os
            // knobs de propriedade fixa. Os decks repartem o que sobra.
            const auto mixerW = rf::mixerWidthPx;
            const auto gap = rf::columnGapPx;
            const auto deckW = juce::jmax (0, (m.width - mixerW - gap) / 2);
            const auto deck2X = deckW + gap + mixerW;

            r.decksAndMixer = { 0, waveH, m.width, decksH };
            r.deck1 = { 0, waveH, deckW, decksH };
            r.mixer = { deckW + gap, waveH, mixerW, decksH };
            r.deck2 = { deck2X, waveH, juce::jmax (0, m.width - deck2X), decksH };

            const auto libY = waveH + decksH;
            const auto treeW = m.width >= rf::treeWidthThresholdPx ? rf::treeWidthPx
                                                                   : rf::treeWidthPxNarrow;

            r.library = { 0, libY, m.width, libH };
            r.libraryTree = { 0, libY, juce::jmin (treeW, m.width), libH };
            r.trackTable = { r.libraryTree.getRight(), libY,
                             juce::jmax (0, m.width - r.libraryTree.getRight()), libH };

            return r;
        }

        //==========================================================================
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
            juce::Rectangle<int> browseOverlay;   ///< vazio no estado performance
        };

        /// Modo Compact. As alturas de topo, faixa e rodape derivam das fraccoes
        /// medidas no Nexus; as ondas sao a REGIAO ELASTICA (o que sobra, com
        /// piso). A coluna de FX tem largura fixa em fracao da largura.
        inline CompactLayout compact (const LayoutMetrics& m)
        {
            namespace rc = djdeck::layout::responsive::compact;

            CompactLayout c;
            c.metrics = m;

            const auto scale = m.scale;

            const auto topbarH  = juce::jmax (36, juce::roundToInt ((float) m.height * rc::topbarHeightFraction * scale));
            const auto statusH  = juce::jmax (22, juce::roundToInt ((float) m.height * rc::statusHeightFraction * scale));
            const auto fxbandH  = juce::jmax (56, juce::roundToInt ((float) m.height * rc::fxBandHeightFraction * scale));
            auto       footerH  = juce::jmax (150, juce::roundToInt ((float) m.height * rc::footerHeightFraction * scale));

            // As ondas encolhem se nao houver espaco: sao a regiao elastica.
            auto wavesH = m.height - topbarH - statusH - fxbandH - footerH;
            if (wavesH < rc::minWavesHeightPx)
            {
                wavesH = rc::minWavesHeightPx;
                footerH = m.height - topbarH - statusH - fxbandH - wavesH;
            }

            const auto wavesTop = topbarH + statusH;
            const auto fxbandTop = wavesTop + wavesH;
            const auto footerTop = fxbandTop + fxbandH;

            const auto fxColW = juce::roundToInt ((float) m.width * rc::fxColumnWidthFraction);

            c.modeBar = { 0, 0, m.width, topbarH };
            c.statusBar = { 0, topbarH, m.width, statusH };
            c.waves = { 0, wavesTop, m.width, wavesH };
            c.fxColumn = { m.width - fxColW, wavesTop, fxColW, wavesH };
            c.fxBand = { 0, fxbandTop, m.width, fxbandH };
            c.deckFooter = { 0, footerTop, m.width, footerH };

            const auto deckW = m.width / 2;
            c.deck1 = { 0, 0, deckW, footerH };
            c.deck2 = { deckW, 0, m.width - deckW, footerH };

            return c;
        }

        //==========================================================================
        /// O browse e' um overlay opaco sobre a linha dos decks: as big
        /// waveforms continuam visiveis por cima. Só existe no estado browse.
        inline juce::Rectangle<int> browseOverlay (const CompactLayout& c)
        {
            return c.deckFooter;
        }
    }
}

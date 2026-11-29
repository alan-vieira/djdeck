#pragma once

#include <juce_graphics/juce_graphics.h>

#include "LayoutConfig.hpp"

//==============================================================================
// Geometria pura dos botoes do cabecalho do deck: SYNC, MASTER e GRID.
//
// Funcao sem estado para poder ser testada sem instanciar a arvore de GUI.
// `DeckHeaderComponent::resized()` usa SYNC/MASTER; `DeckComponent::resized()`
// usa GRID. As duas pontas compartilham a mesma fonte de verdade.
namespace djdeck
{
    namespace headerLayout
    {
        constexpr int rightMargin  = 4;
        constexpr int verticalGap  = 2;
        constexpr int topMargin    = 1;
        constexpr int gridGap      = 4;

        struct Buttons
        {
            juce::Rectangle<int> sync;
            juce::Rectangle<int> master;
            juce::Rectangle<int> grid;
        };

        inline Buttons calculate (int deckWidth)
        {
            const int syncW = djdeck::layout::deckHeader::SyncWidthPx;
            const int syncH = djdeck::layout::deckHeader::SyncHeightPx;
            const int masterW = djdeck::layout::deckHeader::MasterWidthPx;
            const int masterH = djdeck::layout::deckHeader::MasterHeightPx;
            const int right = deckWidth - rightMargin;

            Buttons b;

            b.sync = juce::Rectangle<int> (right - syncW, topMargin, syncW, syncH);

            b.master = juce::Rectangle<int> (right - masterW,
                                            topMargin + syncH + verticalGap,
                                            masterW, masterH);

            // GRID fica IMEDIATAMENTE A ESQUERDA DO MASTER, na mesma linha.
            const int gridW = djdeck::layout::figmaNodegridEditButton1::widthPx;
            b.grid = juce::Rectangle<int> (b.master.getX() - gridGap - gridW,
                                           b.master.getY(),
                                           gridW, masterH);

            return b;
        }
    }
}

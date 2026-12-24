#pragma once

//==============================================================================
// Geometria pura dos botoes do cabecalho do deck: SYNC, MASTER e GRID,
// agora em Flex Box.
//
// Estrutura Flex Box:
//   Linha horizontal alinhada a DIREITA:
//     - GRID (a esquerda do MASTER, mesma linha)
//     - [coluna vertical: SYNC sobre MASTER] (na borda direita)
//
//==============================================================================

#include <juce_graphics/juce_graphics.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "LayoutConfig.hpp"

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

        //----------------------------------------------------------------------
        inline Buttons calculate (int deckWidth,
                                  juce::Component* syncComp = nullptr,
                                  juce::Component* masterComp = nullptr,
                                  juce::Component* gridComp = nullptr)
        {
            const int syncW = djdeck::layout::deckHeader::SyncWidthPx;
            const int syncH = djdeck::layout::deckHeader::SyncHeightPx;
            const int masterW = djdeck::layout::deckHeader::MasterWidthPx;
            const int masterH = djdeck::layout::deckHeader::MasterHeightPx;
            const int right = deckWidth - rightMargin;

            Buttons b;

            // ---- FLEX BOX: linha horizontal, alinhada a direita ----
            // Items: GRID | placeholder-coluna(SYNC+MASTER)
            juce::Component colPlaceholder;

            juce::FlexBox row;
            row.flexDirection = juce::FlexBox::Direction::row;
            row.justifyContent = juce::FlexBox::JustifyContent::flexEnd;
            row.alignItems = juce::FlexBox::AlignItems::flexStart;

            if (gridComp != nullptr)
                row.items.add (juce::FlexItem (*gridComp)
                                   .withFlex (0.0f));

            row.items.add (juce::FlexItem (colPlaceholder)
                               .withFlex (0.0f));

            const auto rowHeight = juce::jmax (syncH, masterH + verticalGap + syncH);
            row.performLayout (juce::Rectangle<int> (right - masterW - gridGap - syncW - gridGap,
                                                     topMargin,
                                                     masterW + gridGap + syncW + gridGap,
                                                     rowHeight));

            juce::ignoreUnused (colPlaceholder);

            // MASTER: ancorado a borda direita, abaixo do SYNC.
            const int masterX = right - masterW;

            // GRID fica imediatamente a ESQUERDA do MASTER, na mesma linha.
            // Calculo explicito a partir do masterX (nao do colPlaceholder,
            // que o FlexBox pode posicionar com largura 0 e des alinhar o GRID).
            const int gridW = juce::jmin (36, djdeck::layout::figmaNodegridEditButton1::widthPx);
            b.grid = juce::Rectangle<int> (masterX - gridGap - gridW,
                                           topMargin + syncH + verticalGap,
                                           gridW, masterH);

            if (gridComp != nullptr)
                gridComp->setBounds (b.grid);

            // ---- Coluna vertical: SYNC sobre MASTER (ancora a direita) ----
            b.sync = juce::Rectangle<int> (right - syncW, topMargin, syncW, syncH);
            b.master = juce::Rectangle<int> (masterX,
                                             topMargin + syncH + verticalGap,
                                             masterW, masterH);

            if (syncComp != nullptr)
                syncComp->setBounds (b.sync);
            if (masterComp != nullptr)
                masterComp->setBounds (b.master);

            return b;
        }
    }
}
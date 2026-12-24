#pragma once

//==============================================================================
// Geometria das duas big waveforms e da biblioteca, agora em Flex Box.
//
// As duas big waveforms dividem a altura da regiao na PROPORCAO canonica
// (71:66) — nao em partes iguais: o Figma mede 71 e 66. Em Flex Box, isso se
// traduz em flex-proporcional: cada item recebe flex igual ao seu peso canonico.
//
// A biblioteca e' dividida numa arvore de largura FIXA e numa lista que
// ocupa o resto: Flex Box horizontal com arvore (flex: 0) + lista (flex: 1).
//
// Funcoes puras quando chamadas sem componentes. Quando componentes sao
// passados, performLayout() e' chamado.
//
//==============================================================================

#include <juce_core/juce_core.h>
#include <juce_graphics/juce_graphics.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "LayoutConfig.hpp"

namespace djdeck
{
    struct BigWaveformsLayout
    {
        juce::Rectangle<int> waveformA;
        juce::Rectangle<int> waveformB;

        //----------------------------------------------------------------------
        static BigWaveformsLayout calculate (const juce::Rectangle<int>& bounds,
                                             juce::Component* waveformAComp = nullptr,
                                             juce::Component* waveformBComp = nullptr)
        {
            namespace L = djdeck::layout;
            BigWaveformsLayout l;

            const auto canonicalA = L::figmaNodebigwaveform1::heightPx;
            const auto canonicalB = L::figmaNodebigwaveform2::heightPx;
            const auto canonicalTotal = canonicalA + canonicalB;

            const auto h = juce::jmax (0, bounds.getHeight());

            // FLEX BOX: coluna vertical com dois itens, flex proporcional
            // aos pesos canonicos (71 e 66). Assim a divisao mantem a
            // proporcao do Figma independentemente da altura total.
            juce::Component placeholderA;
            juce::Component placeholderB;

            juce::FlexBox col;
            col.flexDirection = juce::FlexBox::Direction::column;
            col.justifyContent = juce::FlexBox::JustifyContent::flexStart;
            col.alignItems = juce::FlexBox::AlignItems::stretch;

            if (waveformAComp != nullptr)
                col.items.add (juce::FlexItem (*waveformAComp)
                                   .withFlex ((float) canonicalA)
                                   .withMinHeight (0));
            else
                col.items.add (juce::FlexItem (placeholderA)
                                   .withFlex ((float) canonicalA)
                                   .withMinHeight (0));

            if (waveformBComp != nullptr)
                col.items.add (juce::FlexItem (*waveformBComp)
                                   .withFlex ((float) canonicalB)
                                   .withMinHeight (0));
            else
                col.items.add (juce::FlexItem (placeholderB)
                                   .withFlex ((float) canonicalB)
                                   .withMinHeight (0));

            col.performLayout (bounds);

            l.waveformA = waveformAComp != nullptr ? waveformAComp->getBounds()
                                                   : placeholderA.getBounds();
            l.waveformB = waveformBComp != nullptr ? waveformBComp->getBounds()
                                                   : placeholderB.getBounds();

            return l;
        }
    };

    //==============================================================================
    struct LibraryLayout
    {
        juce::Rectangle<int> tree;
        juce::Rectangle<int> list;

        //----------------------------------------------------------------------
        static LibraryLayout calculate (const juce::Rectangle<int>& bounds, int treeWidth,
                                        juce::Component* treeComp = nullptr,
                                        juce::Component* listComp = nullptr)
        {
            LibraryLayout l;

            const auto treeW = juce::jlimit (0, bounds.getWidth(), treeWidth);

            // FLEX BOX: linha horizontal — arvore (largura fixa) | lista (flex: 1).
            juce::Component treePlaceholder;
            juce::Component listPlaceholder;

            juce::FlexBox row;
            row.flexDirection = juce::FlexBox::Direction::row;
            row.justifyContent = juce::FlexBox::JustifyContent::flexStart;
            row.alignItems = juce::FlexBox::AlignItems::stretch;

            if (treeComp != nullptr)
                row.items.add (juce::FlexItem (*treeComp)
                                   .withFlex (0.0f)
                                   .withWidth (treeW)
                                   .withHeight (bounds.getHeight()));
            else
                row.items.add (juce::FlexItem (treePlaceholder)
                                   .withFlex (0.0f)
                                   .withWidth (treeW)
                                   .withHeight (bounds.getHeight()));

            if (listComp != nullptr)
                row.items.add (juce::FlexItem (*listComp)
                                   .withFlex (1.0f)
                                   .withMinWidth (0)
                                   .withHeight (bounds.getHeight()));
            else
                row.items.add (juce::FlexItem (listPlaceholder)
                                   .withFlex (1.0f)
                                   .withMinWidth (0)
                                   .withHeight (bounds.getHeight()));

            row.performLayout (bounds);

            l.tree = treeComp != nullptr ? treeComp->getBounds()
                                         : treePlaceholder.getBounds();
            l.list = listComp != nullptr ? listComp->getBounds()
                                         : listPlaceholder.getBounds();

            return l;
        }
    };
} // namespace djdeck
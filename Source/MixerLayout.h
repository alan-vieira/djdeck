#pragma once

//==============================================================================
// Geometria interna do mixer e das suas duas colunas, agora em Flex Box.
//
// O mixer tem largura FIXA (109 px — e' o mixer do DDJ-400, com os knobs de
// propriedade fixa) e altura variavel: e' a linha dos decks que estica.
//
// Estrutura Flex Box:
//   Linha horizontal: channelA (flex: 1) | channelB (flex: 1)
//   Dentro de cada coluna (Flex Box vertical):
//     - grupo de cima: VU e knobs (no topo)
//     - grupo de baixo: CUE e fader de volume (assenta no fundo)
//   Crossfader: posicionado manualmente no fundo (sobrepoe as colunas).
//
// Na caixa canonica, com escala 1, estas funcoes devolvem EXACTAMENTE os
// rectos que o Figma tem.
//
// Funcao pura quando chamada sem componentes. Quando componentes sao
// passados, performLayout() e' chamado.
//
//==============================================================================

#include <juce_core/juce_core.h>
#include <juce_graphics/juce_graphics.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "LayoutConfig.hpp"

namespace djdeck
{
    struct MixerLayout
    {
        juce::Rectangle<int> channelA;
        juce::Rectangle<int> channelB;
        juce::Rectangle<int> crossfader;

        //----------------------------------------------------------------------
        static MixerLayout calculate (const juce::Rectangle<int>& mixerBounds,
                                      float scale = 1.0f,
                                      juce::Component* channelAComp = nullptr,
                                      juce::Component* channelBComp = nullptr,
                                      juce::Component* crossfaderComp = nullptr)
        {
            namespace L = djdeck::layout;
            MixerLayout l;

            const auto s = juce::jlimit (0.1f, 4.0f, scale);
            const auto scaled = [s] (double v) { return juce::roundToInt (v * s); };

            const auto h = mixerBounds.getHeight();

            // ---- As duas colunas: metade da largura, toda a altura ----
            // FLEX BOX: linha horizontal com dois itens flex: 1.
            const auto half = L::figmaNodemixer::widthPx / 2;

            juce::Component colAPlaceholder;
            juce::Component colBPlaceholder;

            juce::FlexBox row;
            row.flexDirection = juce::FlexBox::Direction::row;
            row.justifyContent = juce::FlexBox::JustifyContent::flexStart;
            row.alignItems = juce::FlexBox::AlignItems::stretch;

            if (channelAComp != nullptr)
                row.items.add (juce::FlexItem (*channelAComp)
                                   .withFlex (0.0f)
                                   .withWidth (half));
            else
                row.items.add (juce::FlexItem (colAPlaceholder)
                                   .withFlex (0.0f)
                                   .withWidth (half));

            if (channelBComp != nullptr)
                row.items.add (juce::FlexItem (*channelBComp)
                                   .withFlex (0.0f)
                                   .withWidth (half));
            else
                row.items.add (juce::FlexItem (colBPlaceholder)
                                   .withFlex (0.0f)
                                   .withWidth (half));

            row.performLayout (mixerBounds);

            l.channelA = channelAComp != nullptr ? channelAComp->getBounds()
                                                 : colAPlaceholder.getBounds();
            l.channelB = channelBComp != nullptr ? channelBComp->getBounds()
                                                 : colBPlaceholder.getBounds();

            // ---- O crossfader: assenta no fundo do mixer (posicao absoluta) ----
            const auto railX = static_cast<int> (L::figmaNodemixerCrossfaderRail1::xPx);
            const auto btnX  = static_cast<int> (L::figmaNodemixerCrossfaderBtn1::xPx);
            const auto railY = static_cast<int> (L::figmaNodemixerCrossfaderRail1::yPx);
            const auto btnY  = static_cast<int> (L::figmaNodemixerCrossfaderBtn1::yPx);

            const auto left   = juce::roundToInt (juce::jmin (railX, btnX) - L::figmaNodemixer::xPx);
            const auto top    = static_cast<int> (juce::jmin (railY, btnY) - L::figmaNodemixer::yPx);
            const auto right  = static_cast<int> (juce::jmax (railX + static_cast<int> (L::figmaNodemixerCrossfaderRail1::widthPx),
                                                              btnX  + static_cast<int> (L::figmaNodemixerCrossfaderBtn1::widthPx))
                                                   - L::figmaNodemixer::xPx);
            const auto bottom = static_cast<int> (juce::jmax (railY + static_cast<int> (L::figmaNodemixerCrossfaderRail1::heightPx),
                                                              btnY  + static_cast<int> (L::figmaNodemixerCrossfaderBtn1::heightPx))
                                                   - L::figmaNodemixer::yPx);

            const auto canonicalH = L::figmaNodemixer::heightPx;
            const auto shiftY = h - scaled (canonicalH - bottom) - scaled (bottom);

            l.crossfader = { scaled (left), scaled (top) + shiftY,
                             scaled (right - left), scaled (bottom - top) };

            if (crossfaderComp != nullptr)
                crossfaderComp->setBounds (l.crossfader);

            return l;
        }
    };

    //==============================================================================
    struct ChannelStripLayout
    {
        juce::Rectangle<int> vu;
        juce::Rectangle<int> knobTrim;
        juce::Rectangle<int> knobHigh;
        juce::Rectangle<int> knobMid;
        juce::Rectangle<int> knobLow;
        juce::Rectangle<int> knobFilter;
        juce::Rectangle<int> cue;
        juce::Rectangle<int> volume;

        //----------------------------------------------------------------------
        static ChannelStripLayout calculate (const juce::Rectangle<int>& stripBounds,
                                             bool mirrored,
                                             float scale = 1.0f,
                                             juce::Component* vuComp = nullptr,
                                             juce::Component* knobTrimComp = nullptr,
                                             juce::Component* knobHighComp = nullptr,
                                             juce::Component* knobMidComp = nullptr,
                                             juce::Component* knobLowComp = nullptr,
                                             juce::Component* knobFilterComp = nullptr,
                                             juce::Component* cueComp = nullptr,
                                             juce::Component* volumeComp = nullptr)
        {
            namespace L = djdeck::layout;
            ChannelStripLayout l;

            const auto s = juce::jlimit (0.1f, 4.0f, scale);
            const auto scaled = [s] (double v) { return juce::roundToInt (v * s); };

            const auto h = stripBounds.getHeight();

            // ---- Nos canonicos (absolutos no canvas do Figma) ----
            const auto vuX  = mirrored ? L::figmaNodemixerVu2::xPx  : L::figmaNodemixerVu1::xPx;
            const auto vuY  = mirrored ? L::figmaNodemixerVu2::yPx  : L::figmaNodemixerVu1::yPx;
            const auto vuW  = mirrored ? L::figmaNodemixerVuMeterFrame::widthPx  : L::figmaNodemixerVuMeterFrame::widthPx;
            const auto vuH  = mirrored ? L::figmaNodemixerVu2::heightPx : L::figmaNodemixerVu1::heightPx;

            const auto k1x = mirrored ? L::figmaNodemixerKnobTrim2::xPx : L::figmaNodemixerKnobTrim1::xPx;
            const auto k1y = mirrored ? L::figmaNodemixerKnobTrim2::yPx : L::figmaNodemixerKnobTrim1::yPx;
            const auto k2y = mirrored ? L::figmaNodemixerKnobHigh2::yPx : L::figmaNodemixerKnobHigh1::yPx;
            const auto k3y = mirrored ? L::figmaNodemixerKnobMid2::yPx  : L::figmaNodemixerKnobMid1::yPx;
            const auto k4y = mirrored ? L::figmaNodemixerKnobLow2::yPx  : L::figmaNodemixerKnobLow1::yPx;

            const auto cueX = mirrored ? L::figmaNodemixerCueBtn2::xPx : L::figmaNodemixerCueBtn1::xPx;
            const auto cueY = mirrored ? L::figmaNodemixerCueBtn2::yPx : L::figmaNodemixerCueBtn1::yPx;
            const auto cueW = mirrored ? L::figmaNodemixerCueBtn2::widthPx : L::figmaNodemixerCueBtn1::widthPx;
            const auto cueH = mirrored ? L::figmaNodemixerCueBtn2::heightPx : L::figmaNodemixerCueBtn1::heightPx;

            const auto volX = mirrored ? L::figmaNodemixerVolRail2::xPx : L::figmaNodemixerVolRail1::xPx;
            const auto volY = mirrored ? L::figmaNodemixerVolRail2::yPx : L::figmaNodemixerVolRail1::yPx;
            const auto volW = mirrored ? L::figmaNodemixerVolRail2::widthPx : L::figmaNodemixerVolRail1::widthPx;
            const auto volH = mirrored ? L::figmaNodemixerVolRail2::heightPx : L::figmaNodemixerVolRail1::heightPx;

            // ---- O mixer de referencia, para converter abs -> local ----
            const auto mixerAbsX = L::figmaNodemixer::xPx;
            const auto mixerAbsY = L::figmaNodemixer::yPx;
            const auto stripOffsetX = mirrored ? L::figmaNodemixer::widthPx / 2 : 0;

            // ================================================================
            // FLEX BOX: coluna vertical — grupo topo (VU + knobs) | grupo fundo (CUE + volume)
            // ================================================================

            const auto knobW = scaled (L::figmaNodemixerKnobTrim1::widthPx);
            const auto knobH = scaled (L::figmaNodemixerKnobTrim1::heightPx);
            const auto knobX = scaled (juce::roundToInt (k1x) - mixerAbsX - stripOffsetX);

            // VU e knobs no topo (posicoes fixas do Figma, nao escalam verticalmente)
            l.vu = { scaled (static_cast<int> (vuX) - mixerAbsX - stripOffsetX),
                     scaled (static_cast<int> (vuY) - mixerAbsY),
                     scaled (static_cast<int> (vuW)),
                     scaled (static_cast<int> (vuH)) };

            l.knobTrim = { knobX, scaled (juce::roundToInt (k1y) - mixerAbsY), knobW, knobH };
            l.knobHigh = { knobX, scaled (juce::roundToInt (k2y) - mixerAbsY), knobW, knobH };
            l.knobMid  = { knobX, scaled (juce::roundToInt (k3y) - mixerAbsY), knobW, knobH };
            l.knobLow = { knobX, scaled (juce::roundToInt (k4y) - mixerAbsY), knobW, knobH };

            // ---- knob de filtro (5o knob, abaixo do Low) ----
            const auto k5y = mirrored ? L::figmaNodemixerKnobFilter2::yPx : L::figmaNodemixerKnobFilter1::yPx;
            l.knobFilter = juce::Rectangle<int> (knobX, scaled (juce::roundToInt (k5y) - mixerAbsY), knobW, knobH);

            // ================================================================
            // Grupo de fundo: CUE e fader (assentam no fundo da coluna)
            // ================================================================
            const auto canonicalH = L::figmaNodemixer::heightPx;
            const auto volBottom = static_cast<int> (volY) - mixerAbsY + static_cast<int> (volH);
            const auto shiftY = h - scaled (canonicalH - volBottom) - scaled (volBottom);

            l.cue = { scaled (static_cast<int> (cueX) - mixerAbsX - stripOffsetX),
                      scaled (static_cast<int> (cueY) - mixerAbsY) + shiftY,
                      scaled (static_cast<int> (cueW)),
                      scaled (static_cast<int> (cueH)) };

            // O fader: a uniao do trilho e do botao, com o trilho centrado.
            const auto btnW = L::figmaNodemixerVolBtn1::widthPx;
            const auto compW = juce::roundToInt (btnW);
            const auto railCentre = volX + volW / 2.0;
            const auto compLeft = juce::roundToInt (railCentre - mixerAbsX - stripOffsetX - compW / 2.0);

            l.volume = { scaled (compLeft), scaled (static_cast<int> (volY) - mixerAbsY) + shiftY,
                         scaled (compW), scaled (static_cast<int> (volH)) };

            // Aplica bounds aos componentes se fornecidos
            if (vuComp != nullptr)              vuComp->setBounds (l.vu);
            if (knobTrimComp != nullptr)        knobTrimComp->setBounds (l.knobTrim);
            if (knobHighComp != nullptr)        knobHighComp->setBounds (l.knobHigh);
            if (knobMidComp != nullptr)         knobMidComp->setBounds (l.knobMid);
            if (knobLowComp != nullptr)         knobLowComp->setBounds (l.knobLow);
            if (knobFilterComp != nullptr)      knobFilterComp->setBounds (l.knobFilter);
            if (cueComp != nullptr)             cueComp->setBounds (l.cue);
            if (volumeComp != nullptr)          volumeComp->setBounds (l.volume);

            return l;
        }
    };
} // namespace djdeck
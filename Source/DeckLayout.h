#pragma once

//==============================================================================
// Geometria interna de um deck, agora em Flex Box (juce::FlexBox /
// juce::FlexItem).
//
// Medidas EXACTAS do Figma para o interior do deck (654x274):
//   Header/Display:   46px de altura
//   Mini Waveform:    34px de altura
//   Seek Bar:         39px de altura (na base)
//   Area de Controles: restante (~155px)
//   Jog Wheel:        137x137px (quadrado)
//   Pads (Hot Cue):   4x2, cada pad 87x44px, espacamento 4px
//   Pitch Slider:     30x165px
//
// Estrutura Flex Box:
//   Coluna vertical:
//     - header/display  (40px, largura toda)
//     - miniWaveform    (34px, largura toda)
//     - controlArea     (resto da altura = 200 no design, Flex Box
//                         horizontal)
//                         - pads (lado oposto ao jog)
//                         - spacer (flex: 1)
//                         - controlBlock (ancorado a borda)
//   O seek bar foi REMOVIDO no layout desktop: o seek e' pela mini waveform.
//   Dentro do controlBlock:
//     - cue, play, jog, pitch, keyLock
//
//==============================================================================

#include <juce_core/juce_core.h>
#include <juce_graphics/juce_graphics.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "LayoutConfig.hpp"

namespace djdeck
{
    struct DeckLayout
    {
        juce::Rectangle<int> header;
        juce::Rectangle<int> gridEditor;
        juce::Rectangle<int> miniWaveform;
        juce::Rectangle<int> cue;
        juce::Rectangle<int> play;
        juce::Rectangle<int> jog;
        juce::Rectangle<int> pitch;
        juce::Rectangle<int> keyLock;

        //----------------------------------------------------------------------
        static DeckLayout calculate (const juce::Rectangle<int>& deckBounds,
                                     bool mirrored,
                                     float scale = 1.0f,
                                     juce::Component* headerComp = nullptr,
                                     juce::Component* miniWaveformComp = nullptr,
                                     juce::Component* cueComp = nullptr,
                                     juce::Component* playComp = nullptr,
                                     juce::Component* jogComp = nullptr,
                                     juce::Component* pitchComp = nullptr,
                                     juce::Component* keyLockComp = nullptr,
                                     juce::Component* padsComp = nullptr,
                                     juce::Component* positionSliderComp = nullptr,
                                     juce::Component* gridEditorComp = nullptr)
        {
            namespace L = djdeck::layout;
            DeckLayout l;

            const auto s = juce::jlimit (0.1f, 4.0f, scale);
            const auto scaled = [s] (int v) { return juce::roundToInt (v * s); };

            const auto w = deckBounds.getWidth();
            const auto h = deckBounds.getHeight();

            // ================================================================
            // Coluna vertical: header/display | miniWaveform | controlArea
            // ================================================================

            // Layout desktop (design 1440x900, HANDOFF sec. 5.3): Display 40 |
            // Miniwaveform 34 | DeckControl 200 (o resto). Seek bar removido.
            const auto headerH = scaled (40);   // Display 40px
            const auto miniWaveH = scaled (34); // Mini waveform 34px

            const auto controlAreaY = headerH + miniWaveH;
            const auto controlAreaH = h - controlAreaY;

            // ---- header ----
            l.header = { 0, 0, w, headerH };
            if (headerComp != nullptr)
                headerComp->setBounds (l.header);

            // ---- grid editor (sobrepoe a area do header) ----
            l.gridEditor = { 0, 0, juce::jmax (0, w - scaled (1)), headerH };
            if (gridEditorComp != nullptr)
                gridEditorComp->setBounds (l.gridEditor);

            // ---- mini waveform ----
            l.miniWaveform = { 0, headerH, juce::jmax (0, w - scaled (1)), miniWaveH };
            if (miniWaveformComp != nullptr)
                miniWaveformComp->setBounds (l.miniWaveform);

            // ================================================================
            // FLEX BOX: linha horizontal dentro de controlArea —
            // pads (lado oposto ao jog) | spacer | controlBlock
            // ================================================================

            // ---- Nos do bloco de controlos (absolutos no canvas do Figma) ----
            const auto cueAbsX  = mirrored ? L::figmaNodecue2::xPx  : L::figmaNodecue1::xPx;
            const auto cueAbsY  = mirrored ? L::figmaNodecue2::yPx  : L::figmaNodecue1::yPx;
            const auto playAbsX = mirrored ? L::figmaNodeplay2::xPx : L::figmaNodeplay1::xPx;
            const auto playAbsY = mirrored ? L::figmaNodeplay2::yPx : L::figmaNodeplay1::yPx;
            const auto jogAbsX  = mirrored ? L::figmaNodejog2::xPx  : L::figmaNodejog1::xPx;
            const auto jogAbsY  = mirrored ? L::figmaNodejog2::yPx  : L::figmaNodejog1::yPx;
            const auto jogAbsW  = mirrored ? L::figmaNodejog2::widthPx : L::figmaNodejog1::widthPx;
            const auto jogAbsH  = mirrored ? L::figmaNodejog2::heightPx : L::figmaNodejog1::heightPx;
            const auto pitchAbsX = mirrored ? L::figmaNodepitch_slider_2::xPx : L::figmaNodepitch_slider_1::xPx;
            const auto pitchAbsY = mirrored ? L::figmaNodepitch_slider_2::yPx : L::figmaNodepitch_slider_1::yPx;
            const auto pitchAbsW = mirrored ? L::figmaNodepitch_slider_2::widthPx : L::figmaNodepitch_slider_1::widthPx;
            const auto pitchAbsH = mirrored ? L::figmaNodepitch_slider_2::heightPx : L::figmaNodepitch_slider_1::heightPx;
            const auto lockAbsX = mirrored ? L::figmaNodekeyLock2::xPx : L::figmaNodekeyLock1::xPx;
            const auto lockAbsY = mirrored ? L::figmaNodekeyLock2::yPx : L::figmaNodekeyLock1::yPx;
            const auto lockAbsW = mirrored ? L::figmaNodekeyLock2::widthPx : L::figmaNodekeyLock1::widthPx;
            const auto lockAbsH = mirrored ? L::figmaNodekeyLock2::heightPx : L::figmaNodekeyLock1::heightPx;

            // ---- Rectos canonicos, locais ao deck ----
            const auto cueX = static_cast<int> (cueAbsX - L::figmaNodedeck1::xPx);
            const auto cueY = static_cast<int> (cueAbsY - L::figmaNodedeck1::yPx);
            const auto playX = static_cast<int> (playAbsX - L::figmaNodedeck1::xPx);
            const auto playY = static_cast<int> (playAbsY - L::figmaNodedeck1::yPx);
            const auto jogX = static_cast<int> (jogAbsX - L::figmaNodedeck1::xPx);
            const auto jogY = static_cast<int> (jogAbsY - L::figmaNodedeck1::yPx);
            const auto jogW = static_cast<int> (jogAbsW);
            const auto jogH = static_cast<int> (jogAbsH);
            const auto pitchX = static_cast<int> (pitchAbsX - L::figmaNodedeck1::xPx);
            const auto pitchY = static_cast<int> (pitchAbsY - L::figmaNodedeck1::yPx);
            const auto pitchW = static_cast<int> (juce::roundToInt (pitchAbsW));
            const auto pitchH = static_cast<int> (juce::roundToInt (pitchAbsH));
            const auto lockX = static_cast<int> (lockAbsX - L::figmaNodedeck1::xPx);
            const auto lockY = static_cast<int> (lockAbsY - L::figmaNodedeck1::yPx);
            const auto lockW = static_cast<int> (juce::roundToInt (lockAbsW));
            const auto lockH = static_cast<int> (juce::roundToInt (lockAbsH));

            const auto cueSize = L::deckCue::widthPx;

            // ---- Caixa do bloco, no espaco canonico ----
            const auto minOf = [] (int a, int b, int c, int d, int e)
            {
                return juce::jmin (juce::jmin (juce::jmin (a, b), juce::jmin (c, d)), e);
            };
            const auto maxOf = [] (int a, int b, int c, int d, int e)
            {
                return juce::jmax (juce::jmax (juce::jmax (a, b), juce::jmax (c, d)), e);
            };

            const auto blockLeft = minOf (cueX, playX, jogX, pitchX, lockX);
            const auto blockRight = maxOf (cueX + cueSize, playX + cueSize,
                                          jogX + jogW, pitchX + pitchW, lockX + lockW);
            const auto blockBottom = maxOf (cueY + cueSize, playY + cueSize,
                                            jogY + jogH, pitchY + pitchH, lockY + lockH);

            const auto blockW = blockRight - blockLeft;
            const auto blockH = blockBottom;

            // ---- Ancora do bloco de controlos ----
            const auto shiftX = mirrored
                                  ? juce::jlimit (0, w - blockW, scaled (blockLeft) - blockLeft)
                                  : juce::jlimit (0, w - blockW,
                                                   w - scaled (L::figmaNodedeck1::widthPx - blockRight) - scaled (blockRight));
            const auto shiftY = controlAreaY + juce::jlimit (0, controlAreaH - blockH,
                controlAreaH - scaled (L::figmaNodedeck1::heightPx - headerH - miniWaveH - blockBottom) - scaled (blockBottom));

            // ================================================================
            // FLEX BOX para posicionar pads vs controlBlock
            // ================================================================

            // Jog wheel: 137x137px no Figma, cresce proporcionalmente em telas maiores
            const auto jogSize = juce::jlimit (80, juce::roundToInt (controlAreaH * 0.85f), controlAreaH);

            // Pads: grade 4x2, cada pad 87x44px no Figma, espacamento 4px
            const auto padsCols = 4;
            const auto padsRows = 2;
            const auto padGap = 4;
            const auto basePadW = 87;
            const auto basePadH = 44;
            const auto padSizeW = juce::jlimit (60, basePadW, juce::roundToInt (w / 4.0f));
            const auto padSizeH = juce::jlimit (30, basePadH, juce::roundToInt (controlAreaH / 2.0f));
            const auto padsW = juce::jlimit (0, w, padsCols * padSizeW + (padsCols - 1) * padGap + 16);
            const auto padsH = padsRows * padSizeH + (padsRows - 1) * padGap;

            juce::Rectangle<int> padsRect;
            juce::Rectangle<int> controlBlockRect;

            juce::Component padsPlaceholder;
            juce::Component controlBlockPlaceholder;
            juce::Component spacerPlaceholder;

            juce::FlexBox controlRow;
            controlRow.flexDirection = juce::FlexBox::Direction::row;
            controlRow.justifyContent = juce::FlexBox::JustifyContent::flexStart;
            controlRow.alignItems = juce::FlexBox::AlignItems::stretch;

            if (mirrored)
            {
                // Deck 2: controlBlock a ESQUERDA | spacer | pads a DIREITA
                controlRow.items.add (juce::FlexItem (controlBlockPlaceholder)
                                          .withFlex (0.0f)
                                          .withWidth (blockW)
                                          .withHeight (controlAreaH));
                controlRow.items.add (juce::FlexItem (spacerPlaceholder)
                                          .withFlex (1.0f)
                                          .withMinWidth (0));
                if (padsComp != nullptr)
                    controlRow.items.add (juce::FlexItem (*padsComp)
                                              .withFlex (0.0f)
                                              .withWidth (padsW)
                                              .withHeight (controlAreaH));
                else
                    controlRow.items.add (juce::FlexItem (padsPlaceholder)
                                              .withFlex (0.0f)
                                              .withWidth (padsW)
                                              .withHeight (controlAreaH));
            }
            else
            {
                // Deck 1: pads a ESQUERDA | spacer | controlBlock a DIREITA
                if (padsComp != nullptr)
                    controlRow.items.add (juce::FlexItem (*padsComp)
                                              .withFlex (0.0f)
                                              .withWidth (padsW)
                                              .withHeight (controlAreaH));
                else
                    controlRow.items.add (juce::FlexItem (padsPlaceholder)
                                              .withFlex (0.0f)
                                              .withWidth (padsW)
                                              .withHeight (controlAreaH));
                controlRow.items.add (juce::FlexItem (spacerPlaceholder)
                                          .withFlex (1.0f)
                                          .withMinWidth (0));
                controlRow.items.add (juce::FlexItem (controlBlockPlaceholder)
                                          .withFlex (0.0f)
                                          .withWidth (blockW)
                                          .withHeight (controlAreaH));
            }

            controlRow.performLayout (juce::Rectangle<int> (0, controlAreaY, w, controlAreaH));

            controlBlockRect = controlBlockPlaceholder.getBounds();

            if (padsComp != nullptr)
                padsRect = padsComp->getBounds();
            else
            {
                if (mirrored)
                    padsRect = { w - padsW, controlAreaY, padsW, controlAreaH };
                else
                    padsRect = { 0, controlAreaY, padsW, controlAreaH };
            }

            // ================================================================
            // Posicoes dos controlos (pedido do utilizador, 2026-12-21):
            //   - Jog wheel: grande (137px do Figma), centrado na area de controlos
            //   - Pitch slider: a DIREITA do jog (ambos os decks)
            //   - Play e Cue: a ESQUERDA do jog, na parte inferior (empilhados)
            //   - Key lock: pequeno e discreto, no topo-direita do pitch
            //
            // As coordenadas figmaNode* acima ficam apenas como referencia
            // historica; o posicionamento real e' este, explicito.
            // ================================================================
            juce::ignoreUnused (jogSize, controlBlockRect, blockW, blockH,
                                shiftX, shiftY, cueSize,
                                cueX, cueY, playX, playY,
                                jogX, jogY, jogW, jogH,
                                pitchX, pitchY, pitchW, pitchH,
                                lockX, lockY, lockW, lockH);

            const auto ctrlY = controlAreaY;
            const auto ctrlH = controlAreaH;

            // Jog wheel: 137x137px (medida exacta do Figma), encaixa na area.
            const auto newJogSize = juce::jmin (137, ctrlH - 8);
            const auto jogX2 = juce::jlimit (0, juce::jmax (0, w - newJogSize),
                                             w / 2 - newJogSize / 2);
            const auto jogY2 = ctrlY + juce::jmax (0, (ctrlH - newJogSize) / 2);

            // Pitch slider: a DIREITA do jog (ambos os decks, nao espelha).
            const auto pitchW2 = 30;
            const auto pitchGap = 12;
            const auto pitchH2 = juce::jmin (165, ctrlH);
            const auto pitchX2 = juce::jmin (juce::jmax (0, w - pitchW2),
                                             jogX2 + newJogSize + pitchGap);
            const auto pitchY2 = ctrlY + juce::jmax (0, (ctrlH - pitchH2) / 2);

            // Play e Cue: a ESQUERDA do jog, na parte inferior (empilhados).
            const auto btnSize = juce::jmin (44, juce::jmax (20, ctrlH / 2 - 4));
            const auto btnGap = 6;
            const auto playX2 = juce::jmax (0, jogX2 - btnSize - pitchGap);
            const auto playY2 = ctrlY + ctrlH - btnSize;
            const auto cueX2 = playX2;
            const auto cueY2 = juce::jmax (ctrlY, playY2 - btnSize - btnGap);

            // Key lock: pequeno (16px), discreto, no topo-direita do pitch.
            const auto klSize = 16;
            const auto klX2 = pitchX2 + pitchW2 - klSize;
            const auto klY2 = pitchY2;

            l.jog     = { jogX2, jogY2, newJogSize, newJogSize };
            l.pitch   = { pitchX2, pitchY2, pitchW2, pitchH2 };
            l.play    = { playX2, playY2, btnSize, btnSize };
            l.cue     = { cueX2, cueY2, btnSize, btnSize };
            l.keyLock = { klX2, klY2, klSize, klSize };

            // Aplica bounds aos componentes se fornecidos
            if (cueComp != nullptr)      cueComp->setBounds (l.cue);
            if (playComp != nullptr)     playComp->setBounds (l.play);
            if (jogComp != nullptr)      jogComp->setBounds (l.jog);
            if (pitchComp != nullptr)    pitchComp->setBounds (l.pitch);
            if (keyLockComp != nullptr)  keyLockComp->setBounds (l.keyLock);
            if (padsComp != nullptr)     padsComp->setBounds (padsRect);

            // Seek bar removido no layout desktop (o seek e' pela mini
            // waveform, que ja tem mouseDown); o slider fica sem geometria.
            juce::ignoreUnused (positionSliderComp);

            return l;
        }
    };
} // namespace djdeck
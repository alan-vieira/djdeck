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
        juce::Rectangle<int> padsZone;   // zona de pads (412 no design)
        juce::Rectangle<int> deckZone;   // zona do jog (261 no design)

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

            // ================================================================
            // DeckControl (layout desktop, mock 08 / sandbox LayoutPanels.h):
            // zona de pads (412) | zona do deck (261), na razao 673:412.
            // O deck2 TROCA as zonas (jog à esquerda, pads à direita); o
            // interior de cada zona e IGUAL ao do deck1 - sem espelho.
            // ================================================================
            juce::Component padZonePlaceholder;
            juce::Component deckZonePlaceholder;

            juce::FlexBox controlRow;
            controlRow.flexDirection = juce::FlexBox::Direction::row;
            controlRow.justifyContent = juce::FlexBox::JustifyContent::flexStart;
            controlRow.alignItems = juce::FlexBox::AlignItems::stretch;

            // deck2: a zona do deck vem primeiro (esquerda), os pads à direita.
            if (mirrored)
            {
                controlRow.items.add (juce::FlexItem (deckZonePlaceholder)
                                          .withFlex (261.0f, 1.0f, 0.0f));
                controlRow.items.add (juce::FlexItem (padsComp != nullptr
                                                          ? *padsComp
                                                          : padZonePlaceholder)
                                          .withFlex (412.0f, 1.0f, 0.0f));
            }
            else
            {
                controlRow.items.add (juce::FlexItem (padsComp != nullptr
                                                          ? *padsComp
                                                          : padZonePlaceholder)
                                          .withFlex (412.0f, 1.0f, 0.0f));
                controlRow.items.add (juce::FlexItem (deckZonePlaceholder)
                                          .withFlex (261.0f, 1.0f, 0.0f));
            }

            controlRow.performLayout (juce::Rectangle<int> (0, controlAreaY, w, controlAreaH));

            juce::Rectangle<int> padsRect = padsComp != nullptr ? padsComp->getBounds()
                                                                : padZonePlaceholder.getBounds();
            const auto zoneRect = deckZonePlaceholder.getBounds();
            l.padsZone = padsRect;
            l.deckZone = zoneRect;

            // ---- Interior da zona do deck (IGUAL nos dois decks) ----
            // [CUE/PLAY empilhados] [jog] [pitch], centrados na zona; a base
            // do PLAY alinha com a base do jog (sandbox DeckZoneComponent).
            const auto zx = zoneRect.getX();
            const auto zw = zoneRect.getWidth();
            const auto zy = zoneRect.getY();
            const auto zh = zoneRect.getHeight();

            // Sandbox DeckZoneComponent (mock 08 v0.7, px reais): transport
            // ~38 (37.5), jog fora 161, coluna de pitch ~28 (27.5), gap ~9
            // (8.75). O key lock vive DENTRO da coluna de pitch (em baixo),
            // como o cadeado desenhado do mockup - nao alarga o cluster.
            auto jogSz   = juce::jmin (161, juce::jmax (40, zh - 8));
            auto btnSz   = juce::jmin (38, juce::jmax (16, zh / 3));
            auto pitchWz = 28;
            const auto klSize = 16;
            const auto zGap = 9;
            auto clusterW = btnSz + zGap + jogSz + zGap + pitchWz;
            if (clusterW > zw)
            {
                // Zona estreita: encolhe proporcionalmente para caber.
                const float f = static_cast<float> (zw) / static_cast<float> (clusterW);
                jogSz   = juce::jmax (40, juce::roundToInt (jogSz * f));
                btnSz   = juce::jmax (16, juce::roundToInt (btnSz * f));
                pitchWz = juce::jmax (16, juce::roundToInt (pitchWz * f));
                clusterW = btnSz + zGap + jogSz + zGap + pitchWz;
            }
            const auto startX  = zx + juce::jmax (0, (zw - clusterW) / 2);
            const auto centerY = zy + zh / 2;

            const auto jogX   = startX + btnSz + zGap;
            const auto jogY   = centerY - jogSz / 2;
            const auto pitchX = jogX + jogSz + zGap;
            // CUE cima, PLAY abaixo; base do PLAY alinhada com a base do jog.
            const auto btnX  = startX;
            const auto playY = jogY + jogSz - btnSz;
            const auto cueY  = juce::jmax (zy, playY - btnSz - 6);

            // Coluna de pitch: Q no topo, rail no meio, cadeado em baixo
            // (sandbox DeckZoneComponent). O slider ocupa so o rail, por isso
            // o key lock (em baixo) nunca intersecta o pitch.
            const auto klX = pitchX + (pitchWz - klSize) / 2;
            const auto klY = zy + zh - klSize - 4;
            const auto railTop = zy + 21;
            const auto railBottom = klY - 6;
            const auto pitchY = railTop;
            const auto pitchHz = juce::jmax (10, railBottom - railTop);

            l.jog     = { jogX, jogY, jogSz, jogSz };
            l.pitch   = { pitchX, pitchY, pitchWz, pitchHz };
            l.play    = { btnX, playY, btnSz, btnSz };
            l.cue     = { btnX, cueY, btnSz, btnSz };
            l.keyLock = { klX, klY, klSize, klSize };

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
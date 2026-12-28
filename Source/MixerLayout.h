#pragma once

//==============================================================================
// Geometria do mixer e do seu canal — modelo mock 10 v0.2 (o que a app
// executa desde a migracao do layout desktop, decisao 2026-12-22).
//
// ANTES (ate 2026-12-27, achado 3.1 da auditoria de layout): este motor
// descrevia o modelo Figma antigo (mixer "109 px — DDJ-400", colunas de
// metade da largura, VU dentro do canal, posicoes absolutas dos nos) e os
// componentes corriam outra geometria inline — os gates de pixeis validavam
// codigo que a app nao executava. Agora e' ao contrario: o motor e' a fonte
// unica da geometria que os componentes correm, e o gate de paridade
// (tests/test_layout_parity.cpp) prova que os dois coincidem.
//
// Mixer (mock 10 v0.2, sandbox MixerStripComponent):
//   Coluna [linha de cima (flex) | crossfader 37px fixo na base];
//   a linha de cima e' [canal 40 | VU 14 | canal 40] na razao 40:14:40 da
//   largura REAL do mixer (94 px no layout desktop — RootLayout). Sem eixo
//   central (HANDOFF sec. 5.7). A coluna VU (14px) e' do mixer: meia barra
//   por deck (vuA/vuB) — o VU saiu do canal no mock 10.
//
// Canal (mock 10, pedido do utilizador 2026-12-21):
//   Knobs TRIM/HIGH/MID/LOW/FILTER compactos no TOPO (21px, unidade de
//   linha 32px, y inicial 4, centrados); CUE (30x14) e fader de volume
//   (10x46) ancorados à base. O canal e' simetrico: `mirrored` nao altera
//   a geometria (mantem-se na assinatura por compatibilidade de chamadas).
//
// Convencao de coordenadas (igual ao DeckLayout): os rectos saem no espaco
// do PAI (mixerBounds/stripBounds + origem), prontos a usar nos setBounds
// dos filhos. `scale` encolhe as dimensoes FIXAS dos controlos (crossfader,
// knobs, fader, cue); as colunas sao razao da largura real e nao encolhem
// (gate "A escala global encolhe as controlos mas nao as regioes").
//
// Funcao pura quando chamada sem componentes. Quando componentes sao
// passados, os bounds sao aplicados neles.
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
        juce::Rectangle<int> vuA;
        juce::Rectangle<int> vuB;
        juce::Rectangle<int> crossfader;

        //----------------------------------------------------------------------
        static MixerLayout calculate (const juce::Rectangle<int>& mixerBounds,
                                      float scale = 1.0f,
                                      juce::Component* channelAComp = nullptr,
                                      juce::Component* channelBComp = nullptr,
                                      juce::Component* crossfaderComp = nullptr,
                                      juce::Component* vuAComp = nullptr,
                                      juce::Component* vuBComp = nullptr)
        {
            const auto s = juce::jlimit (0.1f, 4.0f, scale);
            const auto scaled = [s] (double v) { return juce::roundToInt (v * s); };

            const auto ox = mixerBounds.getX();
            const auto oy = mixerBounds.getY();
            const auto w = mixerBounds.getWidth();
            const auto h = mixerBounds.getHeight();

            MixerLayout l;

            // ---- Crossfader: base, largura toda (36.67 -> 37, mock 10) ----
            const auto cfH = scaled (37);
            l.crossfader = { ox, oy + h - cfH, w, cfH };

            // ---- Linha de cima: canal 40 | VU 14 | canal 40 (40:14:40) ----
            // As colunas sao razao da largura REAL; o canal B recebe o resto
            // para a soma fechar sem buracos. A altura e' a util (sem o
            // crossfader).
            const auto colA = juce::roundToInt (w * 40.0 / 94.0);
            const auto colV = juce::roundToInt (w * 14.0 / 94.0);
            const auto colB = w - colA - colV;
            const auto topH = h - cfH;

            l.channelA = { ox, oy, colA, topH };
            l.channelB = { ox + colA + colV, oy, colB, topH };

            // Coluna VU (14px): uma barra por deck, meia coluna cada.
            const auto vuHalf = colV / 2;
            l.vuA = { ox + colA, oy, vuHalf, topH };
            l.vuB = { ox + colA + vuHalf, oy, colV - vuHalf, topH };

            // Aplica bounds aos componentes se fornecidos
            if (channelAComp != nullptr)   channelAComp->setBounds (l.channelA);
            if (channelBComp != nullptr)   channelBComp->setBounds (l.channelB);
            if (crossfaderComp != nullptr) crossfaderComp->setBounds (l.crossfader);
            if (vuAComp != nullptr)        vuAComp->setBounds (l.vuA);
            if (vuBComp != nullptr)        vuBComp->setBounds (l.vuB);

            return l;
        }
    };

    //==============================================================================
    struct ChannelStripLayout
    {
        // O VU NAO vive no canal (mock 10): a coluna central (14px) e' do
        // MixerComponent (vuA/vuB). Daqui so sais knobs, CUE e volume.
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
                                             juce::Component* knobTrimComp = nullptr,
                                             juce::Component* knobHighComp = nullptr,
                                             juce::Component* knobMidComp = nullptr,
                                             juce::Component* knobLowComp = nullptr,
                                             juce::Component* knobFilterComp = nullptr,
                                             juce::Component* cueComp = nullptr,
                                             juce::Component* volumeComp = nullptr)
        {
            // O canal mock 10 e' simetrico (tudo centrado): o espelhamento
            // troca zonas no deck, nao inverte o interior do canal.
            juce::ignoreUnused (mirrored);

            const auto s = juce::jlimit (0.1f, 4.0f, scale);
            const auto scaled = [s] (double v) { return juce::roundToInt (v * s); };

            const auto ox = stripBounds.getX();
            const auto oy = stripBounds.getY();
            const auto w = stripBounds.getWidth();
            const auto h = stripBounds.getHeight();

            ChannelStripLayout l;

            // ---- Base: volume ancorado ao fundo; CUE acima dele ----
            const auto faderH = scaled (46);
            const auto faderW = scaled (10);
            const auto cueH = scaled (14);
            const auto cueW = scaled (30);
            const auto cueGap = scaled (4);   // margem CUE-fader

            l.volume = { ox + w / 2 - faderW / 2, oy + h - faderH,
                         faderW, faderH };
            l.cue = { ox + w / 2 - cueW / 2,
                      oy + h - faderH - cueGap - cueH,
                      cueW, cueH };

            // ---- Knobs no topo: 21px, unidade 32, y inicial 4, centrados ----
            const auto knobW = scaled (21);
            const auto knobH = scaled (21);
            const auto knobUnit = scaled (32);
            const auto knobX = ox + w / 2 - knobW / 2;
            auto knobY = oy + scaled (4);

            auto placeKnob = [&] (juce::Rectangle<int>& rect, juce::Component* comp)
            {
                rect = { knobX, knobY, knobW, knobH };
                if (comp != nullptr)
                    comp->setBounds (rect);
                knobY += knobUnit;
            };

            placeKnob (l.knobTrim, knobTrimComp);
            placeKnob (l.knobHigh, knobHighComp);
            placeKnob (l.knobMid, knobMidComp);
            placeKnob (l.knobLow, knobLowComp);
            placeKnob (l.knobFilter, knobFilterComp);

            // Aplica bounds aos componentes do grupo de fundo
            if (cueComp != nullptr)     cueComp->setBounds (l.cue);
            if (volumeComp != nullptr)  volumeComp->setBounds (l.volume);

            return l;
        }
    };
} // namespace djdeck

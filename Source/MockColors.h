#pragma once

#include <juce_graphics/juce_graphics.h>
#include <juce_gui_basics/juce_gui_basics.h>

// ============================================================================
// Paleta dos mockups (docs/mockups/*.html + HANDOFF §9). Cada cor foi lida do
// CSS dos mockups — este ficheiro é a fonte de verdade única das cores, tal
// como Source/layout/LayoutPanels.h (FlexBox/Grid + dimensões de design) é a
// do layout.
// ============================================================================

namespace mock
{
    // 0xAARRGGBB -> juce::Colour (fromRGBA é o caminho não-depreciado;
    // verificado em juce_Colour.h:85 do vendor tree 9.0.5).
    inline juce::Colour rgba (uint32_t argb) noexcept
    {
        return juce::Colour::fromRGBA (static_cast<uint8_t> ((argb >> 16) & 0xffu),
                                       static_cast<uint8_t> ((argb >> 8) & 0xffu),
                                       static_cast<uint8_t> (argb & 0xffu),
                                       static_cast<uint8_t> ((argb >> 24) & 0xffu));
    }

    // ---- App / fundos (mock 11) ----
    inline const juce::Colour appBackground      = rgba (0xff0e0f12);
    inline const juce::Colour deckBackground     = rgba (0xff131419);
    inline const juce::Colour deckControlBg      = rgba (0xff1e1e1e);   // mock 08
    inline const juce::Colour displayBackground  = rgba (0xff1e1e1e);   // mock 07
    inline const juce::Colour miniwaveBackground = rgba (0xff10131c);   // mock 11
    inline const juce::Colour mixerBackground    = rgba (0xff1e1e1e);   // mock 10
    inline const juce::Colour sidebarBackground  = rgba (0xff1e1e1e);   // mock 11
    inline const juce::Colour separator          = rgba (0xff23242c);   // hairlines mock 11
    inline const juce::Colour separatorStrong    = rgba (0xff2c2d34);   // mocks 08/10
    inline const juce::Colour moduleSeparator    = rgba (0xff000000);   // divisoria entre modulos (preto, estilo Rekordbox)

    // ---- BigWaveform (mock 03: fundo chapado por deck; mock 11: agulha/rótulo) ----
    inline const juce::Colour bigwaveDeck1Bg     = rgba (0xff262a33);
    inline const juce::Colour bigwaveDeck2Bg     = rgba (0xff2a2633);
    inline const juce::Colour bigwaveDeck1Peaks  = rgba (0xff3a4152);   // tom acima do fundo
    inline const juce::Colour bigwaveDeck2Peaks  = rgba (0xff443a52);
    inline const juce::Colour needle             = rgba (0xfff2f2f6);   // mock 11 .pos
    inline const juce::Colour waveLabel          = rgba (0xff6f7f9a);   // mock 11 .lbl

    // ---- Miniwaveform (mock 11: textura + agulha móvel) ----
    inline const juce::Colour miniwavePeaks      = rgba (0xff26314a);
    inline const juce::Colour miniwaveNeedle     = rgba (0xffe8e8ec);

    // ---- Display (mock 07) ----
    inline const juce::Colour coverTeal          = rgba (0xff1c3a47);
    inline const juce::Colour coverDot           = rgba (0xff0a0a0a);
    inline const juce::Colour textWhite          = rgba (0xffffffff);
    inline const juce::Colour textGray           = rgba (0xffa0a0a0);
    inline const juce::Colour buttonBackground   = rgba (0xff26262b);
    inline const juce::Colour buttonBorder       = rgba (0xff3a3a42);
    inline const juce::Colour buttonText         = rgba (0xffb0b0b6);

    // ---- Pads (mock 08) ----
    inline const juce::Colour padBackground      = rgba (0xff0f0f0f);
    inline const juce::Colour padBorder          = rgba (0xff34353d);
    inline const juce::Colour padsLabel          = rgba (0xff6f7079);

    // ---- Jog (mock 08) ----
    inline const juce::Colour jogOuterRing       = rgba (0xffd5d5d6);
    inline const juce::Colour jogCut             = rgba (0xff14151a);
    inline const juce::Colour jogFill            = rgba (0xff1b1b1b);
    inline const juce::Colour jogInnerBorder     = rgba (0xff8cacf2);
    inline const juce::Colour jogInnerFill       = rgba (0xff000000);
    inline const juce::Colour jogRed             = rgba (0xffd0453a);
    inline const juce::Colour jogPctGray         = rgba (0xffc8c9d0);
    inline const juce::Colour jogPctGreen        = rgba (0xff7fd0a0);

    // ---- Transport + pitch (mock 08) ----
    inline const juce::Colour cueBorder          = rgba (0xffe8843a);
    inline const juce::Colour cueBackground      = rgba (0xff241a12);
    inline const juce::Colour playBorder         = rgba (0xff4caf6e);
    inline const juce::Colour playBackground     = rgba (0xff14231a);
    inline const juce::Colour pitchBlue          = rgba (0xff5b9bd5);
    inline const juce::Colour rail               = rgba (0xff3a3b42);
    inline const juce::Colour cursorLight        = rgba (0xffb9bac2);   // cursor do pitch
    inline const juce::Colour cursorBright       = rgba (0xffc2c3cb);   // cursores do mixer

    // ---- Mixer (mock 10) ----
    inline const juce::Colour knobBackground     = rgba (0xff2a2b31);
    inline const juce::Colour knobBorder         = rgba (0xff3c3d45);
    inline const juce::Colour knobPointer        = rgba (0xffe8e8ec);
    inline const juce::Colour knobLabel          = rgba (0xff9a9ba3);
    inline const juce::Colour cueButtonBlue      = rgba (0xff2563c0);
    inline const juce::Colour vuGreen            = rgba (0xff3fae5a);
    inline const juce::Colour vuGreenMid         = rgba (0xff46b45f);
    inline const juce::Colour vuYellow           = rgba (0xffe0b83e);
    inline const juce::Colour vuRed              = rgba (0xffd05038);

    // ---- Tabela de faixas (browse, lado direito) ----
    inline const juce::Colour tableHeaderBackground  = rgba (0xff1e1e1e);   // cabecalho de colunas
    inline const juce::Colour tableRowFirst          = rgba (0xff0f0f0f);   // linha 0, 2, 4...
    inline const juce::Colour tableRowSecond         = rgba (0xff1e1e1e);   // linha 1, 3, 5...

    // ---- Browser (mock 11) ----
    inline const juce::Colour sidebarGroup       = rgba (0xff6f7079);
    inline const juce::Colour sidebarItem        = rgba (0xffc8c9d0);
    inline const juce::Colour sidebarSelected    = rgba (0xff2563c0);
    inline const juce::Colour trackHeader        = rgba (0xff8b8c94);
    inline const juce::Colour trackRow           = rgba (0xffc8c9d0);
    inline const juce::Colour trackRowEven       = rgba (0xff14151a);
    inline const juce::Colour trackRowSelected   = rgba (0xff1e2a3a);
    inline const juce::Colour trackRowBorder     = rgba (0xff1c1d22);
    inline const juce::Colour keyColumn          = rgba (0xff8cacf2);
}

namespace mock
{
    // Botao dos mockups 07/08: fundo #26262B, texto #B0B0B6. Usado pelos
    // TextButtons reais (BEAT SYNC/GRID/MASTER) para que a funcionalidade
    // viva dentro da aparencia do mock. O JUCE 9 so expoe estes quatro IDs
    // por botao (sem outline nem setFont): a borda/fina do mock fica para o
    // LookAndFeel da fase de polish.
    inline void styleMockButton (juce::TextButton& b)
    {
        b.setColour (juce::TextButton::buttonColourId, buttonBackground);
        b.setColour (juce::TextButton::buttonOnColourId, separatorStrong);
        b.setColour (juce::TextButton::textColourOffId, buttonText);
        b.setColour (juce::TextButton::textColourOnId, buttonText);
    }
} // namespace mock
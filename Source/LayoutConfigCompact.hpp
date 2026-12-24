//==============================================================================
//
//  LayoutConfigCompact.hpp — GERADO AUTOMATICAMENTE a partir de Source/layout.compact.json
//  NÃO EDITAR À MÃO. Rode: python tools/layout_codegen.py Source/layout.compact.json Source/LayoutConfigCompact.hpp
//
//  Constantes de UI centralizadas para djdeck (cores, proporções,
//  tipografia, regras de espelhamento). Sem parsing de JSON em runtime.
//
//==============================================================================

#pragma once

#ifndef DJDECK_LAYOUT_CONFIG_COMPACT_HPP
#define DJDECK_LAYOUT_CONFIG_COMPACT_HPP

#include <juce_graphics/juce_graphics.h>

namespace djdeck {
namespace layout {
namespace compact {

// Tela (px)
constexpr int screenWidth  = 1289.0;
constexpr int screenHeight = 904.0;

// Seções verticais (percentagem da altura da janela)
constexpr int sectionBigwaveformsHeightPercent = 0;
constexpr int sectionBigwaveformsHeightPx        = 137;
constexpr int sectionDecksandmixerHeightPercent = 0;
constexpr int sectionDecksandmixerHeightPx        = 242;
constexpr int sectionLibraryHeightPercent = 0;
constexpr int sectionLibraryHeightPx        = 434;

// Colunas da seção Decks+Mixer (% da largura)
constexpr int deckAWidthPercent  = 45;
constexpr int mixerWidthPercent  = 10;
constexpr int deckBWidthPercent  = 45;

// Larguras absolutas dos decks (px, medida do Figma)
constexpr int deckAWidthPx  = 671;
constexpr int mixerWidthPx  = 109;
constexpr int deckBWidthPx  = 671;

// Alturas absolutas dos decks (px, medida do Figma)
constexpr int deckAHeightPx  = 242;
constexpr int mixerHeightPx  = 242;
constexpr int deckBHeightPx  = 242;

// Colunas da Biblioteca (% da largura)
constexpr int libraryTreeWidthPercent  = 249;
constexpr int trackListWidthPercent    = 1203;

// Espaçamento (px)
constexpr int gapTiny = 2;
constexpr int gapSmall = 4;
constexpr int gapMedium = 8;
constexpr int gapLarge = 16;
constexpr int panelInnerMargin = 8;
constexpr int sectionBorder = 1;

// Cores (valores medidos no Rekordbox — docs/DOCUMENTACAO_LAYOUT_UI.md §1)
namespace colours {
    // surfaces
    inline const juce::Colour Background = juce::Colour(0xff191919);
    inline const juce::Colour Panel = juce::Colour(0xff1A1A1A);
    inline const juce::Colour Panelraised = juce::Colour(0xff282828);
    inline const juce::Colour Mixerbackground = juce::Colour(0xff0F0F14);
    inline const juce::Colour Canvas = juce::Colour(0xff000000);
    inline const juce::Colour Separator = juce::Colour(0xff323232);
    // text
    inline const juce::Colour Primary = juce::Colour(0xffFFFFFF);
    inline const juce::Colour Secondary = juce::Colour(0xffCCCCCC);
    inline const juce::Colour Tertiary = juce::Colour(0xffAEAEAE);
    inline const juce::Colour Disabled = juce::Colour(0xff707070);
    // states
    inline const juce::Colour Accent = juce::Colour(0xff007DE1);
    inline const juce::Colour Selection = juce::Colour(0xff052E64);
    inline const juce::Colour Hover = juce::Colour(0xff2A2A2A);
    inline const juce::Colour Artwork = juce::Colour(0xff156082);
    // djSemantics
    inline const juce::Colour Loop = juce::Colour(0xffFF8C00);
    inline const juce::Colour Cue = juce::Colour(0xffA63031);
    inline const juce::Colour Rating = juce::Colour(0xffDEAB38);
    inline const juce::Colour Needle = juce::Colour(0xffFFFFFF);
    inline const juce::Colour Beatgrid = juce::Colour(0xffB8B8B8);
    inline const juce::Colour Downbeat = juce::Colour(0xffA30000);
    // waveform
    inline const juce::Colour Deck1 = juce::Colour(0xff007DE1);
    inline const juce::Colour Deck2 = juce::Colour(0xffA63031);
    inline const juce::Colour Low = juce::Colour(0xff006EFF);
    inline const juce::Colour Mid = juce::Colour(0xff00B4C2);
    inline const juce::Colour High = juce::Colour(0xff3EB4B4);
    inline const juce::Colour Region = juce::Colour(0xff805200);
    // mixer
    inline const juce::Colour KnobBody = juce::Colour(0xff2A2A2A);
    inline const juce::Colour KnobBorder = juce::Colour(0xff4D4D59);
    inline const juce::Colour VuMeter = juce::Colour(0xff26262E);
    inline const juce::Colour VolumeButton = juce::Colour(0xffCCCCD9);
    inline const juce::Colour VolumeRail = juce::Colour(0xff333340);
    inline const juce::Colour CueColor = juce::Colour(0xff2666F2);
    inline const juce::Colour TextPrimary = juce::Colour(0xffF2F2F2);

    // Hot cue pads — 8 cores distintas
    inline const juce::Colour hotCue[8] = {
        juce::Colour(0xff007aff),
        juce::Colour(0xff00ff00),
        juce::Colour(0xffaf7ac7),
        juce::Colour(0xffff8c00),
        juce::Colour(0xff00b4c2),
        juce::Colour(0xffff6ec7),
        juce::Colour(0xffffd700),
        juce::Colour(0xffff0000)
    };
}

// Tipografia (px)
namespace typography {
    inline const char* fontFamily = "Inter";
    constexpr int deckNumberSizePx = 14;
    constexpr int deckNumberWeight  = juce::Font::bold;
    constexpr int titleSizePx = 15;
    constexpr int titleWeight  = juce::Font::bold;
    constexpr int artistSizePx = 11;
    constexpr int artistWeight  = juce::Font::plain;
    constexpr int bpmSizePx = 11;
    constexpr int bpmWeight  = juce::Font::plain;
    constexpr int timeSizePx = 14;
    constexpr int timeWeight  = juce::Font::bold;
    constexpr int jogBpmSizePx = 15;
    constexpr int jogBpmWeight  = juce::Font::bold;
    constexpr int jogPitchSizePx = 9;
    constexpr int jogPitchWeight  = juce::Font::plain;
    constexpr int bigWaveformLabelSizePx = 11;
    constexpr int bigWaveformLabelWeight  = juce::Font::bold;
    constexpr int libraryHeaderSizePx = 11;
    constexpr int libraryHeaderWeight  = juce::Font::bold;
    constexpr int libraryRowSizePx = 11;
    constexpr int libraryRowWeight  = juce::Font::plain;
}

// Regras de espelhamento dos decks
constexpr bool mirroringEnabled = true;

// Beat Jump / Hot Cue pads
constexpr bool PadsgridMirroredLeft  = true;
constexpr bool PadsgridMirroredRight = false;
// Jog wheel + CUE / Play
constexpr bool JogwheelMirroredLeft  = false;
constexpr bool JogwheelMirroredRight = true;
// CUE and play/pause
constexpr bool CueplaybuttonsMirroredLeft  = true;
constexpr bool CueplaybuttonsMirroredRight = false;
// EQ knob labels
constexpr bool EqlabelsMirroredLeft  = false;
constexpr bool EqlabelsMirroredRight = true;

// Especificações do deck
namespace deckHeader {
    constexpr int heightPx = 44;
    constexpr int DecknumberWidthPx  = 7;
    constexpr int DecknumberHeightPx = 17;
    constexpr int ArtworkWidthPx  = 36;
    constexpr int ArtworkHeightPx = 36;
    constexpr int ArtworkXpx = 28;
    constexpr int ArtworkYpx = 2;
    constexpr int TitleWidthPx  = 161;
    constexpr int TitleHeightPx = 18;
    constexpr int ArtistWidthPx  = 58;
    constexpr int ArtistHeightPx = 13;
    constexpr int BpmkeyWidthPx  = 55;
    constexpr int BpmkeyHeightPx = 13;
    constexpr int ElapsedtimeWidthPx  = 68;
    constexpr int ElapsedtimeHeightPx = 17;
    constexpr int RemainingtimeWidthPx  = 61;
    constexpr int RemainingtimeHeightPx = 17;
    constexpr int SyncWidthPx  = 64;
    constexpr int SyncHeightPx = 20;
    constexpr int MasterWidthPx  = 64;
    constexpr int MasterHeightPx = 20;
    constexpr int CamelotkeyWidthPx  = 41;
    constexpr int CamelotkeyHeightPx = 32;
}
namespace deckTransport {
    constexpr int heightPx = 38;
}
namespace deckMiniWaveform {
    constexpr int widthPx  = 670;
    constexpr int heightPx = 34;
}
namespace deckCue {
    constexpr int widthPx  = 26;
    constexpr int heightPx = 26;
}
namespace deckPlay {
    constexpr int widthPx  = 26;
    constexpr int heightPx = 26;
}

// Especificações de componentes
namespace knob {
    constexpr float indicatorLengthPercent = 70;
    constexpr int   arcThicknessPx         = 2;
    constexpr float arcDegrees             = 270;
    constexpr int   labelSizePx            = 11;
    constexpr bool  labelBelow             = true;
}
namespace slider {
    namespace vertical {
        constexpr int railWidthPx    = 4;
        constexpr int handleHeightPx = 18;
    }
    namespace horizontal {
        constexpr int railHeightPx  = 4;
        constexpr int handleWidthPx = 24;
    }
}
namespace jogWheel {
    constexpr int diameterPx  = 102;
    constexpr int innerCirclePx = 88;
    constexpr int centerCirclePx = 64;
    namespace bpm {
        constexpr float widthPx  = 58.49f;
        constexpr float heightPx = 20.42f;
        constexpr int   sizePx   = 15;
        constexpr int   weight   = juce::Font::bold;
    }
    namespace pitch {
        constexpr float widthPx  = 52.0f;
        constexpr float heightPx = 11.0f;
        constexpr int   sizePx   = 9;
        constexpr int   weight   = juce::Font::plain;
    }
}
namespace pads {
    constexpr int cols = 4;
    constexpr int rows = 2;
    constexpr int total = 8;
}
namespace vumeter {
    constexpr int widthPx  = 2;
    constexpr int heightPx = 118;
    constexpr float minDb = -60;
    constexpr float maxDb = 0;
    constexpr int vumeterMarksDb[] = {
        0, -3, -6, -10, -16, -22, -32, -48,
    };
    constexpr int clipLedHeightPx = 4;
}
namespace eq {
    constexpr float minDb = -12.0f;
    constexpr float maxDb = 12.0f;
    constexpr float resolutionDb = 0.5f;
    struct Band { const char* name; const char* type; float frequencyHz; float q; };
    constexpr Band bands[] = {
        {"LOW", "lowShelf", 250.0f, 0.7f},
        {"MID", "peak", 1000.0f, 1.0f},
        {"HIGH", "highShelf", 4000.0f, 0.7f},
    };
}
namespace crossfader {
    constexpr float centerGain = 0.707f;
    namespace assignButton {
        constexpr int widthPx  = 12;
        constexpr int heightPx = 10;
    }
    namespace rail {
        constexpr int widthPx  = 100;
        constexpr int heightPx = 2;
    }
}
namespace volumeFader {
    namespace thumb {
        constexpr int widthPx  = 10;
        constexpr int heightPx = 7;
    }
    namespace rail {
        constexpr int widthPx  = 2;
        constexpr int heightPx = 46;
    }
}
namespace mixerCue {
    constexpr float  widthPx  = 29.82f;
    constexpr int heightPx = 14;
}

// Nós do Figma (profundidade 0 e 1) — fileKey PMtBwOyK1ojgjNT2vZgu5J
namespace figmaCanvas {
    constexpr float  widthPx  = 1289.0f;
    constexpr float heightPx = 904.0f;
}

namespace figmaNode1_5 {
    constexpr float  xPx  = 0.0f;
    constexpr float  yPx  = 0.0f;
    constexpr float  widthPx  = 1289.0f;
    constexpr float heightPx = 904.0f;
}

namespace figmaNode1_3 {
    constexpr float  xPx  = -78.0f;
    constexpr float  yPx  = -48.0f;
    constexpr float  widthPx  = 1452.0f;
    constexpr float heightPx = 975.0f;
}

namespace figmaNode1_226 {
    constexpr float  xPx  = 652.0f;
    constexpr float  yPx  = 671.0f;
    constexpr float  widthPx  = 622.0f;
    constexpr float heightPx = 205.0f;
}

namespace figmaNode1_227 {
    constexpr float  xPx  = 652.0f;
    constexpr float  yPx  = 671.0f;
    constexpr float  widthPx  = 622.0f;
    constexpr float heightPx = 205.0f;
}

namespace figmaNode1_228 {
    constexpr float  xPx  = 654.0f;
    constexpr float  yPx  = 674.0f;
    constexpr float  widthPx  = 618.0f;
    constexpr float heightPx = 3.0f;
}

namespace figmaNode1_229 {
    constexpr float  xPx  = 654.0f;
    constexpr float  yPx  = 677.0f;
    constexpr float  widthPx  = 93.0f;
    constexpr float heightPx = 46.0f;
}

namespace figmaNode1_230 {
    constexpr float  xPx  = 695.0f;
    constexpr float  yPx  = 688.0f;
    constexpr float  widthPx  = 20.0f;
    constexpr float heightPx = 39.0f;
}

namespace figmaNode1_231 {
    constexpr float  xPx  = 682.0f;
    constexpr float  yPx  = 677.0f;
    constexpr float  widthPx  = 41.0f;
    constexpr float heightPx = 18.0f;
}

namespace figmaNode1_232 {
    constexpr float  xPx  = 747.0f;
    constexpr float  yPx  = 677.0f;
    constexpr float  widthPx  = 525.0f;
    constexpr float heightPx = 46.0f;
}

namespace figmaNode1_233 {
    constexpr float  xPx  = 675.0f;
    constexpr float  yPx  = 736.0f;
    constexpr float  widthPx  = 50.0f;
    constexpr float heightPx = 18.0f;
}

namespace figmaNode1_234 {
    constexpr float  xPx  = 685.0f;
    constexpr float  yPx  = 749.0f;
    constexpr float  widthPx  = 41.0f;
    constexpr float heightPx = 35.0f;
}

namespace figmaNode1_235 {
    constexpr float  xPx  = 787.0f;
    constexpr float  yPx  = 684.0f;
    constexpr float  widthPx  = 310.0f;
    constexpr float heightPx = 29.0f;
}

namespace figmaNode1_236 {
    constexpr float  xPx  = 749.0f;
    constexpr float  yPx  = 736.0f;
    constexpr float  widthPx  = 83.0f;
    constexpr float heightPx = 25.0f;
}

namespace figmaNode1_237 {
    constexpr float  xPx  = 749.0f;
    constexpr float  yPx  = 770.0f;
    constexpr float  widthPx  = 83.0f;
    constexpr float heightPx = 25.0f;
}

namespace figmaNode1_238 {
    constexpr float  xPx  = 756.0f;
    constexpr float  yPx  = 774.0f;
    constexpr float  widthPx  = 67.0f;
    constexpr float heightPx = 16.0f;
}

namespace figmaNode1_239 {
    constexpr float  xPx  = 753.0f;
    constexpr float  yPx  = 740.0f;
    constexpr float  widthPx  = 75.0f;
    constexpr float heightPx = 16.0f;
}

namespace figmaNode1_240 {
    constexpr float  xPx  = 853.0f;
    constexpr float  yPx  = 735.0f;
    constexpr float  widthPx  = 93.0f;
    constexpr float heightPx = 16.0f;
}

namespace figmaNode1_241 {
    constexpr float  xPx  = 845.0f;
    constexpr float  yPx  = 741.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 5.0f;
}

namespace figmaNode1_242 {
    constexpr float  xPx  = 846.0f;
    constexpr float  yPx  = 747.0f;
    constexpr float  widthPx  = 175.0f;
    constexpr float heightPx = 58.0f;
}

namespace figmaNode1_243 {
    constexpr float  xPx  = 1162.0f;
    constexpr float  yPx  = 733.0f;
    constexpr float  widthPx  = 100.0f;
    constexpr float heightPx = 60.0f;
}

namespace figmaNode1_244 {
    constexpr float  xPx  = 1173.0f;
    constexpr float  yPx  = 749.0f;
    constexpr float  widthPx  = 83.0f;
    constexpr float heightPx = 44.0f;
}

namespace figmaNode1_245 {
    constexpr float  xPx  = 1168.0f;
    constexpr float  yPx  = 735.0f;
    constexpr float  widthPx  = 29.0f;
    constexpr float heightPx = 16.0f;
}

namespace figmaNode1_248 {
    constexpr float  xPx  = 749.0f;
    constexpr float  yPx  = 847.0f;
    constexpr float  widthPx  = 220.0f;
    constexpr float heightPx = 4.0f;
}

namespace figmaNode1_249 {
    constexpr float  xPx  = 973.0f;
    constexpr float  yPx  = 847.0f;
    constexpr float  widthPx  = 287.0f;
    constexpr float heightPx = 4.0f;
}

namespace figmaNode1_251 {
    constexpr float  xPx  = 1070.0f;
    constexpr float  yPx  = 762.0f;
    constexpr float  widthPx  = 84.0f;
    constexpr float heightPx = 39.0f;
}

namespace figmaNode1_252 {
    constexpr float  xPx  = 1038.0f;
    constexpr float  yPx  = 735.0f;
    constexpr float  widthPx  = 46.0f;
    constexpr float heightPx = 16.0f;
}

namespace figmaNode1_253 {
    constexpr float  xPx  = 682.0f;
    constexpr float  yPx  = 838.0f;
    constexpr float  widthPx  = 36.0f;
    constexpr float heightPx = 29.0f;
}

namespace figmaNode1_254 {
    constexpr float  xPx  = 663.0f;
    constexpr float  yPx  = 792.0f;
    constexpr float  widthPx  = 74.0f;
    constexpr float heightPx = 17.0f;
}

namespace figmaNode1_255 {
    constexpr float  xPx  = 671.0f;
    constexpr float  yPx  = 821.0f;
    constexpr float  widthPx  = 61.0f;
    constexpr float heightPx = 15.0f;
}

namespace figmaNode1_259 {
    constexpr float  xPx  = 1103.0f;
    constexpr float  yPx  = 736.0f;
    constexpr float  widthPx  = 49.0f;
    constexpr float heightPx = 23.0f;
}

namespace figmaNode1_260 {
    constexpr float  xPx  = 1114.0f;
    constexpr float  yPx  = 739.0f;
    constexpr float  widthPx  = 22.0f;
    constexpr float heightPx = 18.0f;
}

namespace figmaNode1_749 {
    constexpr float  xPx  = 751.0f;
    constexpr float  yPx  = 815.94f;
    constexpr float  widthPx  = 506.0f;
    constexpr float heightPx = 45.06f;
}

namespace figmaNode1_750 {
    constexpr float  xPx  = 751.0f;
    constexpr float  yPx  = 828.97f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 20.09f;
}

namespace figmaNode1_751 {
    constexpr float  xPx  = 754.41f;
    constexpr float  yPx  = 828.97f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 20.09f;
}

namespace figmaNode1_752 {
    constexpr float  xPx  = 757.25f;
    constexpr float  yPx  = 818.39f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 41.26f;
}

namespace figmaNode1_753 {
    constexpr float  xPx  = 761.22f;
    constexpr float  yPx  = 836.03f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 7.33f;
}

namespace figmaNode1_754 {
    constexpr float  xPx  = 764.63f;
    constexpr float  yPx  = 824.36f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 29.59f;
}

namespace figmaNode1_755 {
    constexpr float  xPx  = 767.47f;
    constexpr float  yPx  = 832.77f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 13.03f;
}

namespace figmaNode1_756 {
    constexpr float  xPx  = 770.88f;
    constexpr float  yPx  = 828.97f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 20.09f;
}

namespace figmaNode1_757 {
    constexpr float  xPx  = 774.85f;
    constexpr float  yPx  = 833.59f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 10.86f;
}

namespace figmaNode1_758 {
    constexpr float  xPx  = 778.26f;
    constexpr float  yPx  = 827.61f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 21.44f;
}

namespace figmaNode1_759 {
    constexpr float  xPx  = 781.1f;
    constexpr float  yPx  = 824.36f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 29.59f;
}

namespace figmaNode1_760 {
    constexpr float  xPx  = 784.51f;
    constexpr float  yPx  = 827.61f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 21.44f;
}

namespace figmaNode1_761 {
    constexpr float  xPx  = 788.48f;
    constexpr float  yPx  = 819.74f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 39.9f;
}

namespace figmaNode1_762 {
    constexpr float  xPx  = 791.32f;
    constexpr float  yPx  = 824.36f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 29.59f;
}

namespace figmaNode1_763 {
    constexpr float  xPx  = 794.73f;
    constexpr float  yPx  = 824.36f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 29.59f;
}

namespace figmaNode1_764 {
    constexpr float  xPx  = 798.14f;
    constexpr float  yPx  = 836.03f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 7.33f;
}

namespace figmaNode1_765 {
    constexpr float  xPx  = 800.98f;
    constexpr float  yPx  = 830.06f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 19.0f;
}

namespace figmaNode1_766 {
    constexpr float  xPx  = 804.95f;
    constexpr float  yPx  = 819.74f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 39.9f;
}

namespace figmaNode1_767 {
    constexpr float  xPx  = 808.36f;
    constexpr float  yPx  = 834.94f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 8.41f;
}

namespace figmaNode1_768 {
    constexpr float  xPx  = 811.77f;
    constexpr float  yPx  = 819.74f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 39.9f;
}

namespace figmaNode1_769 {
    constexpr float  xPx  = 814.6f;
    constexpr float  yPx  = 824.36f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 27.41f;
}

namespace figmaNode1_770 {
    constexpr float  xPx  = 818.58f;
    constexpr float  yPx  = 818.39f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 41.26f;
}

namespace figmaNode1_771 {
    constexpr float  xPx  = 821.99f;
    constexpr float  yPx  = 818.39f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 41.26f;
}

namespace figmaNode1_772 {
    constexpr float  xPx  = 824.83f;
    constexpr float  yPx  = 818.39f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 41.26f;
}

namespace figmaNode1_773 {
    constexpr float  xPx  = 828.23f;
    constexpr float  yPx  = 823.0f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 32.03f;
}

namespace figmaNode1_774 {
    constexpr float  xPx  = 832.21f;
    constexpr float  yPx  = 815.94f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 45.06f;
}

namespace figmaNode1_775 {
    constexpr float  xPx  = 835.05f;
    constexpr float  yPx  = 834.94f;
    constexpr float  widthPx  = 3.41f;
    constexpr float heightPx = 8.41f;
}

namespace figmaNode1_776 {
    constexpr float  xPx  = 839.02f;
    constexpr float  yPx  = 834.94f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 8.41f;
}

namespace figmaNode1_777 {
    constexpr float  xPx  = 842.43f;
    constexpr float  yPx  = 830.06f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 16.56f;
}

namespace figmaNode1_778 {
    constexpr float  xPx  = 846.41f;
    constexpr float  yPx  = 832.77f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 13.03f;
}

namespace figmaNode1_779 {
    constexpr float  xPx  = 849.25f;
    constexpr float  yPx  = 827.61f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 21.44f;
}

namespace figmaNode1_780 {
    constexpr float  xPx  = 852.65f;
    constexpr float  yPx  = 830.06f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 16.56f;
}

namespace figmaNode1_781 {
    constexpr float  xPx  = 856.06f;
    constexpr float  yPx  = 826.8f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 23.61f;
}

namespace figmaNode1_782 {
    constexpr float  xPx  = 858.9f;
    constexpr float  yPx  = 828.97f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 20.09f;
}

namespace figmaNode1_783 {
    constexpr float  xPx  = 862.88f;
    constexpr float  yPx  = 832.77f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 13.03f;
}

namespace figmaNode1_784 {
    constexpr float  xPx  = 866.28f;
    constexpr float  yPx  = 832.77f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 13.03f;
}

namespace figmaNode1_785 {
    constexpr float  xPx  = 869.69f;
    constexpr float  yPx  = 826.8f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 23.61f;
}

namespace figmaNode1_786 {
    constexpr float  xPx  = 872.53f;
    constexpr float  yPx  = 830.06f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 16.56f;
}

namespace figmaNode1_787 {
    constexpr float  xPx  = 876.51f;
    constexpr float  yPx  = 824.36f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 27.41f;
}

namespace figmaNode1_788 {
    constexpr float  xPx  = 879.91f;
    constexpr float  yPx  = 828.97f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 20.09f;
}

namespace figmaNode1_789 {
    constexpr float  xPx  = 882.75f;
    constexpr float  yPx  = 826.8f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 23.61f;
}

namespace figmaNode1_790 {
    constexpr float  xPx  = 886.16f;
    constexpr float  yPx  = 832.77f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 13.03f;
}

namespace figmaNode1_791 {
    constexpr float  xPx  = 890.14f;
    constexpr float  yPx  = 833.59f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 10.86f;
}

namespace figmaNode1_792 {
    constexpr float  xPx  = 892.98f;
    constexpr float  yPx  = 819.74f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 39.9f;
}

namespace figmaNode1_793 {
    constexpr float  xPx  = 896.38f;
    constexpr float  yPx  = 824.36f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 29.59f;
}

namespace figmaNode1_794 {
    constexpr float  xPx  = 899.79f;
    constexpr float  yPx  = 824.36f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 29.59f;
}

namespace figmaNode1_795 {
    constexpr float  xPx  = 903.77f;
    constexpr float  yPx  = 834.94f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 8.41f;
}

namespace figmaNode1_796 {
    constexpr float  xPx  = 906.6f;
    constexpr float  yPx  = 833.59f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 10.86f;
}

namespace figmaNode1_797 {
    constexpr float  xPx  = 910.01f;
    constexpr float  yPx  = 819.74f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 37.73f;
}

namespace figmaNode1_798 {
    constexpr float  xPx  = 913.42f;
    constexpr float  yPx  = 824.36f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 29.59f;
}

namespace figmaNode1_799 {
    constexpr float  xPx  = 916.26f;
    constexpr float  yPx  = 815.94f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 45.06f;
}

namespace figmaNode1_800 {
    constexpr float  xPx  = 920.23f;
    constexpr float  yPx  = 819.74f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 39.9f;
}

namespace figmaNode1_801 {
    constexpr float  xPx  = 923.64f;
    constexpr float  yPx  = 824.36f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 27.41f;
}

namespace figmaNode1_802 {
    constexpr float  xPx  = 926.48f;
    constexpr float  yPx  = 826.8f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 23.61f;
}

namespace figmaNode1_803 {
    constexpr float  xPx  = 929.89f;
    constexpr float  yPx  = 830.06f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 16.56f;
}

namespace figmaNode1_804 {
    constexpr float  xPx  = 933.86f;
    constexpr float  yPx  = 815.94f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 45.06f;
}

namespace figmaNode1_805 {
    constexpr float  xPx  = 937.27f;
    constexpr float  yPx  = 824.36f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 29.59f;
}

namespace figmaNode1_806 {
    constexpr float  xPx  = 940.11f;
    constexpr float  yPx  = 817.03f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 43.97f;
}

namespace figmaNode1_807 {
    constexpr float  xPx  = 943.52f;
    constexpr float  yPx  = 833.59f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 10.86f;
}

namespace figmaNode1_808 {
    constexpr float  xPx  = 947.49f;
    constexpr float  yPx  = 828.97f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 20.09f;
}

namespace figmaNode1_809 {
    constexpr float  xPx  = 950.33f;
    constexpr float  yPx  = 818.39f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 41.26f;
}

namespace figmaNode1_810 {
    constexpr float  xPx  = 953.74f;
    constexpr float  yPx  = 827.61f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 21.44f;
}

namespace figmaNode1_811 {
    constexpr float  xPx  = 957.15f;
    constexpr float  yPx  = 817.03f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 43.97f;
}

namespace figmaNode1_812 {
    constexpr float  xPx  = 959.99f;
    constexpr float  yPx  = 817.03f;
    constexpr float  widthPx  = 3.41f;
    constexpr float heightPx = 43.97f;
}

namespace figmaNode1_813 {
    constexpr float  xPx  = 963.96f;
    constexpr float  yPx  = 824.36f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 29.59f;
}

namespace figmaNode1_814 {
    constexpr float  xPx  = 967.37f;
    constexpr float  yPx  = 821.91f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 34.47f;
}

namespace figmaNode1_815 {
    constexpr float  xPx  = 970.78f;
    constexpr float  yPx  = 824.36f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 27.41f;
}

namespace figmaNode1_816 {
    constexpr float  xPx  = 973.62f;
    constexpr float  yPx  = 824.36f;
    constexpr float  widthPx  = 3.41f;
    constexpr float heightPx = 27.41f;
}

namespace figmaNode1_817 {
    constexpr float  xPx  = 977.59f;
    constexpr float  yPx  = 827.61f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 21.44f;
}

namespace figmaNode1_818 {
    constexpr float  xPx  = 981.0f;
    constexpr float  yPx  = 833.59f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 10.86f;
}

namespace figmaNode1_819 {
    constexpr float  xPx  = 983.84f;
    constexpr float  yPx  = 830.06f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 19.0f;
}

namespace figmaNode1_820 {
    constexpr float  xPx  = 987.25f;
    constexpr float  yPx  = 827.61f;
    constexpr float  widthPx  = 3.41f;
    constexpr float heightPx = 21.44f;
}

namespace figmaNode1_821 {
    constexpr float  xPx  = 991.22f;
    constexpr float  yPx  = 817.03f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 43.97f;
}

namespace figmaNode1_822 {
    constexpr float  xPx  = 994.06f;
    constexpr float  yPx  = 819.74f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 39.9f;
}

namespace figmaNode1_823 {
    constexpr float  xPx  = 997.47f;
    constexpr float  yPx  = 824.36f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 27.41f;
}

namespace figmaNode1_824 {
    constexpr float  xPx  = 1000.88f;
    constexpr float  yPx  = 828.97f;
    constexpr float  widthPx  = 3.41f;
    constexpr float heightPx = 20.09f;
}

namespace figmaNode1_825 {
    constexpr float  xPx  = 1004.85f;
    constexpr float  yPx  = 824.36f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 29.59f;
}

namespace figmaNode1_826 {
    constexpr float  xPx  = 1007.69f;
    constexpr float  yPx  = 824.36f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 29.59f;
}

namespace figmaNode1_827 {
    constexpr float  xPx  = 1011.1f;
    constexpr float  yPx  = 819.74f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 39.9f;
}

namespace figmaNode1_828 {
    constexpr float  xPx  = 1014.51f;
    constexpr float  yPx  = 824.36f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 29.59f;
}

namespace figmaNode1_829 {
    constexpr float  xPx  = 1017.35f;
    constexpr float  yPx  = 830.06f;
    constexpr float  widthPx  = 3.41f;
    constexpr float heightPx = 16.56f;
}

namespace figmaNode1_830 {
    constexpr float  xPx  = 1021.32f;
    constexpr float  yPx  = 836.03f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 7.33f;
}

namespace figmaNode1_831 {
    constexpr float  xPx  = 1024.73f;
    constexpr float  yPx  = 824.36f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 27.41f;
}

namespace figmaNode1_832 {
    constexpr float  xPx  = 1027.57f;
    constexpr float  yPx  = 817.03f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 43.97f;
}

namespace figmaNode1_833 {
    constexpr float  xPx  = 1030.98f;
    constexpr float  yPx  = 823.0f;
    constexpr float  widthPx  = 3.41f;
    constexpr float heightPx = 32.03f;
}

namespace figmaNode1_834 {
    constexpr float  xPx  = 1034.95f;
    constexpr float  yPx  = 824.36f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 29.59f;
}

namespace figmaNode1_835 {
    constexpr float  xPx  = 1038.36f;
    constexpr float  yPx  = 818.39f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 41.26f;
}

namespace figmaNode1_836 {
    constexpr float  xPx  = 1041.2f;
    constexpr float  yPx  = 834.94f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 8.41f;
}

namespace figmaNode1_837 {
    constexpr float  xPx  = 1044.6f;
    constexpr float  yPx  = 818.39f;
    constexpr float  widthPx  = 3.41f;
    constexpr float heightPx = 41.26f;
}

namespace figmaNode1_838 {
    constexpr float  xPx  = 1048.58f;
    constexpr float  yPx  = 819.74f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 39.9f;
}

namespace figmaNode1_839 {
    constexpr float  xPx  = 1051.42f;
    constexpr float  yPx  = 830.06f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 19.0f;
}

namespace figmaNode1_840 {
    constexpr float  xPx  = 1054.83f;
    constexpr float  yPx  = 819.74f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 39.9f;
}

namespace figmaNode1_841 {
    constexpr float  xPx  = 1058.23f;
    constexpr float  yPx  = 824.36f;
    constexpr float  widthPx  = 3.41f;
    constexpr float heightPx = 29.59f;
}

namespace figmaNode1_842 {
    constexpr float  xPx  = 1061.64f;
    constexpr float  yPx  = 819.74f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 37.73f;
}

namespace figmaNode1_843 {
    constexpr float  xPx  = 1065.05f;
    constexpr float  yPx  = 836.03f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 7.33f;
}

namespace figmaNode1_844 {
    constexpr float  xPx  = 1068.46f;
    constexpr float  yPx  = 824.36f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 29.59f;
}

namespace figmaNode1_845 {
    constexpr float  xPx  = 1071.86f;
    constexpr float  yPx  = 834.94f;
    constexpr float  widthPx  = 3.41f;
    constexpr float heightPx = 8.41f;
}

namespace figmaNode1_846 {
    constexpr float  xPx  = 1075.27f;
    constexpr float  yPx  = 824.36f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 29.59f;
}

namespace figmaNode1_847 {
    constexpr float  xPx  = 1078.68f;
    constexpr float  yPx  = 824.36f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 29.59f;
}

namespace figmaNode1_848 {
    constexpr float  xPx  = 1082.09f;
    constexpr float  yPx  = 827.61f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 21.44f;
}

namespace figmaNode1_849 {
    constexpr float  xPx  = 1084.93f;
    constexpr float  yPx  = 832.77f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 13.03f;
}

namespace figmaNode1_850 {
    constexpr float  xPx  = 1088.9f;
    constexpr float  yPx  = 824.36f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 29.59f;
}

namespace figmaNode1_851 {
    constexpr float  xPx  = 1092.31f;
    constexpr float  yPx  = 834.94f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 8.41f;
}

namespace figmaNode1_852 {
    constexpr float  xPx  = 1095.15f;
    constexpr float  yPx  = 830.06f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 16.56f;
}

namespace figmaNode1_853 {
    constexpr float  xPx  = 1098.56f;
    constexpr float  yPx  = 818.39f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 41.26f;
}

namespace figmaNode1_854 {
    constexpr float  xPx  = 1102.53f;
    constexpr float  yPx  = 833.59f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 10.86f;
}

namespace figmaNode1_855 {
    constexpr float  xPx  = 1105.94f;
    constexpr float  yPx  = 834.94f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 8.41f;
}

namespace figmaNode1_856 {
    constexpr float  xPx  = 1108.78f;
    constexpr float  yPx  = 819.74f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 39.9f;
}

namespace figmaNode1_857 {
    constexpr float  xPx  = 1112.19f;
    constexpr float  yPx  = 830.06f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 16.56f;
}

namespace figmaNode1_858 {
    constexpr float  xPx  = 1115.59f;
    constexpr float  yPx  = 824.36f;
    constexpr float  widthPx  = 3.41f;
    constexpr float heightPx = 29.59f;
}

namespace figmaNode1_859 {
    constexpr float  xPx  = 1119.0f;
    constexpr float  yPx  = 828.97f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 20.09f;
}

namespace figmaNode1_860 {
    constexpr float  xPx  = 1122.41f;
    constexpr float  yPx  = 836.03f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 7.33f;
}

namespace figmaNode1_861 {
    constexpr float  xPx  = 1125.81f;
    constexpr float  yPx  = 832.77f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 13.03f;
}

namespace figmaNode1_862 {
    constexpr float  xPx  = 1128.65f;
    constexpr float  yPx  = 836.03f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 7.33f;
}

namespace figmaNode1_863 {
    constexpr float  xPx  = 1132.63f;
    constexpr float  yPx  = 827.61f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 21.44f;
}

namespace figmaNode1_864 {
    constexpr float  xPx  = 1136.04f;
    constexpr float  yPx  = 824.36f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 29.59f;
}

namespace figmaNode1_865 {
    constexpr float  xPx  = 1139.44f;
    constexpr float  yPx  = 819.74f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 37.73f;
}

namespace figmaNode1_866 {
    constexpr float  xPx  = 1142.28f;
    constexpr float  yPx  = 821.91f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 34.47f;
}

namespace figmaNode1_867 {
    constexpr float  xPx  = 1146.26f;
    constexpr float  yPx  = 818.39f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 41.26f;
}

namespace figmaNode1_868 {
    constexpr float  xPx  = 1149.67f;
    constexpr float  yPx  = 834.94f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 8.41f;
}

namespace figmaNode1_869 {
    constexpr float  xPx  = 1152.51f;
    constexpr float  yPx  = 832.77f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 13.03f;
}

namespace figmaNode1_870 {
    constexpr float  xPx  = 1155.91f;
    constexpr float  yPx  = 832.77f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 13.03f;
}

namespace figmaNode1_871 {
    constexpr float  xPx  = 1159.89f;
    constexpr float  yPx  = 830.06f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 19.0f;
}

namespace figmaNode1_872 {
    constexpr float  xPx  = 1162.73f;
    constexpr float  yPx  = 815.94f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 45.06f;
}

namespace figmaNode1_873 {
    constexpr float  xPx  = 1166.14f;
    constexpr float  yPx  = 833.59f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 10.86f;
}

namespace figmaNode1_874 {
    constexpr float  xPx  = 1169.54f;
    constexpr float  yPx  = 830.06f;
    constexpr float  widthPx  = 3.41f;
    constexpr float heightPx = 19.0f;
}

namespace figmaNode1_875 {
    constexpr float  xPx  = 1174.09f;
    constexpr float  yPx  = 834.94f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 8.41f;
}

namespace figmaNode1_876 {
    constexpr float  xPx  = 1176.93f;
    constexpr float  yPx  = 824.36f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 27.41f;
}

namespace figmaNode1_877 {
    constexpr float  xPx  = 1180.33f;
    constexpr float  yPx  = 833.59f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 10.86f;
}

namespace figmaNode1_878 {
    constexpr float  xPx  = 1183.74f;
    constexpr float  yPx  = 824.36f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 29.59f;
}

namespace figmaNode1_879 {
    constexpr float  xPx  = 1186.58f;
    constexpr float  yPx  = 821.91f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 34.47f;
}

namespace figmaNode1_880 {
    constexpr float  xPx  = 1190.56f;
    constexpr float  yPx  = 833.59f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 10.86f;
}

namespace figmaNode1_881 {
    constexpr float  xPx  = 1193.96f;
    constexpr float  yPx  = 830.06f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 19.0f;
}

namespace figmaNode1_882 {
    constexpr float  xPx  = 1196.8f;
    constexpr float  yPx  = 830.06f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 16.56f;
}

namespace figmaNode1_883 {
    constexpr float  xPx  = 1200.21f;
    constexpr float  yPx  = 827.61f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 21.44f;
}

namespace figmaNode1_884 {
    constexpr float  xPx  = 1204.19f;
    constexpr float  yPx  = 830.06f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 16.56f;
}

namespace figmaNode1_885 {
    constexpr float  xPx  = 1207.59f;
    constexpr float  yPx  = 827.61f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 21.44f;
}

namespace figmaNode1_886 {
    constexpr float  xPx  = 1210.43f;
    constexpr float  yPx  = 819.74f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 37.73f;
}

namespace figmaNode1_887 {
    constexpr float  xPx  = 1213.84f;
    constexpr float  yPx  = 819.74f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 39.9f;
}

namespace figmaNode1_888 {
    constexpr float  xPx  = 1217.81f;
    constexpr float  yPx  = 821.91f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 34.47f;
}

namespace figmaNode1_889 {
    constexpr float  xPx  = 1220.65f;
    constexpr float  yPx  = 828.97f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 20.09f;
}

namespace figmaNode1_890 {
    constexpr float  xPx  = 1224.06f;
    constexpr float  yPx  = 824.36f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 27.41f;
}

namespace figmaNode1_891 {
    constexpr float  xPx  = 1227.47f;
    constexpr float  yPx  = 823.0f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 32.03f;
}

namespace figmaNode1_892 {
    constexpr float  xPx  = 1230.31f;
    constexpr float  yPx  = 818.39f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 41.26f;
}

namespace figmaNode1_893 {
    constexpr float  xPx  = 1234.28f;
    constexpr float  yPx  = 819.74f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 39.9f;
}

namespace figmaNode1_894 {
    constexpr float  xPx  = 1237.69f;
    constexpr float  yPx  = 828.97f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 20.09f;
}

namespace figmaNode1_895 {
    constexpr float  xPx  = 1241.1f;
    constexpr float  yPx  = 819.74f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 37.73f;
}

namespace figmaNode1_896 {
    constexpr float  xPx  = 1243.94f;
    constexpr float  yPx  = 828.97f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 20.09f;
}

namespace figmaNode1_897 {
    constexpr float  xPx  = 1247.91f;
    constexpr float  yPx  = 828.97f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 20.09f;
}

namespace figmaNode1_898 {
    constexpr float  xPx  = 1251.32f;
    constexpr float  yPx  = 823.0f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 32.03f;
}

namespace figmaNode1_899 {
    constexpr float  xPx  = 1254.16f;
    constexpr float  yPx  = 833.59f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 10.86f;
}

namespace figmaNode1_250 {
    constexpr float  xPx  = 969.0f;
    constexpr float  yPx  = 806.0f;
    constexpr float  widthPx  = 4.0f;
    constexpr float heightPx = 48.0f;
}

namespace figmaNode1_222 {
    constexpr float  xPx  = 17.0f;
    constexpr float  yPx  = 675.0f;
    constexpr float  widthPx  = 622.0f;
    constexpr float heightPx = 205.0f;
}

namespace figmaNode1_184 {
    constexpr float  xPx  = 17.0f;
    constexpr float  yPx  = 675.0f;
    constexpr float  widthPx  = 622.0f;
    constexpr float heightPx = 205.0f;
}

namespace figmaNode1_185 {
    constexpr float  xPx  = 19.0f;
    constexpr float  yPx  = 678.0f;
    constexpr float  widthPx  = 618.0f;
    constexpr float heightPx = 3.0f;
}

namespace figmaNode1_186 {
    constexpr float  xPx  = 19.0f;
    constexpr float  yPx  = 681.0f;
    constexpr float  widthPx  = 93.0f;
    constexpr float heightPx = 46.0f;
}

namespace figmaNode1_188 {
    constexpr float  xPx  = 60.0f;
    constexpr float  yPx  = 692.0f;
    constexpr float  widthPx  = 15.0f;
    constexpr float heightPx = 39.0f;
}

namespace figmaNode1_187 {
    constexpr float  xPx  = 47.0f;
    constexpr float  yPx  = 681.0f;
    constexpr float  widthPx  = 41.0f;
    constexpr float heightPx = 18.0f;
}

namespace figmaNode1_189 {
    constexpr float  xPx  = 112.0f;
    constexpr float  yPx  = 681.0f;
    constexpr float  widthPx  = 525.0f;
    constexpr float heightPx = 46.0f;
}

namespace figmaNode1_191 {
    constexpr float  xPx  = 40.0f;
    constexpr float  yPx  = 740.0f;
    constexpr float  widthPx  = 50.0f;
    constexpr float heightPx = 18.0f;
}

namespace figmaNode1_192 {
    constexpr float  xPx  = 50.0f;
    constexpr float  yPx  = 753.0f;
    constexpr float  widthPx  = 41.0f;
    constexpr float heightPx = 19.0f;
}

namespace figmaNode1_190 {
    constexpr float  xPx  = 152.0f;
    constexpr float  yPx  = 688.0f;
    constexpr float  widthPx  = 353.0f;
    constexpr float heightPx = 29.0f;
}

namespace figmaNode1_196 {
    constexpr float  xPx  = 114.0f;
    constexpr float  yPx  = 740.0f;
    constexpr float  widthPx  = 83.0f;
    constexpr float heightPx = 25.0f;
}

namespace figmaNode1_197 {
    constexpr float  xPx  = 114.0f;
    constexpr float  yPx  = 774.0f;
    constexpr float  widthPx  = 83.0f;
    constexpr float heightPx = 25.0f;
}

namespace figmaNode1_199 {
    constexpr float  xPx  = 121.0f;
    constexpr float  yPx  = 778.0f;
    constexpr float  widthPx  = 67.0f;
    constexpr float heightPx = 16.0f;
}

namespace figmaNode1_200 {
    constexpr float  xPx  = 118.0f;
    constexpr float  yPx  = 744.0f;
    constexpr float  widthPx  = 75.0f;
    constexpr float heightPx = 16.0f;
}

namespace figmaNode1_202 {
    constexpr float  xPx  = 218.0f;
    constexpr float  yPx  = 739.0f;
    constexpr float  widthPx  = 93.0f;
    constexpr float heightPx = 16.0f;
}

namespace figmaNode1_211 {
    constexpr float  xPx  = 210.0f;
    constexpr float  yPx  = 745.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 5.0f;
}

namespace figmaNode1_203 {
    constexpr float  xPx  = 211.0f;
    constexpr float  yPx  = 751.0f;
    constexpr float  widthPx  = 171.0f;
    constexpr float heightPx = 58.0f;
}

namespace figmaNode1_206 {
    constexpr float  xPx  = 527.0f;
    constexpr float  yPx  = 737.0f;
    constexpr float  widthPx  = 100.0f;
    constexpr float heightPx = 60.0f;
}

namespace figmaNode1_207 {
    constexpr float  xPx  = 538.0f;
    constexpr float  yPx  = 753.0f;
    constexpr float  widthPx  = 83.0f;
    constexpr float heightPx = 44.0f;
}

namespace figmaNode1_210 {
    constexpr float  xPx  = 533.0f;
    constexpr float  yPx  = 739.0f;
    constexpr float  widthPx  = 29.0f;
    constexpr float heightPx = 16.0f;
}

namespace figmaNode1_208 {
    constexpr float  xPx  = 566.0f;
    constexpr float  yPx  = 739.0f;
    constexpr float  widthPx  = 59.0f;
    constexpr float heightPx = 16.0f;
}

namespace figmaNode1_209 {
    constexpr float  xPx  = 569.0f;
    constexpr float  yPx  = 738.0f;
    constexpr float  widthPx  = 54.0f;
    constexpr float heightPx = 16.0f;
}

namespace figmaNode1_212 {
    constexpr float  xPx  = 114.0f;
    constexpr float  yPx  = 851.0f;
    constexpr float  widthPx  = 90.0f;
    constexpr float heightPx = 4.0f;
}

namespace figmaNode1_213 {
    constexpr float  xPx  = 208.0f;
    constexpr float  yPx  = 851.0f;
    constexpr float  widthPx  = 417.0f;
    constexpr float heightPx = 4.0f;
}

namespace figmaNode1_205 {
    constexpr float  xPx  = 435.0f;
    constexpr float  yPx  = 766.0f;
    constexpr float  widthPx  = 84.0f;
    constexpr float heightPx = 39.0f;
}

namespace figmaNode1_204 {
    constexpr float  xPx  = 403.0f;
    constexpr float  yPx  = 739.0f;
    constexpr float  widthPx  = 46.0f;
    constexpr float heightPx = 16.0f;
}

namespace figmaNode1_195 {
    constexpr float  xPx  = 47.0f;
    constexpr float  yPx  = 842.0f;
    constexpr float  widthPx  = 36.0f;
    constexpr float heightPx = 29.0f;
}

namespace figmaNode1_193 {
    constexpr float  xPx  = 28.0f;
    constexpr float  yPx  = 796.0f;
    constexpr float  widthPx  = 74.0f;
    constexpr float heightPx = 17.0f;
}

namespace figmaNode1_194 {
    constexpr float  xPx  = 36.0f;
    constexpr float  yPx  = 825.0f;
    constexpr float  widthPx  = 61.0f;
    constexpr float heightPx = 15.0f;
}

namespace figmaNode1_257 {
    constexpr float  xPx  = 469.0f;
    constexpr float  yPx  = 740.0f;
    constexpr float  widthPx  = 49.0f;
    constexpr float heightPx = 23.0f;
}

namespace figmaNode1_258 {
    constexpr float  xPx  = 480.0f;
    constexpr float  yPx  = 743.0f;
    constexpr float  widthPx  = 22.0f;
    constexpr float heightPx = 18.0f;
}

namespace figmaNode1_580 {
    constexpr float  xPx  = 117.0f;
    constexpr float  yPx  = 819.0f;
    constexpr float  widthPx  = 506.0f;
    constexpr float heightPx = 46.0f;
}

namespace figmaNode1_581 {
    constexpr float  xPx  = 117.0f;
    constexpr float  yPx  = 831.19f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 20.51f;
}

namespace figmaNode1_582 {
    constexpr float  xPx  = 120.41f;
    constexpr float  yPx  = 831.19f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 20.51f;
}

namespace figmaNode1_583 {
    constexpr float  xPx  = 123.25f;
    constexpr float  yPx  = 820.39f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 42.12f;
}

namespace figmaNode1_584 {
    constexpr float  xPx  = 127.22f;
    constexpr float  yPx  = 837.01f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 7.48f;
}

namespace figmaNode1_585 {
    constexpr float  xPx  = 130.63f;
    constexpr float  yPx  = 826.2f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 30.2f;
}

namespace figmaNode1_586 {
    constexpr float  xPx  = 133.47f;
    constexpr float  yPx  = 834.52f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 13.3f;
}

namespace figmaNode1_587 {
    constexpr float  xPx  = 136.88f;
    constexpr float  yPx  = 831.19f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 20.51f;
}

namespace figmaNode1_588 {
    constexpr float  xPx  = 140.85f;
    constexpr float  yPx  = 835.9f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 11.08f;
}

namespace figmaNode1_589 {
    constexpr float  xPx  = 144.26f;
    constexpr float  yPx  = 831.19f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 21.89f;
}

namespace figmaNode1_590 {
    constexpr float  xPx  = 147.1f;
    constexpr float  yPx  = 826.2f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 30.2f;
}

namespace figmaNode1_591 {
    constexpr float  xPx  = 150.51f;
    constexpr float  yPx  = 831.19f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 21.89f;
}

namespace figmaNode1_592 {
    constexpr float  xPx  = 154.48f;
    constexpr float  yPx  = 820.39f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 40.73f;
}

namespace figmaNode1_593 {
    constexpr float  xPx  = 157.32f;
    constexpr float  yPx  = 826.2f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 30.2f;
}

namespace figmaNode1_594 {
    constexpr float  xPx  = 160.73f;
    constexpr float  yPx  = 826.2f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 30.2f;
}

namespace figmaNode1_595 {
    constexpr float  xPx  = 164.14f;
    constexpr float  yPx  = 837.01f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 7.48f;
}

namespace figmaNode1_596 {
    constexpr float  xPx  = 166.98f;
    constexpr float  yPx  = 831.19f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 19.4f;
}

namespace figmaNode1_597 {
    constexpr float  xPx  = 170.95f;
    constexpr float  yPx  = 820.39f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 40.73f;
}

namespace figmaNode1_598 {
    constexpr float  xPx  = 174.36f;
    constexpr float  yPx  = 837.01f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 8.59f;
}

namespace figmaNode1_599 {
    constexpr float  xPx  = 177.77f;
    constexpr float  yPx  = 820.39f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 40.73f;
}

namespace figmaNode1_600 {
    constexpr float  xPx  = 180.6f;
    constexpr float  yPx  = 828.42f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 27.99f;
}

namespace figmaNode1_601 {
    constexpr float  xPx  = 184.58f;
    constexpr float  yPx  = 820.39f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 42.12f;
}

namespace figmaNode1_602 {
    constexpr float  xPx  = 187.99f;
    constexpr float  yPx  = 820.39f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 42.12f;
}

namespace figmaNode1_603 {
    constexpr float  xPx  = 190.83f;
    constexpr float  yPx  = 820.39f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 42.12f;
}

namespace figmaNode1_604 {
    constexpr float  xPx  = 194.23f;
    constexpr float  yPx  = 825.1f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 32.7f;
}

namespace figmaNode1_605 {
    constexpr float  xPx  = 198.21f;
    constexpr float  yPx  = 819.0f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 46.0f;
}

namespace figmaNode1_606 {
    constexpr float  xPx  = 201.05f;
    constexpr float  yPx  = 837.01f;
    constexpr float  widthPx  = 3.41f;
    constexpr float heightPx = 8.59f;
}

namespace figmaNode1_607 {
    constexpr float  xPx  = 205.02f;
    constexpr float  yPx  = 837.01f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 8.59f;
}

namespace figmaNode1_608 {
    constexpr float  xPx  = 208.43f;
    constexpr float  yPx  = 833.69f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 16.9f;
}

namespace figmaNode1_609 {
    constexpr float  xPx  = 212.41f;
    constexpr float  yPx  = 834.52f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 13.3f;
}

namespace figmaNode1_610 {
    constexpr float  xPx  = 215.25f;
    constexpr float  yPx  = 831.19f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 21.89f;
}

namespace figmaNode1_611 {
    constexpr float  xPx  = 218.65f;
    constexpr float  yPx  = 833.69f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 16.9f;
}

namespace figmaNode1_612 {
    constexpr float  xPx  = 222.06f;
    constexpr float  yPx  = 829.81f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 24.11f;
}

namespace figmaNode1_613 {
    constexpr float  xPx  = 224.9f;
    constexpr float  yPx  = 831.19f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 20.51f;
}

namespace figmaNode1_614 {
    constexpr float  xPx  = 228.88f;
    constexpr float  yPx  = 834.52f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 13.3f;
}

namespace figmaNode1_615 {
    constexpr float  xPx  = 232.28f;
    constexpr float  yPx  = 834.52f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 13.3f;
}

namespace figmaNode1_616 {
    constexpr float  xPx  = 235.69f;
    constexpr float  yPx  = 829.81f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 24.11f;
}

namespace figmaNode1_617 {
    constexpr float  xPx  = 238.53f;
    constexpr float  yPx  = 833.69f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 16.9f;
}

namespace figmaNode1_618 {
    constexpr float  xPx  = 242.51f;
    constexpr float  yPx  = 828.42f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 27.99f;
}

namespace figmaNode1_619 {
    constexpr float  xPx  = 245.91f;
    constexpr float  yPx  = 831.19f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 20.51f;
}

namespace figmaNode1_620 {
    constexpr float  xPx  = 248.75f;
    constexpr float  yPx  = 829.81f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 24.11f;
}

namespace figmaNode1_621 {
    constexpr float  xPx  = 252.16f;
    constexpr float  yPx  = 834.52f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 13.3f;
}

namespace figmaNode1_622 {
    constexpr float  xPx  = 256.14f;
    constexpr float  yPx  = 835.9f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 11.08f;
}

namespace figmaNode1_623 {
    constexpr float  xPx  = 258.98f;
    constexpr float  yPx  = 820.39f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 40.73f;
}

namespace figmaNode1_624 {
    constexpr float  xPx  = 262.38f;
    constexpr float  yPx  = 826.2f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 30.2f;
}

namespace figmaNode1_625 {
    constexpr float  xPx  = 265.79f;
    constexpr float  yPx  = 826.2f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 30.2f;
}

namespace figmaNode1_626 {
    constexpr float  xPx  = 269.77f;
    constexpr float  yPx  = 837.01f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 8.59f;
}

namespace figmaNode1_627 {
    constexpr float  xPx  = 272.6f;
    constexpr float  yPx  = 835.9f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 11.08f;
}

namespace figmaNode1_628 {
    constexpr float  xPx  = 276.01f;
    constexpr float  yPx  = 822.6f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 38.52f;
}

namespace figmaNode1_629 {
    constexpr float  xPx  = 279.42f;
    constexpr float  yPx  = 826.2f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 30.2f;
}

namespace figmaNode1_630 {
    constexpr float  xPx  = 282.26f;
    constexpr float  yPx  = 819.0f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 46.0f;
}

namespace figmaNode1_631 {
    constexpr float  xPx  = 286.23f;
    constexpr float  yPx  = 820.39f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 40.73f;
}

namespace figmaNode1_632 {
    constexpr float  xPx  = 289.64f;
    constexpr float  yPx  = 828.42f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 27.99f;
}

namespace figmaNode1_633 {
    constexpr float  xPx  = 292.48f;
    constexpr float  yPx  = 829.81f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 24.11f;
}

namespace figmaNode1_634 {
    constexpr float  xPx  = 295.89f;
    constexpr float  yPx  = 833.69f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 16.9f;
}

namespace figmaNode1_635 {
    constexpr float  xPx  = 299.86f;
    constexpr float  yPx  = 819.0f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 46.0f;
}

namespace figmaNode1_636 {
    constexpr float  xPx  = 303.27f;
    constexpr float  yPx  = 826.2f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 30.2f;
}

namespace figmaNode1_637 {
    constexpr float  xPx  = 306.11f;
    constexpr float  yPx  = 819.0f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 44.89f;
}

namespace figmaNode1_638 {
    constexpr float  xPx  = 309.52f;
    constexpr float  yPx  = 835.9f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 11.08f;
}

namespace figmaNode1_639 {
    constexpr float  xPx  = 313.49f;
    constexpr float  yPx  = 831.19f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 20.51f;
}

namespace figmaNode1_640 {
    constexpr float  xPx  = 316.33f;
    constexpr float  yPx  = 820.39f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 42.12f;
}

namespace figmaNode1_641 {
    constexpr float  xPx  = 319.74f;
    constexpr float  yPx  = 831.19f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 21.89f;
}

namespace figmaNode1_642 {
    constexpr float  xPx  = 323.15f;
    constexpr float  yPx  = 819.0f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 44.89f;
}

namespace figmaNode1_643 {
    constexpr float  xPx  = 325.99f;
    constexpr float  yPx  = 819.0f;
    constexpr float  widthPx  = 3.41f;
    constexpr float heightPx = 44.89f;
}

namespace figmaNode1_644 {
    constexpr float  xPx  = 329.96f;
    constexpr float  yPx  = 826.2f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 30.2f;
}

namespace figmaNode1_645 {
    constexpr float  xPx  = 333.37f;
    constexpr float  yPx  = 823.71f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 35.19f;
}

namespace figmaNode1_646 {
    constexpr float  xPx  = 336.78f;
    constexpr float  yPx  = 828.42f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 27.99f;
}

namespace figmaNode1_647 {
    constexpr float  xPx  = 339.62f;
    constexpr float  yPx  = 828.42f;
    constexpr float  widthPx  = 3.41f;
    constexpr float heightPx = 27.99f;
}

namespace figmaNode1_648 {
    constexpr float  xPx  = 343.59f;
    constexpr float  yPx  = 831.19f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 21.89f;
}

namespace figmaNode1_649 {
    constexpr float  xPx  = 347.0f;
    constexpr float  yPx  = 835.9f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 11.08f;
}

namespace figmaNode1_650 {
    constexpr float  xPx  = 349.84f;
    constexpr float  yPx  = 831.19f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 19.4f;
}

namespace figmaNode1_651 {
    constexpr float  xPx  = 353.25f;
    constexpr float  yPx  = 831.19f;
    constexpr float  widthPx  = 3.41f;
    constexpr float heightPx = 21.89f;
}

namespace figmaNode1_652 {
    constexpr float  xPx  = 357.22f;
    constexpr float  yPx  = 819.0f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 44.89f;
}

namespace figmaNode1_653 {
    constexpr float  xPx  = 360.06f;
    constexpr float  yPx  = 820.39f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 40.73f;
}

namespace figmaNode1_654 {
    constexpr float  xPx  = 363.47f;
    constexpr float  yPx  = 828.42f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 27.99f;
}

namespace figmaNode1_655 {
    constexpr float  xPx  = 366.88f;
    constexpr float  yPx  = 831.19f;
    constexpr float  widthPx  = 3.41f;
    constexpr float heightPx = 20.51f;
}

namespace figmaNode1_656 {
    constexpr float  xPx  = 370.85f;
    constexpr float  yPx  = 826.2f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 30.2f;
}

namespace figmaNode1_657 {
    constexpr float  xPx  = 373.69f;
    constexpr float  yPx  = 826.2f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 30.2f;
}

namespace figmaNode1_658 {
    constexpr float  xPx  = 377.1f;
    constexpr float  yPx  = 820.39f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 40.73f;
}

namespace figmaNode1_659 {
    constexpr float  xPx  = 380.51f;
    constexpr float  yPx  = 826.2f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 30.2f;
}

namespace figmaNode1_660 {
    constexpr float  xPx  = 383.35f;
    constexpr float  yPx  = 833.69f;
    constexpr float  widthPx  = 3.41f;
    constexpr float heightPx = 16.9f;
}

namespace figmaNode1_661 {
    constexpr float  xPx  = 387.32f;
    constexpr float  yPx  = 837.01f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 7.48f;
}

namespace figmaNode1_662 {
    constexpr float  xPx  = 390.73f;
    constexpr float  yPx  = 828.42f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 27.99f;
}

namespace figmaNode1_663 {
    constexpr float  xPx  = 393.57f;
    constexpr float  yPx  = 819.0f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 44.89f;
}

namespace figmaNode1_664 {
    constexpr float  xPx  = 396.98f;
    constexpr float  yPx  = 825.1f;
    constexpr float  widthPx  = 3.41f;
    constexpr float heightPx = 32.7f;
}

namespace figmaNode1_665 {
    constexpr float  xPx  = 400.95f;
    constexpr float  yPx  = 826.2f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 30.2f;
}

namespace figmaNode1_666 {
    constexpr float  xPx  = 404.36f;
    constexpr float  yPx  = 820.39f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 42.12f;
}

namespace figmaNode1_667 {
    constexpr float  xPx  = 407.2f;
    constexpr float  yPx  = 837.01f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 8.59f;
}

namespace figmaNode1_668 {
    constexpr float  xPx  = 410.6f;
    constexpr float  yPx  = 820.39f;
    constexpr float  widthPx  = 3.41f;
    constexpr float heightPx = 42.12f;
}

namespace figmaNode1_669 {
    constexpr float  xPx  = 414.58f;
    constexpr float  yPx  = 820.39f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 40.73f;
}

namespace figmaNode1_670 {
    constexpr float  xPx  = 417.42f;
    constexpr float  yPx  = 831.19f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 19.4f;
}

namespace figmaNode1_671 {
    constexpr float  xPx  = 420.83f;
    constexpr float  yPx  = 820.39f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 40.73f;
}

namespace figmaNode1_672 {
    constexpr float  xPx  = 424.23f;
    constexpr float  yPx  = 826.2f;
    constexpr float  widthPx  = 3.41f;
    constexpr float heightPx = 30.2f;
}

namespace figmaNode1_673 {
    constexpr float  xPx  = 427.64f;
    constexpr float  yPx  = 822.6f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 38.52f;
}

namespace figmaNode1_674 {
    constexpr float  xPx  = 431.05f;
    constexpr float  yPx  = 837.01f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 7.48f;
}

namespace figmaNode1_675 {
    constexpr float  xPx  = 434.46f;
    constexpr float  yPx  = 826.2f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 30.2f;
}

namespace figmaNode1_676 {
    constexpr float  xPx  = 437.86f;
    constexpr float  yPx  = 837.01f;
    constexpr float  widthPx  = 3.41f;
    constexpr float heightPx = 8.59f;
}

namespace figmaNode1_677 {
    constexpr float  xPx  = 441.27f;
    constexpr float  yPx  = 826.2f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 30.2f;
}

namespace figmaNode1_678 {
    constexpr float  xPx  = 444.68f;
    constexpr float  yPx  = 826.2f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 30.2f;
}

namespace figmaNode1_679 {
    constexpr float  xPx  = 448.09f;
    constexpr float  yPx  = 831.19f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 21.89f;
}

namespace figmaNode1_680 {
    constexpr float  xPx  = 450.93f;
    constexpr float  yPx  = 834.52f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 13.3f;
}

namespace figmaNode1_681 {
    constexpr float  xPx  = 454.9f;
    constexpr float  yPx  = 826.2f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 30.2f;
}

namespace figmaNode1_682 {
    constexpr float  xPx  = 458.31f;
    constexpr float  yPx  = 837.01f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 8.59f;
}

namespace figmaNode1_683 {
    constexpr float  xPx  = 461.15f;
    constexpr float  yPx  = 833.69f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 16.9f;
}

namespace figmaNode1_684 {
    constexpr float  xPx  = 464.56f;
    constexpr float  yPx  = 820.39f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 42.12f;
}

namespace figmaNode1_685 {
    constexpr float  xPx  = 468.53f;
    constexpr float  yPx  = 835.9f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 11.08f;
}

namespace figmaNode1_686 {
    constexpr float  xPx  = 471.94f;
    constexpr float  yPx  = 837.01f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 8.59f;
}

namespace figmaNode1_687 {
    constexpr float  xPx  = 474.78f;
    constexpr float  yPx  = 820.39f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 40.73f;
}

namespace figmaNode1_688 {
    constexpr float  xPx  = 478.19f;
    constexpr float  yPx  = 833.69f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 16.9f;
}

namespace figmaNode1_689 {
    constexpr float  xPx  = 481.59f;
    constexpr float  yPx  = 826.2f;
    constexpr float  widthPx  = 3.41f;
    constexpr float heightPx = 30.2f;
}

namespace figmaNode1_690 {
    constexpr float  xPx  = 485.0f;
    constexpr float  yPx  = 831.19f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 20.51f;
}

namespace figmaNode1_691 {
    constexpr float  xPx  = 488.41f;
    constexpr float  yPx  = 837.01f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 7.48f;
}

namespace figmaNode1_692 {
    constexpr float  xPx  = 491.81f;
    constexpr float  yPx  = 834.52f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 13.3f;
}

namespace figmaNode1_693 {
    constexpr float  xPx  = 494.65f;
    constexpr float  yPx  = 837.01f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 7.48f;
}

namespace figmaNode1_694 {
    constexpr float  xPx  = 498.63f;
    constexpr float  yPx  = 831.19f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 21.89f;
}

namespace figmaNode1_695 {
    constexpr float  xPx  = 502.04f;
    constexpr float  yPx  = 826.2f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 30.2f;
}

namespace figmaNode1_696 {
    constexpr float  xPx  = 505.44f;
    constexpr float  yPx  = 822.6f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 38.52f;
}

namespace figmaNode1_697 {
    constexpr float  xPx  = 508.28f;
    constexpr float  yPx  = 823.71f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 35.19f;
}

namespace figmaNode1_698 {
    constexpr float  xPx  = 512.26f;
    constexpr float  yPx  = 820.39f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 42.12f;
}

namespace figmaNode1_699 {
    constexpr float  xPx  = 515.67f;
    constexpr float  yPx  = 837.01f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 8.59f;
}

namespace figmaNode1_700 {
    constexpr float  xPx  = 518.51f;
    constexpr float  yPx  = 834.52f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 13.3f;
}

namespace figmaNode1_701 {
    constexpr float  xPx  = 521.91f;
    constexpr float  yPx  = 834.52f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 13.3f;
}

namespace figmaNode1_702 {
    constexpr float  xPx  = 525.89f;
    constexpr float  yPx  = 831.19f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 19.4f;
}

namespace figmaNode1_703 {
    constexpr float  xPx  = 528.73f;
    constexpr float  yPx  = 819.0f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 46.0f;
}

namespace figmaNode1_704 {
    constexpr float  xPx  = 532.14f;
    constexpr float  yPx  = 835.9f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 11.08f;
}

namespace figmaNode1_705 {
    constexpr float  xPx  = 535.54f;
    constexpr float  yPx  = 831.19f;
    constexpr float  widthPx  = 3.41f;
    constexpr float heightPx = 19.4f;
}

namespace figmaNode1_706 {
    constexpr float  xPx  = 540.09f;
    constexpr float  yPx  = 837.01f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 8.59f;
}

namespace figmaNode1_707 {
    constexpr float  xPx  = 542.93f;
    constexpr float  yPx  = 828.42f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 27.99f;
}

namespace figmaNode1_708 {
    constexpr float  xPx  = 546.33f;
    constexpr float  yPx  = 835.9f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 11.08f;
}

namespace figmaNode1_709 {
    constexpr float  xPx  = 549.74f;
    constexpr float  yPx  = 826.2f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 30.2f;
}

namespace figmaNode1_710 {
    constexpr float  xPx  = 552.58f;
    constexpr float  yPx  = 823.71f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 35.19f;
}

namespace figmaNode1_711 {
    constexpr float  xPx  = 556.56f;
    constexpr float  yPx  = 835.9f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 11.08f;
}

namespace figmaNode1_712 {
    constexpr float  xPx  = 559.96f;
    constexpr float  yPx  = 831.19f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 19.4f;
}

namespace figmaNode1_713 {
    constexpr float  xPx  = 562.8f;
    constexpr float  yPx  = 833.69f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 16.9f;
}

namespace figmaNode1_714 {
    constexpr float  xPx  = 566.21f;
    constexpr float  yPx  = 831.19f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 21.89f;
}

namespace figmaNode1_715 {
    constexpr float  xPx  = 570.19f;
    constexpr float  yPx  = 833.69f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 16.9f;
}

namespace figmaNode1_716 {
    constexpr float  xPx  = 573.59f;
    constexpr float  yPx  = 831.19f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 21.89f;
}

namespace figmaNode1_717 {
    constexpr float  xPx  = 576.43f;
    constexpr float  yPx  = 822.6f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 38.52f;
}

namespace figmaNode1_718 {
    constexpr float  xPx  = 579.84f;
    constexpr float  yPx  = 820.39f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 40.73f;
}

namespace figmaNode1_719 {
    constexpr float  xPx  = 583.81f;
    constexpr float  yPx  = 823.71f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 35.19f;
}

namespace figmaNode1_720 {
    constexpr float  xPx  = 586.65f;
    constexpr float  yPx  = 831.19f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 20.51f;
}

namespace figmaNode1_721 {
    constexpr float  xPx  = 590.06f;
    constexpr float  yPx  = 828.42f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 27.99f;
}

namespace figmaNode1_722 {
    constexpr float  xPx  = 593.47f;
    constexpr float  yPx  = 825.1f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 32.7f;
}

namespace figmaNode1_723 {
    constexpr float  xPx  = 596.31f;
    constexpr float  yPx  = 820.39f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 42.12f;
}

namespace figmaNode1_724 {
    constexpr float  xPx  = 600.28f;
    constexpr float  yPx  = 820.39f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 40.73f;
}

namespace figmaNode1_725 {
    constexpr float  xPx  = 603.69f;
    constexpr float  yPx  = 831.19f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 20.51f;
}

namespace figmaNode1_726 {
    constexpr float  xPx  = 607.1f;
    constexpr float  yPx  = 822.6f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 38.52f;
}

namespace figmaNode1_727 {
    constexpr float  xPx  = 609.94f;
    constexpr float  yPx  = 831.19f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 20.51f;
}

namespace figmaNode1_728 {
    constexpr float  xPx  = 613.91f;
    constexpr float  yPx  = 831.19f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 20.51f;
}

namespace figmaNode1_729 {
    constexpr float  xPx  = 617.32f;
    constexpr float  yPx  = 825.1f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 32.7f;
}

namespace figmaNode1_730 {
    constexpr float  xPx  = 620.16f;
    constexpr float  yPx  = 835.9f;
    constexpr float  widthPx  = 2.84f;
    constexpr float heightPx = 11.08f;
}

namespace figmaNode1_215 {
    constexpr float  xPx  = 204.0f;
    constexpr float  yPx  = 810.0f;
    constexpr float  widthPx  = 4.0f;
    constexpr float heightPx = 48.0f;
}

namespace figmaNode1_225 {
    constexpr float  xPx  = 1084.0f;
    constexpr float  yPx  = 118.92f;
    constexpr float  widthPx  = 184.0f;
    constexpr float heightPx = 24.08f;
}

namespace figmaNode1_27 {
    constexpr float  xPx  = 1105.0f;
    constexpr float  yPx  = 121.0f;
    constexpr float  widthPx  = 70.0f;
    constexpr float heightPx = 19.0f;
}

namespace figmaNode1_25 {
    constexpr float  xPx  = 1220.0f;
    constexpr float  yPx  = 119.0f;
    constexpr float  widthPx  = 48.0f;
    constexpr float heightPx = 24.0f;
}

namespace figmaNode1_26 {
    constexpr float  xPx  = 1190.01f;
    constexpr float  yPx  = 118.92f;
    constexpr float  widthPx  = 25.44f;
    constexpr float heightPx = 22.17f;
}

namespace figmaNode1_28 {
    constexpr float  xPx  = 1084.0f;
    constexpr float  yPx  = 125.0f;
    constexpr float  widthPx  = 13.0f;
    constexpr float heightPx = 13.0f;
}

namespace figmaNode1_224 {
    constexpr float  xPx  = 14.0f;
    constexpr float  yPx  = 115.0f;
    constexpr float  widthPx  = 633.0f;
    constexpr float heightPx = 31.0f;
}

namespace figmaNode1_6 {
    constexpr float  xPx  = 14.0f;
    constexpr float  yPx  = 115.0f;
    constexpr float  widthPx  = 633.0f;
    constexpr float heightPx = 31.0f;
}

namespace figmaNode1_17 {
    constexpr float  xPx  = 25.0f;
    constexpr float  yPx  = 120.0f;
    constexpr float  widthPx  = 20.0f;
    constexpr float heightPx = 20.0f;
}

namespace figmaNode1_18 {
    constexpr float  xPx  = 26.33f;
    constexpr float  yPx  = 120.0f;
    constexpr float  widthPx  = 17.33f;
    constexpr float heightPx = 20.0f;
}

namespace figmaNode1_19 {
    constexpr float  xPx  = 26.33f;
    constexpr float  yPx  = 120.0f;
    constexpr float  widthPx  = 17.33f;
    constexpr float heightPx = 20.0f;
}

namespace figmaNode1_20 {
    constexpr float  xPx  = 26.33f;
    constexpr float  yPx  = 120.0f;
    constexpr float  widthPx  = 17.33f;
    constexpr float heightPx = 20.0f;
}

namespace figmaNode1_21 {
    constexpr float  xPx  = 34.33f;
    constexpr float  yPx  = 126.67f;
    constexpr float  widthPx  = 5.33f;
    constexpr float heightPx = 5.33f;
}

namespace figmaNode1_22 {
    constexpr float  xPx  = 34.33f;
    constexpr float  yPx  = 126.67f;
    constexpr float  widthPx  = 5.33f;
    constexpr float heightPx = 5.33f;
}

namespace figmaNode1_23 {
    constexpr float  xPx  = 34.33f;
    constexpr float  yPx  = 126.67f;
    constexpr float  widthPx  = 5.33f;
    constexpr float heightPx = 5.33f;
}

namespace figmaNode1_14 {
    constexpr float  xPx  = 203.0f;
    constexpr float  yPx  = 128.0f;
    constexpr float  widthPx  = 432.0f;
    constexpr float heightPx = 4.0f;
}

namespace figmaNode1_15 {
    constexpr float  xPx  = 373.0f;
    constexpr float  yPx  = 128.0f;
    constexpr float  widthPx  = 262.0f;
    constexpr float heightPx = 4.0f;
}

namespace figmaNode1_12 {
    constexpr float  xPx  = 123.0f;
    constexpr float  yPx  = 122.0f;
    constexpr float  widthPx  = 68.0f;
    constexpr float heightPx = 18.0f;
}

namespace figmaNode1_11 {
    constexpr float  xPx  = 51.0f;
    constexpr float  yPx  = 122.0f;
    constexpr float  widthPx  = 68.0f;
    constexpr float heightPx = 18.0f;
}

namespace figmaNode1_216 {
    constexpr float  xPx  = 17.0f;
    constexpr float  yPx  = 377.0f;
    constexpr float  widthPx  = 169.0f;
    constexpr float heightPx = 198.0f;
}

namespace figmaNode1_71 {
    constexpr float  xPx  = 58.0f;
    constexpr float  yPx  = 540.0f;
    constexpr float  widthPx  = 61.0f;
    constexpr float heightPx = 29.0f;
}

namespace figmaNode1_67 {
    constexpr float  xPx  = 36.0f;
    constexpr float  yPx  = 546.0f;
    constexpr float  widthPx  = 19.0f;
    constexpr float heightPx = 13.72f;
}

namespace figmaNode1_77 {
    constexpr float  xPx  = 17.0f;
    constexpr float  yPx  = 531.0f;
    constexpr float  widthPx  = 169.0f;
    constexpr float heightPx = 4.0f;
}

namespace figmaNode1_72 {
    constexpr float  xPx  = 89.0f;
    constexpr float  yPx  = 506.0f;
    constexpr float  widthPx  = 32.0f;
    constexpr float heightPx = 18.0f;
}

namespace figmaNode1_70 {
    constexpr float  xPx  = 37.0f;
    constexpr float  yPx  = 498.0f;
    constexpr float  widthPx  = 52.0f;
    constexpr float heightPx = 29.0f;
}

namespace figmaNode1_75 {
    constexpr float  xPx  = 17.0f;
    constexpr float  yPx  = 487.0f;
    constexpr float  widthPx  = 169.0f;
    constexpr float heightPx = 4.0f;
}

namespace figmaNode1_55 {
    constexpr float  xPx  = 65.0f;
    constexpr float  yPx  = 453.0f;
    constexpr float  widthPx  = 32.0f;
    constexpr float heightPx = 29.0f;
}

namespace figmaNode1_51 {
    constexpr float  xPx  = 34.0f;
    constexpr float  yPx  = 456.0f;
    constexpr float  widthPx  = 25.68f;
    constexpr float heightPx = 25.68f;
}

namespace figmaNode1_74 {
    constexpr float  xPx  = 17.0f;
    constexpr float  yPx  = 444.0f;
    constexpr float  widthPx  = 169.0f;
    constexpr float heightPx = 4.0f;
}

namespace figmaNode1_218 {
    constexpr float  xPx  = 61.0f;
    constexpr float  yPx  = 414.0f;
    constexpr float  widthPx  = 56.0f;
    constexpr float heightPx = 24.0f;
}

namespace figmaNode1_53 {
    constexpr float  xPx  = 37.0f;
    constexpr float  yPx  = 413.0f;
    constexpr float  widthPx  = 14.05f;
    constexpr float heightPx = 22.89f;
}

namespace figmaNode1_73 {
    constexpr float  xPx  = 17.0f;
    constexpr float  yPx  = 405.0f;
    constexpr float  widthPx  = 169.0f;
    constexpr float heightPx = 3.0f;
}

namespace figmaNode1_44 {
    constexpr float  xPx  = 34.0f;
    constexpr float  yPx  = 382.0f;
    constexpr float  widthPx  = 58.0f;
    constexpr float heightPx = 19.0f;
}

namespace figmaNode1_8 {
    constexpr float  xPx  = 17.0f;
    constexpr float  yPx  = 377.0f;
    constexpr float  widthPx  = 169.0f;
    constexpr float heightPx = 198.0f;
}

namespace figmaNode1_217 {
    constexpr float  xPx  = 14.0f;
    constexpr float  yPx  = 161.0f;
    constexpr float  widthPx  = 176.0f;
    constexpr float heightPx = 203.0f;
}

namespace figmaNode1_62 {
    constexpr float  xPx  = 57.0f;
    constexpr float  yPx  = 326.0f;
    constexpr float  widthPx  = 16.0f;
    constexpr float heightPx = 29.0f;
}

namespace figmaNode1_60 {
    constexpr float  xPx  = 36.0f;
    constexpr float  yPx  = 332.64f;
    constexpr float  widthPx  = 19.0f;
    constexpr float heightPx = 13.72f;
}

namespace figmaNode1_79 {
    constexpr float  xPx  = 18.0f;
    constexpr float  yPx  = 316.0f;
    constexpr float  widthPx  = 167.0f;
    constexpr float heightPx = 4.0f;
}

namespace figmaNode1_57 {
    constexpr float  xPx  = 87.0f;
    constexpr float  yPx  = 291.0f;
    constexpr float  widthPx  = 32.0f;
    constexpr float heightPx = 18.0f;
}

namespace figmaNode1_56 {
    constexpr float  xPx  = 38.0f;
    constexpr float  yPx  = 282.0f;
    constexpr float  widthPx  = 44.0f;
    constexpr float heightPx = 29.0f;
}

namespace figmaNode1_81 {
    constexpr float  xPx  = 18.0f;
    constexpr float  yPx  = 273.0f;
    constexpr float  widthPx  = 167.0f;
    constexpr float heightPx = 4.0f;
}

namespace figmaNode1_39 {
    constexpr float  xPx  = 62.0f;
    constexpr float  yPx  = 239.0f;
    constexpr float  widthPx  = 32.0f;
    constexpr float heightPx = 29.0f;
}

namespace figmaNode1_42 {
    constexpr float  xPx  = 35.23f;
    constexpr float  yPx  = 240.87f;
    constexpr float  widthPx  = 25.68f;
    constexpr float heightPx = 25.68f;
}

namespace figmaNode1_83 {
    constexpr float  xPx  = 18.0f;
    constexpr float  yPx  = 230.0f;
    constexpr float  widthPx  = 167.0f;
    constexpr float heightPx = 4.0f;
}

namespace figmaNode1_32 {
    constexpr float  xPx  = 61.0f;
    constexpr float  yPx  = 198.0f;
    constexpr float  widthPx  = 56.0f;
    constexpr float heightPx = 24.0f;
}

namespace figmaNode1_37 {
    constexpr float  xPx  = 36.91f;
    constexpr float  yPx  = 198.1f;
    constexpr float  widthPx  = 14.05f;
    constexpr float heightPx = 22.89f;
}

namespace figmaNode1_30 {
    constexpr float  xPx  = 19.0f;
    constexpr float  yPx  = 190.0f;
    constexpr float  widthPx  = 167.0f;
    constexpr float heightPx = 3.0f;
}

namespace figmaNode1_31 {
    constexpr float  xPx  = 34.0f;
    constexpr float  yPx  = 168.0f;
    constexpr float  widthPx  = 56.0f;
    constexpr float heightPx = 19.0f;
}

namespace figmaNode1_7 {
    constexpr float  xPx  = 14.0f;
    constexpr float  yPx  = 161.0f;
    constexpr float  widthPx  = 176.0f;
    constexpr float heightPx = 203.0f;
}

namespace figmaNode1_223 {
    constexpr float  xPx  = 1096.0f;
    constexpr float  yPx  = 163.0f;
    constexpr float  widthPx  = 179.0f;
    constexpr float heightPx = 413.0f;
}

namespace figmaNode1_87 {
    constexpr float  xPx  = 1097.0f;
    constexpr float  yPx  = 163.0f;
    constexpr float  widthPx  = 178.0f;
    constexpr float heightPx = 29.0f;
}

namespace figmaNode1_85 {
    constexpr float  xPx  = 1154.0f;
    constexpr float  yPx  = 168.0f;
    constexpr float  widthPx  = 60.0f;
    constexpr float heightPx = 18.0f;
}

namespace figmaNode1_110 {
    constexpr float  xPx  = 1097.0f;
    constexpr float  yPx  = 192.0f;
    constexpr float  widthPx  = 178.0f;
    constexpr float heightPx = 266.0f;
}

namespace figmaNode1_88 {
    constexpr float  xPx  = 1105.0f;
    constexpr float  yPx  = 201.0f;
    constexpr float  widthPx  = 163.0f;
    constexpr float heightPx = 40.0f;
}

namespace figmaNode1_86 {
    constexpr float  xPx  = 1131.0f;
    constexpr float  yPx  = 207.0f;
    constexpr float  widthPx  = 111.0f;
    constexpr float heightPx = 29.0f;
}

namespace figmaNode1_90 {
    constexpr float  xPx  = 1105.0f;
    constexpr float  yPx  = 270.0f;
    constexpr float  widthPx  = 162.0f;
    constexpr float heightPx = 34.0f;
}

namespace figmaNode1_91 {
    constexpr float  xPx  = 1180.0f;
    constexpr float  yPx  = 275.0f;
    constexpr float  widthPx  = 10.0f;
    constexpr float heightPx = 24.0f;
}

namespace figmaNode1_92 {
    constexpr float  xPx  = 1105.0f;
    constexpr float  yPx  = 316.0f;
    constexpr float  widthPx  = 162.0f;
    constexpr float heightPx = 134.0f;
}

namespace figmaNode1_99 {
    constexpr float  xPx  = 1149.0f;
    constexpr float  yPx  = 427.0f;
    constexpr float  widthPx  = 71.0f;
    constexpr float heightPx = 17.0f;
}

namespace figmaNode1_98 {
    constexpr float  xPx  = 1208.0f;
    constexpr float  yPx  = 398.0f;
    constexpr float  widthPx  = 40.0f;
    constexpr float heightPx = 19.0f;
}

namespace figmaNode1_97 {
    constexpr float  xPx  = 1208.0f;
    constexpr float  yPx  = 368.0f;
    constexpr float  widthPx  = 41.0f;
    constexpr float heightPx = 19.0f;
}

namespace figmaNode1_96 {
    constexpr float  xPx  = 1193.0f;
    constexpr float  yPx  = 391.0f;
    constexpr float  widthPx  = 12.0f;
    constexpr float heightPx = 29.0f;
}

namespace figmaNode1_95 {
    constexpr float  xPx  = 1162.0f;
    constexpr float  yPx  = 360.0f;
    constexpr float  widthPx  = 46.0f;
    constexpr float heightPx = 29.0f;
}

namespace figmaNode1_94 {
    constexpr float  xPx  = 1208.0f;
    constexpr float  yPx  = 338.0f;
    constexpr float  widthPx  = 35.0f;
    constexpr float heightPx = 19.0f;
}

namespace figmaNode1_93 {
    constexpr float  xPx  = 1127.0f;
    constexpr float  yPx  = 324.0f;
    constexpr float  widthPx  = 82.0f;
    constexpr float heightPx = 39.0f;
}

namespace figmaNode1_100 {
    constexpr float  xPx  = 1096.0f;
    constexpr float  yPx  = 460.0f;
    constexpr float  widthPx  = 179.0f;
    constexpr float heightPx = 65.0f;
}

namespace figmaNode1_103 {
    constexpr float  xPx  = 1208.0f;
    constexpr float  yPx  = 485.0f;
    constexpr float  widthPx  = 46.0f;
    constexpr float heightPx = 19.0f;
}

namespace figmaNode1_101 {
    constexpr float  xPx  = 1125.0f;
    constexpr float  yPx  = 479.0f;
    constexpr float  widthPx  = 66.0f;
    constexpr float heightPx = 29.0f;
}

namespace figmaNode1_102 {
    constexpr float  xPx  = 1136.0f;
    constexpr float  yPx  = 485.0f;
    constexpr float  widthPx  = 46.0f;
    constexpr float heightPx = 18.0f;
}

namespace figmaNode1_104 {
    constexpr float  xPx  = 1096.0f;
    constexpr float  yPx  = 525.0f;
    constexpr float  widthPx  = 179.0f;
    constexpr float heightPx = 51.0f;
}

namespace figmaNode1_105 {
    constexpr float  xPx  = 1099.0f;
    constexpr float  yPx  = 532.0f;
    constexpr float  widthPx  = 86.0f;
    constexpr float heightPx = 39.0f;
}

namespace figmaNode1_106 {
    constexpr float  xPx  = 1185.0f;
    constexpr float  yPx  = 532.0f;
    constexpr float  widthPx  = 87.0f;
    constexpr float heightPx = 39.0f;
}

namespace figmaNode1_107 {
    constexpr float  xPx  = 1106.0f;
    constexpr float  yPx  = 539.0f;
    constexpr float  widthPx  = 77.0f;
    constexpr float heightPx = 24.0f;
}

namespace figmaNode1_108 {
    constexpr float  xPx  = 1191.0f;
    constexpr float  yPx  = 539.0f;
    constexpr float  widthPx  = 80.0f;
    constexpr float heightPx = 24.0f;
}

namespace figmaNode1_89 {
    constexpr float  xPx  = 1144.0f;
    constexpr float  yPx  = 248.0f;
    constexpr float  widthPx  = 78.0f;
    constexpr float heightPx = 17.0f;
}

namespace figmaNode1_220 {
    constexpr float  xPx  = 15.0f;
    constexpr float  yPx  = 585.0f;
    constexpr float  widthPx  = 622.0f;
    constexpr float heightPx = 75.0f;
}

namespace figmaNode1_111 {
    constexpr float  xPx  = 293.0f;
    constexpr float  yPx  = 585.0f;
    constexpr float  widthPx  = 67.0f;
    constexpr float heightPx = 18.0f;
}

namespace figmaNode1_113 {
    constexpr float  xPx  = 17.0f;
    constexpr float  yPx  = 594.0f;
    constexpr float  widthPx  = 266.0f;
    constexpr float heightPx = 0.0f;
}

namespace figmaNode1_114 {
    constexpr float  xPx  = 367.0f;
    constexpr float  yPx  = 594.0f;
    constexpr float  widthPx  = 266.0f;
    constexpr float heightPx = 0.0f;
}

namespace figmaNode1_120 {
    constexpr float  xPx  = 15.0f;
    constexpr float  yPx  = 610.0f;
    constexpr float  widthPx  = 150.0f;
    constexpr float heightPx = 20.0f;
}

namespace figmaNode1_123 {
    constexpr float  xPx  = 15.0f;
    constexpr float  yPx  = 639.0f;
    constexpr float  widthPx  = 150.0f;
    constexpr float heightPx = 20.0f;
}

namespace figmaNode1_121 {
    constexpr float  xPx  = 82.0f;
    constexpr float  yPx  = 610.0f;
    constexpr float  widthPx  = 18.0f;
    constexpr float heightPx = 20.0f;
}

namespace figmaNode1_122 {
    constexpr float  xPx  = 86.0f;
    constexpr float  yPx  = 611.0f;
    constexpr float  widthPx  = 11.0f;
    constexpr float heightPx = 18.0f;
}

namespace figmaNode1_128 {
    constexpr float  xPx  = 173.0f;
    constexpr float  yPx  = 611.0f;
    constexpr float  widthPx  = 150.0f;
    constexpr float heightPx = 20.0f;
}

namespace figmaNode1_129 {
    constexpr float  xPx  = 240.0f;
    constexpr float  yPx  = 611.0f;
    constexpr float  widthPx  = 18.0f;
    constexpr float heightPx = 20.0f;
}

namespace figmaNode1_130 {
    constexpr float  xPx  = 244.0f;
    constexpr float  yPx  = 612.0f;
    constexpr float  widthPx  = 11.0f;
    constexpr float heightPx = 18.0f;
}

namespace figmaNode1_132 {
    constexpr float  xPx  = 173.0f;
    constexpr float  yPx  = 640.0f;
    constexpr float  widthPx  = 150.0f;
    constexpr float heightPx = 20.0f;
}

namespace figmaNode1_133 {
    constexpr float  xPx  = 240.0f;
    constexpr float  yPx  = 640.0f;
    constexpr float  widthPx  = 18.0f;
    constexpr float heightPx = 20.0f;
}

namespace figmaNode1_134 {
    constexpr float  xPx  = 244.0f;
    constexpr float  yPx  = 641.0f;
    constexpr float  widthPx  = 11.0f;
    constexpr float heightPx = 18.0f;
}

namespace figmaNode1_136 {
    constexpr float  xPx  = 330.0f;
    constexpr float  yPx  = 611.0f;
    constexpr float  widthPx  = 150.0f;
    constexpr float heightPx = 20.0f;
}

namespace figmaNode1_137 {
    constexpr float  xPx  = 397.0f;
    constexpr float  yPx  = 611.0f;
    constexpr float  widthPx  = 18.0f;
    constexpr float heightPx = 20.0f;
}

namespace figmaNode1_138 {
    constexpr float  xPx  = 401.0f;
    constexpr float  yPx  = 612.0f;
    constexpr float  widthPx  = 11.0f;
    constexpr float heightPx = 18.0f;
}

namespace figmaNode1_140 {
    constexpr float  xPx  = 487.0f;
    constexpr float  yPx  = 612.0f;
    constexpr float  widthPx  = 150.0f;
    constexpr float heightPx = 20.0f;
}

namespace figmaNode1_141 {
    constexpr float  xPx  = 554.0f;
    constexpr float  yPx  = 612.0f;
    constexpr float  widthPx  = 18.0f;
    constexpr float heightPx = 20.0f;
}

namespace figmaNode1_142 {
    constexpr float  xPx  = 558.0f;
    constexpr float  yPx  = 613.0f;
    constexpr float  widthPx  = 11.0f;
    constexpr float heightPx = 18.0f;
}

namespace figmaNode1_144 {
    constexpr float  xPx  = 487.0f;
    constexpr float  yPx  = 640.0f;
    constexpr float  widthPx  = 150.0f;
    constexpr float heightPx = 20.0f;
}

namespace figmaNode1_145 {
    constexpr float  xPx  = 554.0f;
    constexpr float  yPx  = 640.0f;
    constexpr float  widthPx  = 18.0f;
    constexpr float heightPx = 20.0f;
}

namespace figmaNode1_146 {
    constexpr float  xPx  = 558.0f;
    constexpr float  yPx  = 641.0f;
    constexpr float  widthPx  = 11.0f;
    constexpr float heightPx = 18.0f;
}

namespace figmaNode1_148 {
    constexpr float  xPx  = 330.0f;
    constexpr float  yPx  = 640.0f;
    constexpr float  widthPx  = 150.0f;
    constexpr float heightPx = 20.0f;
}

namespace figmaNode1_149 {
    constexpr float  xPx  = 397.0f;
    constexpr float  yPx  = 640.0f;
    constexpr float  widthPx  = 18.0f;
    constexpr float heightPx = 20.0f;
}

namespace figmaNode1_150 {
    constexpr float  xPx  = 401.0f;
    constexpr float  yPx  = 641.0f;
    constexpr float  widthPx  = 11.0f;
    constexpr float heightPx = 18.0f;
}

namespace figmaNode1_125 {
    constexpr float  xPx  = 82.0f;
    constexpr float  yPx  = 639.0f;
    constexpr float  widthPx  = 18.0f;
    constexpr float heightPx = 20.0f;
}

namespace figmaNode1_126 {
    constexpr float  xPx  = 86.0f;
    constexpr float  yPx  = 640.0f;
    constexpr float  widthPx  = 11.0f;
    constexpr float heightPx = 18.0f;
}

namespace figmaNode1_221 {
    constexpr float  xPx  = 656.0f;
    constexpr float  yPx  = 585.0f;
    constexpr float  widthPx  = 619.0f;
    constexpr float heightPx = 75.0f;
}

namespace figmaNode1_116 {
    constexpr float  xPx  = 656.0f;
    constexpr float  yPx  = 594.0f;
    constexpr float  widthPx  = 266.0f;
    constexpr float heightPx = 0.0f;
}

namespace figmaNode1_118 {
    constexpr float  xPx  = 1009.0f;
    constexpr float  yPx  = 594.0f;
    constexpr float  widthPx  = 266.0f;
    constexpr float heightPx = 0.0f;
}

namespace figmaNode1_152 {
    constexpr float  xPx  = 656.0f;
    constexpr float  yPx  = 611.0f;
    constexpr float  widthPx  = 150.0f;
    constexpr float heightPx = 20.0f;
}

namespace figmaNode1_153 {
    constexpr float  xPx  = 723.0f;
    constexpr float  yPx  = 611.0f;
    constexpr float  widthPx  = 18.0f;
    constexpr float heightPx = 20.0f;
}

namespace figmaNode1_154 {
    constexpr float  xPx  = 727.0f;
    constexpr float  yPx  = 612.0f;
    constexpr float  widthPx  = 11.0f;
    constexpr float heightPx = 18.0f;
}

namespace figmaNode1_156 {
    constexpr float  xPx  = 656.0f;
    constexpr float  yPx  = 639.0f;
    constexpr float  widthPx  = 150.0f;
    constexpr float heightPx = 20.0f;
}

namespace figmaNode1_157 {
    constexpr float  xPx  = 723.0f;
    constexpr float  yPx  = 639.0f;
    constexpr float  widthPx  = 18.0f;
    constexpr float heightPx = 20.0f;
}

namespace figmaNode1_158 {
    constexpr float  xPx  = 727.0f;
    constexpr float  yPx  = 640.0f;
    constexpr float  widthPx  = 11.0f;
    constexpr float heightPx = 18.0f;
}

namespace figmaNode1_160 {
    constexpr float  xPx  = 811.0f;
    constexpr float  yPx  = 611.0f;
    constexpr float  widthPx  = 150.0f;
    constexpr float heightPx = 20.0f;
}

namespace figmaNode1_161 {
    constexpr float  xPx  = 878.0f;
    constexpr float  yPx  = 611.0f;
    constexpr float  widthPx  = 18.0f;
    constexpr float heightPx = 20.0f;
}

namespace figmaNode1_162 {
    constexpr float  xPx  = 882.0f;
    constexpr float  yPx  = 612.0f;
    constexpr float  widthPx  = 11.0f;
    constexpr float heightPx = 18.0f;
}

namespace figmaNode1_164 {
    constexpr float  xPx  = 811.0f;
    constexpr float  yPx  = 640.0f;
    constexpr float  widthPx  = 150.0f;
    constexpr float heightPx = 20.0f;
}

namespace figmaNode1_165 {
    constexpr float  xPx  = 878.0f;
    constexpr float  yPx  = 640.0f;
    constexpr float  widthPx  = 18.0f;
    constexpr float heightPx = 20.0f;
}

namespace figmaNode1_166 {
    constexpr float  xPx  = 882.0f;
    constexpr float  yPx  = 641.0f;
    constexpr float  widthPx  = 11.0f;
    constexpr float heightPx = 18.0f;
}

namespace figmaNode1_168 {
    constexpr float  xPx  = 966.0f;
    constexpr float  yPx  = 612.0f;
    constexpr float  widthPx  = 150.0f;
    constexpr float heightPx = 20.0f;
}

namespace figmaNode1_169 {
    constexpr float  xPx  = 1033.0f;
    constexpr float  yPx  = 612.0f;
    constexpr float  widthPx  = 18.0f;
    constexpr float heightPx = 20.0f;
}

namespace figmaNode1_170 {
    constexpr float  xPx  = 1037.0f;
    constexpr float  yPx  = 613.0f;
    constexpr float  widthPx  = 11.0f;
    constexpr float heightPx = 18.0f;
}

namespace figmaNode1_172 {
    constexpr float  xPx  = 968.0f;
    constexpr float  yPx  = 640.0f;
    constexpr float  widthPx  = 150.0f;
    constexpr float heightPx = 20.0f;
}

namespace figmaNode1_173 {
    constexpr float  xPx  = 1035.0f;
    constexpr float  yPx  = 640.0f;
    constexpr float  widthPx  = 18.0f;
    constexpr float heightPx = 20.0f;
}

namespace figmaNode1_174 {
    constexpr float  xPx  = 1039.0f;
    constexpr float  yPx  = 641.0f;
    constexpr float  widthPx  = 11.0f;
    constexpr float heightPx = 18.0f;
}

namespace figmaNode1_176 {
    constexpr float  xPx  = 1124.0f;
    constexpr float  yPx  = 612.0f;
    constexpr float  widthPx  = 150.0f;
    constexpr float heightPx = 20.0f;
}

namespace figmaNode1_177 {
    constexpr float  xPx  = 1191.0f;
    constexpr float  yPx  = 612.0f;
    constexpr float  widthPx  = 18.0f;
    constexpr float heightPx = 20.0f;
}

namespace figmaNode1_178 {
    constexpr float  xPx  = 1195.0f;
    constexpr float  yPx  = 613.0f;
    constexpr float  widthPx  = 11.0f;
    constexpr float heightPx = 18.0f;
}

namespace figmaNode1_180 {
    constexpr float  xPx  = 1124.0f;
    constexpr float  yPx  = 640.0f;
    constexpr float  widthPx  = 150.0f;
    constexpr float heightPx = 20.0f;
}

namespace figmaNode1_181 {
    constexpr float  xPx  = 1191.0f;
    constexpr float  yPx  = 640.0f;
    constexpr float  widthPx  = 18.0f;
    constexpr float heightPx = 20.0f;
}

namespace figmaNode1_182 {
    constexpr float  xPx  = 1195.0f;
    constexpr float  yPx  = 641.0f;
    constexpr float  widthPx  = 11.0f;
    constexpr float heightPx = 18.0f;
}

namespace figmaNode1_112 {
    constexpr float  xPx  = 931.0f;
    constexpr float  yPx  = 585.0f;
    constexpr float  widthPx  = 67.0f;
    constexpr float heightPx = 18.0f;
}

namespace figmaNode1_262 {
    constexpr float  xPx  = 415.0f;
    constexpr float  yPx  = 151.0f;
    constexpr float  widthPx  = 4.0f;
    constexpr float heightPx = 434.0f;
}

namespace figmaNode1_264 {
    constexpr float  xPx  = 65.0f;
    constexpr float  yPx  = 16.0f;
    constexpr float  widthPx  = 1145.0f;
    constexpr float heightPx = 24.0f;
}

namespace figmaNode1_263 {
    constexpr float  xPx  = 65.0f;
    constexpr float  yPx  = 16.0f;
    constexpr float  widthPx  = 83.0f;
    constexpr float heightPx = 24.0f;
}

namespace figmaNode1_265 {
    constexpr float  xPx  = 280.0f;
    constexpr float  yPx  = 16.0f;
    constexpr float  widthPx  = 85.0f;
    constexpr float heightPx = 24.0f;
}

namespace figmaNode1_267 {
    constexpr float  xPx  = 497.0f;
    constexpr float  yPx  = 16.0f;
    constexpr float  widthPx  = 87.0f;
    constexpr float heightPx = 24.0f;
}

namespace figmaNode1_269 {
    constexpr float  xPx  = 705.0f;
    constexpr float  yPx  = 16.0f;
    constexpr float  widthPx  = 93.0f;
    constexpr float heightPx = 24.0f;
}

namespace figmaNode1_271 {
    constexpr float  xPx  = 926.0f;
    constexpr float  yPx  = 16.0f;
    constexpr float  widthPx  = 81.0f;
    constexpr float heightPx = 24.0f;
}

namespace figmaNode1_273 {
    constexpr float  xPx  = 1150.0f;
    constexpr float  yPx  = 16.0f;
    constexpr float  widthPx  = 60.0f;
    constexpr float heightPx = 24.0f;
}

namespace figmaNode1_427 {
    constexpr float  xPx  = 196.0f;
    constexpr float  yPx  = 178.0f;
    constexpr float  widthPx  = 891.0f;
    constexpr float heightPx = 166.0f;
}

namespace figmaNode1_275 {
    constexpr float  xPx  = 196.0f;
    constexpr float  yPx  = 226.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 74.0f;
}

namespace figmaNode1_276 {
    constexpr float  xPx  = 202.0f;
    constexpr float  yPx  = 226.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 74.0f;
}

namespace figmaNode1_277 {
    constexpr float  xPx  = 207.0f;
    constexpr float  yPx  = 187.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 152.0f;
}

namespace figmaNode1_278 {
    constexpr float  xPx  = 214.0f;
    constexpr float  yPx  = 252.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 27.0f;
}

namespace figmaNode1_279 {
    constexpr float  xPx  = 220.0f;
    constexpr float  yPx  = 209.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 109.0f;
}

namespace figmaNode1_280 {
    constexpr float  xPx  = 225.0f;
    constexpr float  yPx  = 240.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 48.0f;
}

namespace figmaNode1_281 {
    constexpr float  xPx  = 231.0f;
    constexpr float  yPx  = 226.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 74.0f;
}

namespace figmaNode1_282 {
    constexpr float  xPx  = 238.0f;
    constexpr float  yPx  = 243.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 40.0f;
}

namespace figmaNode1_283 {
    constexpr float  xPx  = 244.0f;
    constexpr float  yPx  = 221.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 79.0f;
}

namespace figmaNode1_284 {
    constexpr float  xPx  = 249.0f;
    constexpr float  yPx  = 209.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 109.0f;
}

namespace figmaNode1_285 {
    constexpr float  xPx  = 255.0f;
    constexpr float  yPx  = 221.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 79.0f;
}

namespace figmaNode1_286 {
    constexpr float  xPx  = 262.0f;
    constexpr float  yPx  = 192.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 147.0f;
}

namespace figmaNode1_287 {
    constexpr float  xPx  = 267.0f;
    constexpr float  yPx  = 209.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 109.0f;
}

namespace figmaNode1_288 {
    constexpr float  xPx  = 273.0f;
    constexpr float  yPx  = 209.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 109.0f;
}

namespace figmaNode1_289 {
    constexpr float  xPx  = 279.0f;
    constexpr float  yPx  = 252.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 27.0f;
}

namespace figmaNode1_290 {
    constexpr float  xPx  = 284.0f;
    constexpr float  yPx  = 230.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 70.0f;
}

namespace figmaNode1_291 {
    constexpr float  xPx  = 291.0f;
    constexpr float  yPx  = 192.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 147.0f;
}

namespace figmaNode1_292 {
    constexpr float  xPx  = 297.0f;
    constexpr float  yPx  = 248.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 31.0f;
}

namespace figmaNode1_293 {
    constexpr float  xPx  = 303.0f;
    constexpr float  yPx  = 192.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 147.0f;
}

namespace figmaNode1_294 {
    constexpr float  xPx  = 308.0f;
    constexpr float  yPx  = 209.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 101.0f;
}

namespace figmaNode1_295 {
    constexpr float  xPx  = 315.0f;
    constexpr float  yPx  = 187.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 152.0f;
}

namespace figmaNode1_296 {
    constexpr float  xPx  = 321.0f;
    constexpr float  yPx  = 187.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 152.0f;
}

namespace figmaNode1_297 {
    constexpr float  xPx  = 326.0f;
    constexpr float  yPx  = 187.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 152.0f;
}

namespace figmaNode1_298 {
    constexpr float  xPx  = 332.0f;
    constexpr float  yPx  = 204.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 118.0f;
}

namespace figmaNode1_299 {
    constexpr float  xPx  = 339.0f;
    constexpr float  yPx  = 178.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 166.0f;
}

namespace figmaNode1_300 {
    constexpr float  xPx  = 344.0f;
    constexpr float  yPx  = 248.0f;
    constexpr float  widthPx  = 6.0f;
    constexpr float heightPx = 31.0f;
}

namespace figmaNode1_301 {
    constexpr float  xPx  = 351.0f;
    constexpr float  yPx  = 248.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 31.0f;
}

namespace figmaNode1_302 {
    constexpr float  xPx  = 357.0f;
    constexpr float  yPx  = 230.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 61.0f;
}

namespace figmaNode1_303 {
    constexpr float  xPx  = 364.0f;
    constexpr float  yPx  = 240.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 48.0f;
}

namespace figmaNode1_304 {
    constexpr float  xPx  = 369.0f;
    constexpr float  yPx  = 221.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 79.0f;
}

namespace figmaNode1_305 {
    constexpr float  xPx  = 375.0f;
    constexpr float  yPx  = 230.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 61.0f;
}

namespace figmaNode1_306 {
    constexpr float  xPx  = 381.0f;
    constexpr float  yPx  = 218.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 87.0f;
}

namespace figmaNode1_307 {
    constexpr float  xPx  = 386.0f;
    constexpr float  yPx  = 226.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 74.0f;
}

namespace figmaNode1_308 {
    constexpr float  xPx  = 393.0f;
    constexpr float  yPx  = 240.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 48.0f;
}

namespace figmaNode1_309 {
    constexpr float  xPx  = 399.0f;
    constexpr float  yPx  = 240.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 48.0f;
}

namespace figmaNode1_310 {
    constexpr float  xPx  = 405.0f;
    constexpr float  yPx  = 218.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 87.0f;
}

namespace figmaNode1_311 {
    constexpr float  xPx  = 410.0f;
    constexpr float  yPx  = 230.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 61.0f;
}

namespace figmaNode1_312 {
    constexpr float  xPx  = 417.0f;
    constexpr float  yPx  = 209.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 101.0f;
}

namespace figmaNode1_313 {
    constexpr float  xPx  = 423.0f;
    constexpr float  yPx  = 226.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 74.0f;
}

namespace figmaNode1_314 {
    constexpr float  xPx  = 428.0f;
    constexpr float  yPx  = 218.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 87.0f;
}

namespace figmaNode1_315 {
    constexpr float  xPx  = 434.0f;
    constexpr float  yPx  = 240.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 48.0f;
}

namespace figmaNode1_316 {
    constexpr float  xPx  = 441.0f;
    constexpr float  yPx  = 243.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 40.0f;
}

namespace figmaNode1_317 {
    constexpr float  xPx  = 446.0f;
    constexpr float  yPx  = 192.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 147.0f;
}

namespace figmaNode1_318 {
    constexpr float  xPx  = 452.0f;
    constexpr float  yPx  = 209.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 109.0f;
}

namespace figmaNode1_319 {
    constexpr float  xPx  = 458.0f;
    constexpr float  yPx  = 209.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 109.0f;
}

namespace figmaNode1_320 {
    constexpr float  xPx  = 465.0f;
    constexpr float  yPx  = 248.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 31.0f;
}

namespace figmaNode1_321 {
    constexpr float  xPx  = 470.0f;
    constexpr float  yPx  = 243.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 40.0f;
}

namespace figmaNode1_322 {
    constexpr float  xPx  = 476.0f;
    constexpr float  yPx  = 192.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 139.0f;
}

namespace figmaNode1_323 {
    constexpr float  xPx  = 482.0f;
    constexpr float  yPx  = 209.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 109.0f;
}

namespace figmaNode1_324 {
    constexpr float  xPx  = 487.0f;
    constexpr float  yPx  = 178.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 166.0f;
}

namespace figmaNode1_325 {
    constexpr float  xPx  = 494.0f;
    constexpr float  yPx  = 192.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 147.0f;
}

namespace figmaNode1_326 {
    constexpr float  xPx  = 500.0f;
    constexpr float  yPx  = 209.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 101.0f;
}

namespace figmaNode1_327 {
    constexpr float  xPx  = 505.0f;
    constexpr float  yPx  = 218.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 87.0f;
}

namespace figmaNode1_328 {
    constexpr float  xPx  = 511.0f;
    constexpr float  yPx  = 230.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 61.0f;
}

namespace figmaNode1_329 {
    constexpr float  xPx  = 518.0f;
    constexpr float  yPx  = 178.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 166.0f;
}

namespace figmaNode1_330 {
    constexpr float  xPx  = 524.0f;
    constexpr float  yPx  = 209.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 109.0f;
}

namespace figmaNode1_331 {
    constexpr float  xPx  = 529.0f;
    constexpr float  yPx  = 182.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 162.0f;
}

namespace figmaNode1_332 {
    constexpr float  xPx  = 535.0f;
    constexpr float  yPx  = 243.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 40.0f;
}

namespace figmaNode1_333 {
    constexpr float  xPx  = 542.0f;
    constexpr float  yPx  = 226.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 74.0f;
}

namespace figmaNode1_334 {
    constexpr float  xPx  = 547.0f;
    constexpr float  yPx  = 187.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 152.0f;
}

namespace figmaNode1_335 {
    constexpr float  xPx  = 553.0f;
    constexpr float  yPx  = 221.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 79.0f;
}

namespace figmaNode1_336 {
    constexpr float  xPx  = 559.0f;
    constexpr float  yPx  = 182.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 162.0f;
}

namespace figmaNode1_337 {
    constexpr float  xPx  = 564.0f;
    constexpr float  yPx  = 182.0f;
    constexpr float  widthPx  = 6.0f;
    constexpr float heightPx = 162.0f;
}

namespace figmaNode1_338 {
    constexpr float  xPx  = 571.0f;
    constexpr float  yPx  = 209.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 109.0f;
}

namespace figmaNode1_339 {
    constexpr float  xPx  = 577.0f;
    constexpr float  yPx  = 200.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 127.0f;
}

namespace figmaNode1_340 {
    constexpr float  xPx  = 583.0f;
    constexpr float  yPx  = 209.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 101.0f;
}

namespace figmaNode1_341 {
    constexpr float  xPx  = 588.0f;
    constexpr float  yPx  = 209.0f;
    constexpr float  widthPx  = 6.0f;
    constexpr float heightPx = 101.0f;
}

namespace figmaNode1_342 {
    constexpr float  xPx  = 595.0f;
    constexpr float  yPx  = 221.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 79.0f;
}

namespace figmaNode1_343 {
    constexpr float  xPx  = 601.0f;
    constexpr float  yPx  = 243.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 40.0f;
}

namespace figmaNode1_344 {
    constexpr float  xPx  = 606.0f;
    constexpr float  yPx  = 230.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 70.0f;
}

namespace figmaNode1_345 {
    constexpr float  xPx  = 612.0f;
    constexpr float  yPx  = 221.0f;
    constexpr float  widthPx  = 6.0f;
    constexpr float heightPx = 79.0f;
}

namespace figmaNode1_346 {
    constexpr float  xPx  = 619.0f;
    constexpr float  yPx  = 182.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 162.0f;
}

namespace figmaNode1_347 {
    constexpr float  xPx  = 624.0f;
    constexpr float  yPx  = 192.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 147.0f;
}

namespace figmaNode1_348 {
    constexpr float  xPx  = 630.0f;
    constexpr float  yPx  = 209.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 101.0f;
}

namespace figmaNode1_349 {
    constexpr float  xPx  = 636.0f;
    constexpr float  yPx  = 226.0f;
    constexpr float  widthPx  = 6.0f;
    constexpr float heightPx = 74.0f;
}

namespace figmaNode1_350 {
    constexpr float  xPx  = 643.0f;
    constexpr float  yPx  = 209.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 109.0f;
}

namespace figmaNode1_351 {
    constexpr float  xPx  = 648.0f;
    constexpr float  yPx  = 209.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 109.0f;
}

namespace figmaNode1_352 {
    constexpr float  xPx  = 654.0f;
    constexpr float  yPx  = 192.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 147.0f;
}

namespace figmaNode1_353 {
    constexpr float  xPx  = 660.0f;
    constexpr float  yPx  = 209.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 109.0f;
}

namespace figmaNode1_354 {
    constexpr float  xPx  = 665.0f;
    constexpr float  yPx  = 230.0f;
    constexpr float  widthPx  = 6.0f;
    constexpr float heightPx = 61.0f;
}

namespace figmaNode1_355 {
    constexpr float  xPx  = 672.0f;
    constexpr float  yPx  = 252.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 27.0f;
}

namespace figmaNode1_356 {
    constexpr float  xPx  = 678.0f;
    constexpr float  yPx  = 209.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 101.0f;
}

namespace figmaNode1_357 {
    constexpr float  xPx  = 683.0f;
    constexpr float  yPx  = 182.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 162.0f;
}

namespace figmaNode1_358 {
    constexpr float  xPx  = 689.0f;
    constexpr float  yPx  = 204.0f;
    constexpr float  widthPx  = 6.0f;
    constexpr float heightPx = 118.0f;
}

namespace figmaNode1_359 {
    constexpr float  xPx  = 696.0f;
    constexpr float  yPx  = 209.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 109.0f;
}

namespace figmaNode1_360 {
    constexpr float  xPx  = 702.0f;
    constexpr float  yPx  = 187.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 152.0f;
}

namespace figmaNode1_361 {
    constexpr float  xPx  = 707.0f;
    constexpr float  yPx  = 248.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 31.0f;
}

namespace figmaNode1_362 {
    constexpr float  xPx  = 713.0f;
    constexpr float  yPx  = 187.0f;
    constexpr float  widthPx  = 6.0f;
    constexpr float heightPx = 152.0f;
}

namespace figmaNode1_363 {
    constexpr float  xPx  = 720.0f;
    constexpr float  yPx  = 192.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 147.0f;
}

namespace figmaNode1_364 {
    constexpr float  xPx  = 725.0f;
    constexpr float  yPx  = 230.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 70.0f;
}

namespace figmaNode1_365 {
    constexpr float  xPx  = 731.0f;
    constexpr float  yPx  = 192.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 147.0f;
}

namespace figmaNode1_366 {
    constexpr float  xPx  = 737.0f;
    constexpr float  yPx  = 209.0f;
    constexpr float  widthPx  = 6.0f;
    constexpr float heightPx = 109.0f;
}

namespace figmaNode1_367 {
    constexpr float  xPx  = 743.0f;
    constexpr float  yPx  = 192.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 139.0f;
}

namespace figmaNode1_368 {
    constexpr float  xPx  = 749.0f;
    constexpr float  yPx  = 252.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 27.0f;
}

namespace figmaNode1_369 {
    constexpr float  xPx  = 755.0f;
    constexpr float  yPx  = 209.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 109.0f;
}

namespace figmaNode1_370 {
    constexpr float  xPx  = 761.0f;
    constexpr float  yPx  = 248.0f;
    constexpr float  widthPx  = 6.0f;
    constexpr float heightPx = 31.0f;
}

namespace figmaNode1_371 {
    constexpr float  xPx  = 767.0f;
    constexpr float  yPx  = 209.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 109.0f;
}

namespace figmaNode1_372 {
    constexpr float  xPx  = 773.0f;
    constexpr float  yPx  = 209.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 109.0f;
}

namespace figmaNode1_373 {
    constexpr float  xPx  = 779.0f;
    constexpr float  yPx  = 221.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 79.0f;
}

namespace figmaNode1_374 {
    constexpr float  xPx  = 784.0f;
    constexpr float  yPx  = 240.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 48.0f;
}

namespace figmaNode1_375 {
    constexpr float  xPx  = 791.0f;
    constexpr float  yPx  = 209.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 109.0f;
}

namespace figmaNode1_376 {
    constexpr float  xPx  = 797.0f;
    constexpr float  yPx  = 248.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 31.0f;
}

namespace figmaNode1_377 {
    constexpr float  xPx  = 802.0f;
    constexpr float  yPx  = 230.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 61.0f;
}

namespace figmaNode1_378 {
    constexpr float  xPx  = 808.0f;
    constexpr float  yPx  = 187.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 152.0f;
}

namespace figmaNode1_379 {
    constexpr float  xPx  = 815.0f;
    constexpr float  yPx  = 243.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 40.0f;
}

namespace figmaNode1_380 {
    constexpr float  xPx  = 821.0f;
    constexpr float  yPx  = 248.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 31.0f;
}

namespace figmaNode1_381 {
    constexpr float  xPx  = 826.0f;
    constexpr float  yPx  = 192.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 147.0f;
}

namespace figmaNode1_382 {
    constexpr float  xPx  = 832.0f;
    constexpr float  yPx  = 230.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 61.0f;
}

namespace figmaNode1_383 {
    constexpr float  xPx  = 838.0f;
    constexpr float  yPx  = 209.0f;
    constexpr float  widthPx  = 6.0f;
    constexpr float heightPx = 109.0f;
}

namespace figmaNode1_384 {
    constexpr float  xPx  = 844.0f;
    constexpr float  yPx  = 226.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 74.0f;
}

namespace figmaNode1_385 {
    constexpr float  xPx  = 850.0f;
    constexpr float  yPx  = 252.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 27.0f;
}

namespace figmaNode1_386 {
    constexpr float  xPx  = 856.0f;
    constexpr float  yPx  = 240.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 48.0f;
}

namespace figmaNode1_387 {
    constexpr float  xPx  = 861.0f;
    constexpr float  yPx  = 252.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 27.0f;
}

namespace figmaNode1_388 {
    constexpr float  xPx  = 868.0f;
    constexpr float  yPx  = 221.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 79.0f;
}

namespace figmaNode1_389 {
    constexpr float  xPx  = 874.0f;
    constexpr float  yPx  = 209.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 109.0f;
}

namespace figmaNode1_390 {
    constexpr float  xPx  = 880.0f;
    constexpr float  yPx  = 192.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 139.0f;
}

namespace figmaNode1_391 {
    constexpr float  xPx  = 885.0f;
    constexpr float  yPx  = 200.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 127.0f;
}

namespace figmaNode1_392 {
    constexpr float  xPx  = 892.0f;
    constexpr float  yPx  = 187.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 152.0f;
}

namespace figmaNode1_393 {
    constexpr float  xPx  = 898.0f;
    constexpr float  yPx  = 248.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 31.0f;
}

namespace figmaNode1_394 {
    constexpr float  xPx  = 903.0f;
    constexpr float  yPx  = 240.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 48.0f;
}

namespace figmaNode1_395 {
    constexpr float  xPx  = 909.0f;
    constexpr float  yPx  = 240.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 48.0f;
}

namespace figmaNode1_396 {
    constexpr float  xPx  = 916.0f;
    constexpr float  yPx  = 230.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 70.0f;
}

namespace figmaNode1_397 {
    constexpr float  xPx  = 921.0f;
    constexpr float  yPx  = 178.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 166.0f;
}

namespace figmaNode1_398 {
    constexpr float  xPx  = 927.0f;
    constexpr float  yPx  = 243.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 40.0f;
}

namespace figmaNode1_399 {
    constexpr float  xPx  = 933.0f;
    constexpr float  yPx  = 230.0f;
    constexpr float  widthPx  = 6.0f;
    constexpr float heightPx = 70.0f;
}

namespace figmaNode1_400 {
    constexpr float  xPx  = 941.0f;
    constexpr float  yPx  = 248.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 31.0f;
}

namespace figmaNode1_401 {
    constexpr float  xPx  = 946.0f;
    constexpr float  yPx  = 209.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 101.0f;
}

namespace figmaNode1_402 {
    constexpr float  xPx  = 952.0f;
    constexpr float  yPx  = 243.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 40.0f;
}

namespace figmaNode1_403 {
    constexpr float  xPx  = 958.0f;
    constexpr float  yPx  = 209.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 109.0f;
}

namespace figmaNode1_404 {
    constexpr float  xPx  = 963.0f;
    constexpr float  yPx  = 200.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 127.0f;
}

namespace figmaNode1_405 {
    constexpr float  xPx  = 970.0f;
    constexpr float  yPx  = 243.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 40.0f;
}

namespace figmaNode1_406 {
    constexpr float  xPx  = 976.0f;
    constexpr float  yPx  = 230.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 70.0f;
}

namespace figmaNode1_407 {
    constexpr float  xPx  = 981.0f;
    constexpr float  yPx  = 230.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 61.0f;
}

namespace figmaNode1_408 {
    constexpr float  xPx  = 987.0f;
    constexpr float  yPx  = 221.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 79.0f;
}

namespace figmaNode1_409 {
    constexpr float  xPx  = 994.0f;
    constexpr float  yPx  = 230.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 61.0f;
}

namespace figmaNode1_410 {
    constexpr float  xPx  = 1000.0f;
    constexpr float  yPx  = 221.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 79.0f;
}

namespace figmaNode1_411 {
    constexpr float  xPx  = 1005.0f;
    constexpr float  yPx  = 192.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 139.0f;
}

namespace figmaNode1_412 {
    constexpr float  xPx  = 1011.0f;
    constexpr float  yPx  = 192.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 147.0f;
}

namespace figmaNode1_413 {
    constexpr float  xPx  = 1018.0f;
    constexpr float  yPx  = 200.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 127.0f;
}

namespace figmaNode1_414 {
    constexpr float  xPx  = 1023.0f;
    constexpr float  yPx  = 226.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 74.0f;
}

namespace figmaNode1_415 {
    constexpr float  xPx  = 1029.0f;
    constexpr float  yPx  = 209.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 101.0f;
}

namespace figmaNode1_416 {
    constexpr float  xPx  = 1035.0f;
    constexpr float  yPx  = 204.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 118.0f;
}

namespace figmaNode1_417 {
    constexpr float  xPx  = 1040.0f;
    constexpr float  yPx  = 187.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 152.0f;
}

namespace figmaNode1_418 {
    constexpr float  xPx  = 1047.0f;
    constexpr float  yPx  = 192.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 147.0f;
}

namespace figmaNode1_419 {
    constexpr float  xPx  = 1053.0f;
    constexpr float  yPx  = 226.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 74.0f;
}

namespace figmaNode1_420 {
    constexpr float  xPx  = 1059.0f;
    constexpr float  yPx  = 192.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 139.0f;
}

namespace figmaNode1_421 {
    constexpr float  xPx  = 1064.0f;
    constexpr float  yPx  = 226.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 74.0f;
}

namespace figmaNode1_422 {
    constexpr float  xPx  = 1071.0f;
    constexpr float  yPx  = 226.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 74.0f;
}

namespace figmaNode1_423 {
    constexpr float  xPx  = 1077.0f;
    constexpr float  yPx  = 204.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 118.0f;
}

namespace figmaNode1_424 {
    constexpr float  xPx  = 1082.0f;
    constexpr float  yPx  = 243.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 40.0f;
}

namespace figmaNode1_428 {
    constexpr float  xPx  = 196.0f;
    constexpr float  yPx  = 439.0f;
    constexpr float  widthPx  = 891.0f;
    constexpr float heightPx = 73.0f;
}

namespace figmaNode1_429 {
    constexpr float  xPx  = 196.0f;
    constexpr float  yPx  = 460.11f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 32.54f;
}

namespace figmaNode1_430 {
    constexpr float  xPx  = 202.0f;
    constexpr float  yPx  = 460.11f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 32.54f;
}

namespace figmaNode1_431 {
    constexpr float  xPx  = 207.0f;
    constexpr float  yPx  = 442.96f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 66.84f;
}

namespace figmaNode1_432 {
    constexpr float  xPx  = 214.0f;
    constexpr float  yPx  = 471.54f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 11.87f;
}

namespace figmaNode1_433 {
    constexpr float  xPx  = 220.0f;
    constexpr float  yPx  = 452.63f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 47.93f;
}

namespace figmaNode1_434 {
    constexpr float  xPx  = 225.0f;
    constexpr float  yPx  = 466.27f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 21.11f;
}

namespace figmaNode1_435 {
    constexpr float  xPx  = 231.0f;
    constexpr float  yPx  = 460.11f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 32.54f;
}

namespace figmaNode1_436 {
    constexpr float  xPx  = 238.0f;
    constexpr float  yPx  = 467.58f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 17.59f;
}

namespace figmaNode1_437 {
    constexpr float  xPx  = 244.0f;
    constexpr float  yPx  = 457.91f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 34.74f;
}

namespace figmaNode1_438 {
    constexpr float  xPx  = 249.0f;
    constexpr float  yPx  = 452.63f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 47.93f;
}

namespace figmaNode1_439 {
    constexpr float  xPx  = 255.0f;
    constexpr float  yPx  = 457.91f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 34.74f;
}

namespace figmaNode1_440 {
    constexpr float  xPx  = 262.0f;
    constexpr float  yPx  = 445.16f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 64.64f;
}

namespace figmaNode1_441 {
    constexpr float  xPx  = 267.0f;
    constexpr float  yPx  = 452.63f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 47.93f;
}

namespace figmaNode1_442 {
    constexpr float  xPx  = 273.0f;
    constexpr float  yPx  = 452.63f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 47.93f;
}

namespace figmaNode1_443 {
    constexpr float  xPx  = 279.0f;
    constexpr float  yPx  = 471.54f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 11.87f;
}

namespace figmaNode1_444 {
    constexpr float  xPx  = 284.0f;
    constexpr float  yPx  = 461.87f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 30.78f;
}

namespace figmaNode1_445 {
    constexpr float  xPx  = 291.0f;
    constexpr float  yPx  = 445.16f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 64.64f;
}

namespace figmaNode1_446 {
    constexpr float  xPx  = 297.0f;
    constexpr float  yPx  = 469.78f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 13.63f;
}

namespace figmaNode1_447 {
    constexpr float  xPx  = 303.0f;
    constexpr float  yPx  = 445.16f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 64.64f;
}

namespace figmaNode1_448 {
    constexpr float  xPx  = 308.0f;
    constexpr float  yPx  = 452.63f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 44.42f;
}

namespace figmaNode1_449 {
    constexpr float  xPx  = 315.0f;
    constexpr float  yPx  = 442.96f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 66.84f;
}

namespace figmaNode1_450 {
    constexpr float  xPx  = 321.0f;
    constexpr float  yPx  = 442.96f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 66.84f;
}

namespace figmaNode1_451 {
    constexpr float  xPx  = 326.0f;
    constexpr float  yPx  = 442.96f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 66.84f;
}

namespace figmaNode1_452 {
    constexpr float  xPx  = 332.0f;
    constexpr float  yPx  = 450.43f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 51.89f;
}

namespace figmaNode1_453 {
    constexpr float  xPx  = 339.0f;
    constexpr float  yPx  = 439.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 73.0f;
}

namespace figmaNode1_454 {
    constexpr float  xPx  = 344.0f;
    constexpr float  yPx  = 469.78f;
    constexpr float  widthPx  = 6.0f;
    constexpr float heightPx = 13.63f;
}

namespace figmaNode1_455 {
    constexpr float  xPx  = 351.0f;
    constexpr float  yPx  = 469.78f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 13.63f;
}

namespace figmaNode1_456 {
    constexpr float  xPx  = 357.0f;
    constexpr float  yPx  = 461.87f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 26.83f;
}

namespace figmaNode1_457 {
    constexpr float  xPx  = 364.0f;
    constexpr float  yPx  = 466.27f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 21.11f;
}

namespace figmaNode1_458 {
    constexpr float  xPx  = 369.0f;
    constexpr float  yPx  = 457.91f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 34.74f;
}

namespace figmaNode1_459 {
    constexpr float  xPx  = 375.0f;
    constexpr float  yPx  = 461.87f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 26.83f;
}

namespace figmaNode1_460 {
    constexpr float  xPx  = 381.0f;
    constexpr float  yPx  = 456.59f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 38.26f;
}

namespace figmaNode1_461 {
    constexpr float  xPx  = 386.0f;
    constexpr float  yPx  = 460.11f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 32.54f;
}

namespace figmaNode1_462 {
    constexpr float  xPx  = 393.0f;
    constexpr float  yPx  = 466.27f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 21.11f;
}

namespace figmaNode1_463 {
    constexpr float  xPx  = 399.0f;
    constexpr float  yPx  = 466.27f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 21.11f;
}

namespace figmaNode1_464 {
    constexpr float  xPx  = 405.0f;
    constexpr float  yPx  = 456.59f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 38.26f;
}

namespace figmaNode1_465 {
    constexpr float  xPx  = 410.0f;
    constexpr float  yPx  = 461.87f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 26.83f;
}

namespace figmaNode1_466 {
    constexpr float  xPx  = 417.0f;
    constexpr float  yPx  = 452.63f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 44.42f;
}

namespace figmaNode1_467 {
    constexpr float  xPx  = 423.0f;
    constexpr float  yPx  = 460.11f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 32.54f;
}

namespace figmaNode1_468 {
    constexpr float  xPx  = 428.0f;
    constexpr float  yPx  = 456.59f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 38.26f;
}

namespace figmaNode1_469 {
    constexpr float  xPx  = 434.0f;
    constexpr float  yPx  = 466.27f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 21.11f;
}

namespace figmaNode1_470 {
    constexpr float  xPx  = 441.0f;
    constexpr float  yPx  = 467.58f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 17.59f;
}

namespace figmaNode1_471 {
    constexpr float  xPx  = 446.0f;
    constexpr float  yPx  = 445.16f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 64.64f;
}

namespace figmaNode1_472 {
    constexpr float  xPx  = 452.0f;
    constexpr float  yPx  = 452.63f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 47.93f;
}

namespace figmaNode1_473 {
    constexpr float  xPx  = 458.0f;
    constexpr float  yPx  = 452.63f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 47.93f;
}

namespace figmaNode1_474 {
    constexpr float  xPx  = 465.0f;
    constexpr float  yPx  = 469.78f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 13.63f;
}

namespace figmaNode1_475 {
    constexpr float  xPx  = 470.0f;
    constexpr float  yPx  = 467.58f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 17.59f;
}

namespace figmaNode1_476 {
    constexpr float  xPx  = 476.0f;
    constexpr float  yPx  = 445.16f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 61.13f;
}

namespace figmaNode1_477 {
    constexpr float  xPx  = 482.0f;
    constexpr float  yPx  = 452.63f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 47.93f;
}

namespace figmaNode1_478 {
    constexpr float  xPx  = 487.0f;
    constexpr float  yPx  = 439.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 73.0f;
}

namespace figmaNode1_479 {
    constexpr float  xPx  = 494.0f;
    constexpr float  yPx  = 445.16f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 64.64f;
}

namespace figmaNode1_480 {
    constexpr float  xPx  = 500.0f;
    constexpr float  yPx  = 452.63f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 44.42f;
}

namespace figmaNode1_481 {
    constexpr float  xPx  = 505.0f;
    constexpr float  yPx  = 456.59f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 38.26f;
}

namespace figmaNode1_482 {
    constexpr float  xPx  = 511.0f;
    constexpr float  yPx  = 461.87f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 26.83f;
}

namespace figmaNode1_483 {
    constexpr float  xPx  = 518.0f;
    constexpr float  yPx  = 439.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 73.0f;
}

namespace figmaNode1_484 {
    constexpr float  xPx  = 524.0f;
    constexpr float  yPx  = 452.63f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 47.93f;
}

namespace figmaNode1_485 {
    constexpr float  xPx  = 529.0f;
    constexpr float  yPx  = 440.76f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 71.24f;
}

namespace figmaNode1_486 {
    constexpr float  xPx  = 535.0f;
    constexpr float  yPx  = 467.58f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 17.59f;
}

namespace figmaNode1_487 {
    constexpr float  xPx  = 542.0f;
    constexpr float  yPx  = 460.11f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 32.54f;
}

namespace figmaNode1_488 {
    constexpr float  xPx  = 547.0f;
    constexpr float  yPx  = 442.96f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 66.84f;
}

namespace figmaNode1_489 {
    constexpr float  xPx  = 553.0f;
    constexpr float  yPx  = 457.91f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 34.74f;
}

namespace figmaNode1_490 {
    constexpr float  xPx  = 559.0f;
    constexpr float  yPx  = 440.76f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 71.24f;
}

namespace figmaNode1_491 {
    constexpr float  xPx  = 564.0f;
    constexpr float  yPx  = 440.76f;
    constexpr float  widthPx  = 6.0f;
    constexpr float heightPx = 71.24f;
}

namespace figmaNode1_492 {
    constexpr float  xPx  = 571.0f;
    constexpr float  yPx  = 452.63f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 47.93f;
}

namespace figmaNode1_493 {
    constexpr float  xPx  = 577.0f;
    constexpr float  yPx  = 448.67f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 55.85f;
}

namespace figmaNode1_494 {
    constexpr float  xPx  = 583.0f;
    constexpr float  yPx  = 452.63f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 44.42f;
}

namespace figmaNode1_495 {
    constexpr float  xPx  = 588.0f;
    constexpr float  yPx  = 452.63f;
    constexpr float  widthPx  = 6.0f;
    constexpr float heightPx = 44.42f;
}

namespace figmaNode1_496 {
    constexpr float  xPx  = 595.0f;
    constexpr float  yPx  = 457.91f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 34.74f;
}

namespace figmaNode1_497 {
    constexpr float  xPx  = 601.0f;
    constexpr float  yPx  = 467.58f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 17.59f;
}

namespace figmaNode1_498 {
    constexpr float  xPx  = 606.0f;
    constexpr float  yPx  = 461.87f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 30.78f;
}

namespace figmaNode1_499 {
    constexpr float  xPx  = 612.0f;
    constexpr float  yPx  = 457.91f;
    constexpr float  widthPx  = 6.0f;
    constexpr float heightPx = 34.74f;
}

namespace figmaNode1_500 {
    constexpr float  xPx  = 619.0f;
    constexpr float  yPx  = 440.76f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 71.24f;
}

namespace figmaNode1_501 {
    constexpr float  xPx  = 624.0f;
    constexpr float  yPx  = 445.16f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 64.64f;
}

namespace figmaNode1_502 {
    constexpr float  xPx  = 630.0f;
    constexpr float  yPx  = 452.63f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 44.42f;
}

namespace figmaNode1_503 {
    constexpr float  xPx  = 636.0f;
    constexpr float  yPx  = 460.11f;
    constexpr float  widthPx  = 6.0f;
    constexpr float heightPx = 32.54f;
}

namespace figmaNode1_504 {
    constexpr float  xPx  = 643.0f;
    constexpr float  yPx  = 452.63f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 47.93f;
}

namespace figmaNode1_505 {
    constexpr float  xPx  = 648.0f;
    constexpr float  yPx  = 452.63f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 47.93f;
}

namespace figmaNode1_506 {
    constexpr float  xPx  = 654.0f;
    constexpr float  yPx  = 445.16f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 64.64f;
}

namespace figmaNode1_507 {
    constexpr float  xPx  = 660.0f;
    constexpr float  yPx  = 452.63f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 47.93f;
}

namespace figmaNode1_508 {
    constexpr float  xPx  = 665.0f;
    constexpr float  yPx  = 461.87f;
    constexpr float  widthPx  = 6.0f;
    constexpr float heightPx = 26.83f;
}

namespace figmaNode1_509 {
    constexpr float  xPx  = 672.0f;
    constexpr float  yPx  = 471.54f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 11.87f;
}

namespace figmaNode1_510 {
    constexpr float  xPx  = 678.0f;
    constexpr float  yPx  = 452.63f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 44.42f;
}

namespace figmaNode1_511 {
    constexpr float  xPx  = 683.0f;
    constexpr float  yPx  = 440.76f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 71.24f;
}

namespace figmaNode1_512 {
    constexpr float  xPx  = 689.0f;
    constexpr float  yPx  = 450.43f;
    constexpr float  widthPx  = 6.0f;
    constexpr float heightPx = 51.89f;
}

namespace figmaNode1_513 {
    constexpr float  xPx  = 696.0f;
    constexpr float  yPx  = 452.63f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 47.93f;
}

namespace figmaNode1_514 {
    constexpr float  xPx  = 702.0f;
    constexpr float  yPx  = 442.96f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 66.84f;
}

namespace figmaNode1_515 {
    constexpr float  xPx  = 707.0f;
    constexpr float  yPx  = 469.78f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 13.63f;
}

namespace figmaNode1_516 {
    constexpr float  xPx  = 713.0f;
    constexpr float  yPx  = 442.96f;
    constexpr float  widthPx  = 6.0f;
    constexpr float heightPx = 66.84f;
}

namespace figmaNode1_517 {
    constexpr float  xPx  = 720.0f;
    constexpr float  yPx  = 445.16f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 64.64f;
}

namespace figmaNode1_518 {
    constexpr float  xPx  = 725.0f;
    constexpr float  yPx  = 461.87f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 30.78f;
}

namespace figmaNode1_519 {
    constexpr float  xPx  = 731.0f;
    constexpr float  yPx  = 445.16f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 64.64f;
}

namespace figmaNode1_520 {
    constexpr float  xPx  = 737.0f;
    constexpr float  yPx  = 452.63f;
    constexpr float  widthPx  = 6.0f;
    constexpr float heightPx = 47.93f;
}

namespace figmaNode1_521 {
    constexpr float  xPx  = 743.0f;
    constexpr float  yPx  = 445.16f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 61.13f;
}

namespace figmaNode1_522 {
    constexpr float  xPx  = 749.0f;
    constexpr float  yPx  = 471.54f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 11.87f;
}

namespace figmaNode1_523 {
    constexpr float  xPx  = 755.0f;
    constexpr float  yPx  = 452.63f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 47.93f;
}

namespace figmaNode1_524 {
    constexpr float  xPx  = 761.0f;
    constexpr float  yPx  = 469.78f;
    constexpr float  widthPx  = 6.0f;
    constexpr float heightPx = 13.63f;
}

namespace figmaNode1_525 {
    constexpr float  xPx  = 767.0f;
    constexpr float  yPx  = 452.63f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 47.93f;
}

namespace figmaNode1_526 {
    constexpr float  xPx  = 773.0f;
    constexpr float  yPx  = 452.63f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 47.93f;
}

namespace figmaNode1_527 {
    constexpr float  xPx  = 779.0f;
    constexpr float  yPx  = 457.91f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 34.74f;
}

namespace figmaNode1_528 {
    constexpr float  xPx  = 784.0f;
    constexpr float  yPx  = 466.27f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 21.11f;
}

namespace figmaNode1_529 {
    constexpr float  xPx  = 791.0f;
    constexpr float  yPx  = 452.63f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 47.93f;
}

namespace figmaNode1_530 {
    constexpr float  xPx  = 797.0f;
    constexpr float  yPx  = 469.78f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 13.63f;
}

namespace figmaNode1_531 {
    constexpr float  xPx  = 802.0f;
    constexpr float  yPx  = 461.87f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 26.83f;
}

namespace figmaNode1_532 {
    constexpr float  xPx  = 808.0f;
    constexpr float  yPx  = 442.96f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 66.84f;
}

namespace figmaNode1_533 {
    constexpr float  xPx  = 815.0f;
    constexpr float  yPx  = 467.58f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 17.59f;
}

namespace figmaNode1_534 {
    constexpr float  xPx  = 821.0f;
    constexpr float  yPx  = 469.78f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 13.63f;
}

namespace figmaNode1_535 {
    constexpr float  xPx  = 826.0f;
    constexpr float  yPx  = 445.16f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 64.64f;
}

namespace figmaNode1_536 {
    constexpr float  xPx  = 832.0f;
    constexpr float  yPx  = 461.87f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 26.83f;
}

namespace figmaNode1_537 {
    constexpr float  xPx  = 838.0f;
    constexpr float  yPx  = 452.63f;
    constexpr float  widthPx  = 6.0f;
    constexpr float heightPx = 47.93f;
}

namespace figmaNode1_538 {
    constexpr float  xPx  = 844.0f;
    constexpr float  yPx  = 460.11f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 32.54f;
}

namespace figmaNode1_539 {
    constexpr float  xPx  = 850.0f;
    constexpr float  yPx  = 471.54f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 11.87f;
}

namespace figmaNode1_540 {
    constexpr float  xPx  = 856.0f;
    constexpr float  yPx  = 466.27f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 21.11f;
}

namespace figmaNode1_541 {
    constexpr float  xPx  = 861.0f;
    constexpr float  yPx  = 471.54f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 11.87f;
}

namespace figmaNode1_542 {
    constexpr float  xPx  = 868.0f;
    constexpr float  yPx  = 457.91f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 34.74f;
}

namespace figmaNode1_543 {
    constexpr float  xPx  = 874.0f;
    constexpr float  yPx  = 452.63f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 47.93f;
}

namespace figmaNode1_544 {
    constexpr float  xPx  = 880.0f;
    constexpr float  yPx  = 445.16f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 61.13f;
}

namespace figmaNode1_545 {
    constexpr float  xPx  = 885.0f;
    constexpr float  yPx  = 448.67f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 55.85f;
}

namespace figmaNode1_546 {
    constexpr float  xPx  = 892.0f;
    constexpr float  yPx  = 442.96f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 66.84f;
}

namespace figmaNode1_547 {
    constexpr float  xPx  = 898.0f;
    constexpr float  yPx  = 469.78f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 13.63f;
}

namespace figmaNode1_548 {
    constexpr float  xPx  = 903.0f;
    constexpr float  yPx  = 466.27f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 21.11f;
}

namespace figmaNode1_549 {
    constexpr float  xPx  = 909.0f;
    constexpr float  yPx  = 466.27f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 21.11f;
}

namespace figmaNode1_550 {
    constexpr float  xPx  = 916.0f;
    constexpr float  yPx  = 461.87f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 30.78f;
}

namespace figmaNode1_551 {
    constexpr float  xPx  = 921.0f;
    constexpr float  yPx  = 439.0f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 73.0f;
}

namespace figmaNode1_552 {
    constexpr float  xPx  = 927.0f;
    constexpr float  yPx  = 467.58f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 17.59f;
}

namespace figmaNode1_553 {
    constexpr float  xPx  = 933.0f;
    constexpr float  yPx  = 461.87f;
    constexpr float  widthPx  = 6.0f;
    constexpr float heightPx = 30.78f;
}

namespace figmaNode1_554 {
    constexpr float  xPx  = 941.0f;
    constexpr float  yPx  = 469.78f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 13.63f;
}

namespace figmaNode1_555 {
    constexpr float  xPx  = 946.0f;
    constexpr float  yPx  = 452.63f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 44.42f;
}

namespace figmaNode1_556 {
    constexpr float  xPx  = 952.0f;
    constexpr float  yPx  = 467.58f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 17.59f;
}

namespace figmaNode1_557 {
    constexpr float  xPx  = 958.0f;
    constexpr float  yPx  = 452.63f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 47.93f;
}

namespace figmaNode1_558 {
    constexpr float  xPx  = 963.0f;
    constexpr float  yPx  = 448.67f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 55.85f;
}

namespace figmaNode1_559 {
    constexpr float  xPx  = 970.0f;
    constexpr float  yPx  = 467.58f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 17.59f;
}

namespace figmaNode1_560 {
    constexpr float  xPx  = 976.0f;
    constexpr float  yPx  = 461.87f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 30.78f;
}

namespace figmaNode1_561 {
    constexpr float  xPx  = 981.0f;
    constexpr float  yPx  = 461.87f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 26.83f;
}

namespace figmaNode1_562 {
    constexpr float  xPx  = 987.0f;
    constexpr float  yPx  = 457.91f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 34.74f;
}

namespace figmaNode1_563 {
    constexpr float  xPx  = 994.0f;
    constexpr float  yPx  = 461.87f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 26.83f;
}

namespace figmaNode1_564 {
    constexpr float  xPx  = 1000.0f;
    constexpr float  yPx  = 457.91f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 34.74f;
}

namespace figmaNode1_565 {
    constexpr float  xPx  = 1005.0f;
    constexpr float  yPx  = 445.16f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 61.13f;
}

namespace figmaNode1_566 {
    constexpr float  xPx  = 1011.0f;
    constexpr float  yPx  = 445.16f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 64.64f;
}

namespace figmaNode1_567 {
    constexpr float  xPx  = 1018.0f;
    constexpr float  yPx  = 448.67f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 55.85f;
}

namespace figmaNode1_568 {
    constexpr float  xPx  = 1023.0f;
    constexpr float  yPx  = 460.11f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 32.54f;
}

namespace figmaNode1_569 {
    constexpr float  xPx  = 1029.0f;
    constexpr float  yPx  = 452.63f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 44.42f;
}

namespace figmaNode1_570 {
    constexpr float  xPx  = 1035.0f;
    constexpr float  yPx  = 450.43f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 51.89f;
}

namespace figmaNode1_571 {
    constexpr float  xPx  = 1040.0f;
    constexpr float  yPx  = 442.96f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 66.84f;
}

namespace figmaNode1_572 {
    constexpr float  xPx  = 1047.0f;
    constexpr float  yPx  = 445.16f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 64.64f;
}

namespace figmaNode1_573 {
    constexpr float  xPx  = 1053.0f;
    constexpr float  yPx  = 460.11f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 32.54f;
}

namespace figmaNode1_574 {
    constexpr float  xPx  = 1059.0f;
    constexpr float  yPx  = 445.16f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 61.13f;
}

namespace figmaNode1_575 {
    constexpr float  xPx  = 1064.0f;
    constexpr float  yPx  = 460.11f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 32.54f;
}

namespace figmaNode1_576 {
    constexpr float  xPx  = 1071.0f;
    constexpr float  yPx  = 460.11f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 32.54f;
}

namespace figmaNode1_577 {
    constexpr float  xPx  = 1077.0f;
    constexpr float  yPx  = 450.43f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 51.89f;
}

namespace figmaNode1_578 {
    constexpr float  xPx  = 1082.0f;
    constexpr float  yPx  = 467.58f;
    constexpr float  widthPx  = 5.0f;
    constexpr float heightPx = 17.59f;
}

// Regras do layout responsivo - Full hibrido + Compact.
namespace responsive {
    namespace reference {
        constexpr int  widthPx  = 1452;
        constexpr int  heightPx = 813;
    }
    namespace scale {
        constexpr int thresholdWidthPx  = 1280;
        constexpr int thresholdHeightPx = 768;
        constexpr float minScale = 0.75f;
    }
    namespace full {
        constexpr float waveHeightFraction = 0.168511685117f;
        constexpr float decksHeightFraction = 0.29766297663f;
        constexpr int mixerWidthPx = 109;
        constexpr int columnGapPx = 1;
        constexpr int treeWidthPx = 249;
        constexpr int treeWidthPxNarrow = 200;
        constexpr int treeWidthThresholdPx = 1200;
        constexpr int minWaveHeightPx = 100;
        constexpr int minDecksHeightPx = 200;
        constexpr int minLibraryHeightPx = 180;
    }
    namespace compact {
        constexpr int barHeightPx = 44;
        constexpr int statusHeightPx = 28;
        constexpr int headerHeightPx = 44;
        constexpr int browseRows = 9;
        constexpr int categoryColumnWidthPx = 190;
        constexpr float topbarHeightFraction = 0.053333333333f;
        constexpr float statusHeightFraction = 0.050833333333f;
        constexpr int minWavesHeightPx = 120;
        constexpr float fxBandHeightFraction = 0.070833333333f;
        constexpr float footerHeightFraction = 0.25f;
        constexpr float infoBlockWidthFraction = 0.121875f;
        constexpr float fxColumnWidthFraction = 0.127083333333f;
    }
}

// Geometria de referencia — saida exacta do gerador.
// O motor (ResponsiveLayout.h) tem de a reproduzir ao pixel.
namespace responsiveSpec {
    namespace sfull_1452x813 {
        constexpr int  widthPx  = 1452;
        constexpr int  heightPx = 813;
        constexpr float scale = 1.0f;
        namespace bigwaveforms {
            constexpr int xPx = 0;
            constexpr int yPx = 0;
            constexpr int widthPx = 1452;
            constexpr int heightPx = 137;
        }
        namespace decksAndMixer {
            constexpr int xPx = 0;
            constexpr int yPx = 137;
            constexpr int widthPx = 1452;
            constexpr int heightPx = 242;
        }
        namespace library {
            constexpr int xPx = 0;
            constexpr int yPx = 379;
            constexpr int widthPx = 1452;
            constexpr int heightPx = 434;
        }
    }
    namespace sfull_1280x768 {
        constexpr int  widthPx  = 1280;
        constexpr int  heightPx = 768;
        constexpr float scale = 1.0f;
        namespace bigwaveforms {
            constexpr int xPx = 0;
            constexpr int yPx = 0;
            constexpr int widthPx = 1280;
            constexpr int heightPx = 129;
        }
        namespace decksAndMixer {
            constexpr int xPx = 0;
            constexpr int yPx = 129;
            constexpr int widthPx = 1280;
            constexpr int heightPx = 229;
        }
        namespace library {
            constexpr int xPx = 0;
            constexpr int yPx = 358;
            constexpr int widthPx = 1280;
            constexpr int heightPx = 410;
        }
    }
    namespace sfull_1024x600 {
        constexpr int  widthPx  = 1024;
        constexpr int  heightPx = 600;
        constexpr float scale = 0.78125f;
        namespace bigwaveforms {
            constexpr int xPx = 0;
            constexpr int yPx = 0;
            constexpr int widthPx = 1024;
            constexpr int heightPx = 101;
        }
        namespace decksAndMixer {
            constexpr int xPx = 0;
            constexpr int yPx = 101;
            constexpr int widthPx = 1024;
            constexpr int heightPx = 200;
        }
        namespace library {
            constexpr int xPx = 0;
            constexpr int yPx = 301;
            constexpr int widthPx = 1024;
            constexpr int heightPx = 299;
        }
    }
    namespace scompact_1452x813_performance {
        constexpr int  widthPx  = 1452;
        constexpr int  heightPx = 813;
        constexpr float scale = 1.0f;
        namespace modebar {
            constexpr int xPx = 0;
            constexpr int yPx = 0;
            constexpr int widthPx = 1452;
            constexpr int heightPx = 43;
        }
        namespace statusbar {
            constexpr int xPx = 0;
            constexpr int yPx = 43;
            constexpr int widthPx = 1452;
            constexpr int heightPx = 41;
        }
        namespace bigwaveforms {
            constexpr int xPx = 0;
            constexpr int yPx = 84;
            constexpr int widthPx = 1452;
            constexpr int heightPx = 468;
        }
        namespace fxcolumn {
            constexpr int xPx = 1267;
            constexpr int yPx = 84;
            constexpr int widthPx = 185;
            constexpr int heightPx = 468;
        }
        namespace fxband {
            constexpr int xPx = 0;
            constexpr int yPx = 552;
            constexpr int widthPx = 1452;
            constexpr int heightPx = 58;
        }
        namespace deckfooter {
            constexpr int xPx = 0;
            constexpr int yPx = 610;
            constexpr int widthPx = 1452;
            constexpr int heightPx = 203;
        }
    }
    namespace scompact_1452x813_browse {
        constexpr int  widthPx  = 1452;
        constexpr int  heightPx = 813;
        constexpr float scale = 1.0f;
        namespace modebar {
            constexpr int xPx = 0;
            constexpr int yPx = 0;
            constexpr int widthPx = 1452;
            constexpr int heightPx = 43;
        }
        namespace statusbar {
            constexpr int xPx = 0;
            constexpr int yPx = 43;
            constexpr int widthPx = 1452;
            constexpr int heightPx = 41;
        }
        namespace bigwaveforms {
            constexpr int xPx = 0;
            constexpr int yPx = 84;
            constexpr int widthPx = 1452;
            constexpr int heightPx = 468;
        }
        namespace fxcolumn {
            constexpr int xPx = 1267;
            constexpr int yPx = 84;
            constexpr int widthPx = 185;
            constexpr int heightPx = 468;
        }
        namespace fxband {
            constexpr int xPx = 0;
            constexpr int yPx = 552;
            constexpr int widthPx = 1452;
            constexpr int heightPx = 58;
        }
        namespace deckfooter {
            constexpr int xPx = 0;
            constexpr int yPx = 610;
            constexpr int widthPx = 1452;
            constexpr int heightPx = 203;
        }
        namespace browseOverlay {
            constexpr int xPx = 0;
            constexpr int yPx = 610;
            constexpr int widthPx = 1452;
            constexpr int heightPx = 203;
        }
    }
    namespace scompact_1024x600_performance {
        constexpr int  widthPx  = 1024;
        constexpr int  heightPx = 600;
        constexpr float scale = 0.78125f;
        namespace modebar {
            constexpr int xPx = 0;
            constexpr int yPx = 0;
            constexpr int widthPx = 1024;
            constexpr int heightPx = 36;
        }
        namespace statusbar {
            constexpr int xPx = 0;
            constexpr int yPx = 36;
            constexpr int widthPx = 1024;
            constexpr int heightPx = 24;
        }
        namespace bigwaveforms {
            constexpr int xPx = 0;
            constexpr int yPx = 60;
            constexpr int widthPx = 1024;
            constexpr int heightPx = 334;
        }
        namespace fxcolumn {
            constexpr int xPx = 894;
            constexpr int yPx = 60;
            constexpr int widthPx = 130;
            constexpr int heightPx = 334;
        }
        namespace fxband {
            constexpr int xPx = 0;
            constexpr int yPx = 394;
            constexpr int widthPx = 1024;
            constexpr int heightPx = 56;
        }
        namespace deckfooter {
            constexpr int xPx = 0;
            constexpr int yPx = 450;
            constexpr int widthPx = 1024;
            constexpr int heightPx = 150;
        }
    }
}
} // namespace compact
} // namespace layout
} // namespace djdeck

#endif // DJDECK_LAYOUT_CONFIG_COMPACT_HPP

#include <catch2/catch_test_macros.hpp>

#include "CamelotKeyComponent.h"
#include "DeckHeaderComponent.h"
#include "MockColors.h"

#include <juce_gui_basics/juce_gui_basics.h>

// ============================================================================
// Fase 4 da migracao do layout desktop: Module_Display no padrao do sandbox
// (flexbox_juce/Source/components/DisplayComponent, mock 07 v0.4).
//
// Geometria: linha [identity 53 fixo | content flex | buttons 96 fixo];
// fundo mock::displayBackground + separador de 1px em baixo; capa 31x31 com
// ponto; titulo 16 bold + line2 [artista 13] sp [bpm 16 mono tom] sp [tempos 11 mono]
// sp(0.7); coluna de botoes com BEAT SYNC (cima) e GRID + MASTER (baixo).
//
// Os casos antigamente ancorados nas coordenadas figmaNode* do layout velho
// (comparacao pixel-a-pixel com imagens esperadas) foram substituidos por
// gates estruturais + de paleta: a geometria do display e inteira (px reais
// do mock), logo os testes fixam posicoes e cores, nao imagens renderizadas.
// ============================================================================

namespace
{
    constexpr int kDeckWidth = 673;
    constexpr int kDeckHeight = 40;   // mock 07: display 40px

    juce::Image renderHeader (int deckNumber)
    {
        juce::Image image (juce::Image::ARGB, kDeckWidth, kDeckHeight, true);

        DeckHeaderComponent header (deckNumber, deckNumber == 2);
        header.setSize (kDeckWidth, kDeckHeight);
        header.setTrackTitle ("It's My Life (radio edit)");
        header.setTrackArtist ("Dr. Alban");
        header.setBpm (170.83);
        header.setTimes (4.8, 235.9, 240.8);
        header.setKey ("A");
        header.setRawKey ("8A");

        juce::Graphics graphics (image);
        header.paint (graphics);
        return image;
    }

    bool nearColour (juce::Colour got, juce::Colour want, int tol = 10)
    {
        return std::abs (got.getRed()   - want.getRed())   <= tol
            && std::abs (got.getGreen() - want.getGreen()) <= tol
            && std::abs (got.getBlue()  - want.getBlue())  <= tol;
    }

    // Algum pixel da area difere do fundo (ha conteudo visivel la).
    bool hasContentOver (const juce::Image& img,
                         const juce::Rectangle<int>& area,
                         juce::Colour background)
    {
        for (int y = area.getY(); y < area.getBottom(); ++y)
            for (int x = area.getX(); x < area.getRight(); ++x)
                if (! nearColour (img.getPixelAt (x, y), background))
                    return true;
        return false;
    }

    juce::TextButton* findButton (DeckHeaderComponent& header, const juce::String& text)
    {
        for (auto* child : header.getChildren())
            if (auto* button = dynamic_cast<juce::TextButton*> (child))
                if (button->getButtonText() == text)
                    return button;
        return nullptr;
    }
} // namespace

TEST_CASE ("Display mock 07: fundo, separador e identity (nº + capa 31x31 + ponto)",
           "[DeckHeader][mock07]")
{
    const auto img = renderHeader (1);

    // Fundo do display + hairline em baixo.
    CHECK (nearColour (img.getPixelAt (300, 20), mock::displayBackground));
    CHECK (nearColour (img.getPixelAt (5, kDeckHeight - 1), mock::separator));

    // Capa teal 31x31 em (15, coverY=4) e ponto escuro no centro.
    CHECK (nearColour (img.getPixelAt (20, 10), mock::coverTeal));
    CHECK (nearColour (img.getPixelAt (30, 19), mock::coverDot));

    // Numero do deck pintado em branco no topo (larg 15).
    CHECK (hasContentOver (img, { 0, 3, 15, 14 }, mock::displayBackground));
}

TEST_CASE ("Display mock 07: content (titulo + line2) sobre o fundo do display",
           "[DeckHeader][mock07]")
{
    const auto img = renderHeader (1);

    // Bloco de 2 linhas centrado: (40-38)/2 = 1; titulo em y 1..20, line2
    // em y 21..38, a partir de x=53 (identity fixa).
    CHECK (hasContentOver (img, { 53, 1, kDeckWidth - 53 - 96, 20 },
                           mock::displayBackground));
    CHECK (hasContentOver (img, { 53, 21, kDeckWidth - 53 - 96, 18 },
                           mock::displayBackground));
}

TEST_CASE ("Display mock 07: coluna de botoes 96 com BEAT SYNC e MASTER",
           "[DeckHeader][mock07]")
{
    DeckHeaderComponent header (1, false);
    header.setSize (kDeckWidth, kDeckHeight);   // dispara resized()

    auto* sync = findButton (header, "BEAT SYNC");
    auto* master = findButton (header, "MASTER");
    REQUIRE (sync != nullptr);
    REQUIRE (master != nullptr);

    // btnArea = coluna (577,0,96,40) com padding 6/4/2/2 = (583,2,86,36);
    // rows de 17 com gap 2: BEAT SYNC (583,2,86,17); MASTER (627,21,42,17).
    CHECK (sync->getBounds() == juce::Rectangle<int> (583, 2, 86, 17));
    CHECK (master->getBounds() == juce::Rectangle<int> (627, 21, 42, 17));
    CHECK (sync->getBounds().getRight() == kDeckWidth - 4);
    CHECK (sync->getBounds().getBottom() <= master->getBounds().getY());
}

TEST_CASE ("Display mock 07: a chave exibida e sempre Camelot",
           "[DeckHeader][key]")
{
    DeckHeaderComponent header (1, false);

    // Raw key Camelot passa sem conversao.
    header.setKey ("A");
    header.setRawKey ("8A");
    CHECK (header.getKeyDisplayText() == "8A");

    // Chave classica converte pela mesma tabela do CamelotKeyComponent.
    int number = 0;
    char letter = ' ';
    REQUIRE (CamelotKeyComponent::musicalKeyToCamelot ("E m", number, letter));
    header.setKey ("E m");
    CHECK (header.getKeyDisplayText()
           == juce::String (number) + juce::String::charToString (letter));
}
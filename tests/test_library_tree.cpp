#include <catch2/catch_test_macros.hpp>

#include "LibraryTreeModel.h"

// Regressao: Rectangle::removeFromLeft devolve a FAIXA REMOVIDA, nao o
// restante. O texto do no tem de ser desenhado no restante; caso contrario
// cai num rect de ~12px sobre o icone e a arvore aparece sem rotulos.
TEST_CASE ("paintItem desenha o rotulo a direita do icone", "[Tree][regressao]")
{
    LibraryTreeModel node (juce::String ("Collection"),
                           LibraryTreeModel::NodeType::collection);

    constexpr int width  = 240;
    constexpr int height = 24;
    juce::Image image (juce::Image::ARGB, width, height, true);
    {
        juce::Graphics g (image);
        g.fillAll (juce::Colours::black);
        node.paintItem (g, width, height);
    }   // Graphics destruido — liberta qualquer contexto em buffer

    // O trecho a partir de x=20 so pode conter o texto (o icone ocupa 0..10).
    int brightPixels = 0;
    for (int y = 0; y < height; ++y)
        for (int x = 20; x < 200; ++x)
        {
            const auto p = image.getPixelAt (x, y);
            if (p.getRed() + p.getGreen() + p.getBlue() > 120)
                ++brightPixels;
        }

    REQUIRE (brightPixels > 20);
}

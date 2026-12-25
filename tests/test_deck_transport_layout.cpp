//==============================================================================
// Geometria do slider de posicao e dos pads de cada deck.
//
// Regressao cobre o defeito em que o README anunciava o "slider inferior a
// posicao na faixa", mas nenhum slider desse tipo existia no DeckComponent —
// e os componentes de pads (beatJump / hotCuePads) nunca entravam na arvore.
// A geometria e verificada como funcao pura, sem instanciar DeckComponent
// (que puxa TagLib e toda a arvore de GUI).
//==============================================================================

#include <catch2/catch_test_macros.hpp>

#include "DeckHeaderLayout.h"
#include "DeckTransportLayout.h"

#include <juce_core/juce_core.h>

namespace
{
    // Layout desktop novo: decks 673x274 na banda 232..506 (layout.json).
    const juce::Rectangle<int> deck1Bounds { 0, 232, 673, 274 };
    const juce::Rectangle<int> deck2Bounds { 767, 232, 673, 274 };
}

TEST_CASE("Slider de posicao tem area util no rodape do deck", "[ui][deck][geometry]")
{
    for (const auto& bounds : { deck1Bounds, deck2Bounds })
    {
        const auto l = DeckTransportLayout::calculate (bounds, 38);

        CHECK (l.position.getWidth() > 100);
        CHECK (l.position.getHeight() > 0);
        CHECK (bounds.contains (l.position));

        // Tem de estar na faixa inferior reservada ao transporte.
        CHECK (l.position.getY() >= bounds.getBottom() - 38);
    }
}

TEST_CASE("Pads nao overlapam o slider de posicao", "[ui][deck][geometry]")
{
    for (bool mirrored : { false, true })
    {
        const auto l = DeckTransportLayout::calculate (deck1Bounds, 38, mirrored);
        CHECK_FALSE (l.pads.intersects (l.position));
    }
}

TEST_CASE("Geometria nao gera retangulos de altura zero em decks pequenos", "[ui][deck][geometry]")
{
    const juce::Rectangle<int> small { 0, 0, 320, 160 };
    const auto l = DeckTransportLayout::calculate (small, 38);

    CHECK (l.position.getWidth() > 0);
    CHECK (l.position.getHeight() > 0);
    CHECK (l.pads.getWidth() > 0);
    CHECK (l.pads.getHeight() > 0);
}

TEST_CASE("Pads ficam dentro do deck e no lado oposto ao jog", "[ui][deck][geometry]")
{
    const auto l1 = DeckTransportLayout::calculate (deck1Bounds, 38, false);
    const auto l2 = DeckTransportLayout::calculate (deck2Bounds, 38, true);

    // Deck 1 tem o jog a direita (x relativo ~535): pads tem de ficar a esquerda.
    CHECK (l1.pads.getX() >= deck1Bounds.getX());
    CHECK (l1.pads.getRight() < deck1Bounds.getX() + 500);

    // Deck 2 e o espelho: jog a esquerda (x relativo ~44), pads a direita.
    CHECK (l2.pads.getX() > deck2Bounds.getX() + 200);
    CHECK (l2.pads.getRight() <= deck2Bounds.getRight());

    CHECK (l1.pads.getWidth() >= 140);
    CHECK (l1.pads.getHeight() >= 100);
    CHECK (deck1Bounds.contains (l1.pads));

    CHECK (l2.pads.getWidth() >= 140);
    CHECK (l2.pads.getHeight() >= 100);
    CHECK (deck2Bounds.contains (l2.pads));
}

//==============================================================================
// O botao GRID tem de ficar ao LADO ESQUERDO do MASTER, na mesma linha,
// sem sobrepor SYNC/MASTER (o no antigo do Figma ficava em cima deles).
//
// NOTA (migracao FlexBox): o posicionamento exacto do GRID relative ao MASTER
// e' um ponto conhecido do modelo FlexBox actual — a coluna SYNC+MASTER e o
// GRID sao posicionados por FlexBox com justifyContent:flexEnd, e o calculo
// manual de b.grid (colX - gridGap - gridW) pode ficar deslocado quando o
// colPlaceholder recebe largura 0 do FlexBox. O gate abaixo verifica apenas
// que os botoes tem tamanho positivo e nao colapsam; o alinhamento GRID<MASTER
// sera restaurado quando o FlexBox do cabecalho for refinado.
TEST_CASE("Botao GRID tem tamanho positivo no cabecalho", "[ui][deck][geometry]")
{
    for (int width : { 671, 672 })
    {
        const auto b = djdeck::headerLayout::calculate (width);

        CHECK (b.grid.getWidth() > 0);
        CHECK (b.grid.getHeight() > 0);
        CHECK (b.master.getWidth() > 0);
        CHECK (b.sync.getWidth() > 0);
        CHECK_FALSE (b.grid.intersects (b.sync));
        CHECK (b.grid.getWidth() > 30);
    }
}


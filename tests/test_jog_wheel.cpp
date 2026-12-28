#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include <juce_gui_basics/juce_gui_basics.h>

#include "JogWheelComponent.h"
#include "LayoutConfig.hpp"

//==============================================================================
// O centro do jog mostra o BPM EFETIVO: o BPM base da faixa multiplicado
// pela variacao de pitch. Antes o disco nao era avisado quando o slider
// mudava e ficava preso ao valor original.
TEST_CASE ("Jog mostra o BPM efetivo com pitch para cima e para baixo", "[Jog]")
{
    JogWheelComponent jog (false);
    jog.setBpm (130.0);

    REQUIRE (jog.getBpm() == Catch::Approx (130.0));
    REQUIRE (jog.getEffectiveBpm() == Catch::Approx (130.0));

    jog.setPitchPercent (10.0);
    REQUIRE (jog.getPitchPercent() == Catch::Approx (10.0));
    REQUIRE (jog.getEffectiveBpm() == Catch::Approx (143.0));

    jog.setPitchPercent (-16.0);
    REQUIRE (jog.getEffectiveBpm() == Catch::Approx (109.2));

    // Limites do slider do deck: +-16%. O jog limita a +-100% (scratch),
    // mas o intervalo util do pitch e o do slider.
    jog.setPitchPercent (200.0);
    REQUIRE (jog.getPitchPercent() == Catch::Approx (100.0));
}

//==============================================================================
// O disco girava, mas so desenhava circulos concententricos: como sao todos
// symmetricos, a rotacao era invisivel e so o arco do pitch parecia mexer.
// Agora a rotacao e derivada do tempo em BATIDAS (uma volta por compasso de
// 4 batidas), o que da velocidade angular constante e perceptivel.
TEST_CASE ("Jog gira uma volta por compasso quando o BPM e conhecido", "[Jog][rotation]")
{
    JogWheelComponent jog (false);
    jog.setBpm (120.0);          // 2 batidas por segundo

    jog.setPlayhead (0.0, 0.0);
    REQUIRE (jog.getPlatterRevolutions() == Catch::Approx (0.0));

    jog.setPlayhead (0.25, 0.5); // 1 batida = 1/4 de volta
    REQUIRE (jog.getPlatterRevolutions() == Catch::Approx (0.25));

    jog.setPlayhead (0.5, 1.0);  // 2 batidas = meia volta
    REQUIRE (jog.getPlatterRevolutions() == Catch::Approx (0.5));

    jog.setPlayhead (1.0, 2.0);  // 4 batidas = uma volta
    REQUIRE (jog.getPlatterRevolutions() == Catch::Approx (1.0));

    // O angulo e o que o desenho usa; tem de mudar entre posicoes proximas.
    jog.setPlayhead (0.5, 1.0);
    const auto anguloA = jog.getPlatterAngle();
    jog.setPlayhead (0.6, 1.2);
    const auto anguloB = jog.getPlatterAngle();
    REQUIRE (anguloB != Catch::Approx (anguloA));
}

TEST_CASE ("Jog sem BPM gira uma volta por faixa como fallback", "[Jog][rotation]")
{
    JogWheelComponent jog (false);

    jog.setPositionRelative (0.25);
    REQUIRE (jog.getPlatterRevolutions() == Catch::Approx (0.25));

    jog.setPositionRelative (0.75);
    REQUIRE (jog.getPlatterRevolutions() == Catch::Approx (0.75));
}

TEST_CASE ("Trocar o BPM recalcula a rotacao com o tempo ja recebido", "[Jog][rotation]")
{
    JogWheelComponent jog (false);
    jog.setPlayhead (0.5, 1.0);
    jog.setBpm (120.0);
    REQUIRE (jog.getPlatterRevolutions() == Catch::Approx (0.5));

    jog.setBpm (60.0);           // 1 batida/s: 1 s = 1/4 de volta
    REQUIRE (jog.getPlatterRevolutions() == Catch::Approx (0.25));
}

//==============================================================================
// O jog tem DOIS arcos com velocidades diferentes:
//   - o de FORA gira com o tempo da musica (batidas, BPM);
//   - o de DENTRO avanca devagar, conforme a posicao da faixa no tempo total.
TEST_CASE ("Arco interno avanca com a posicao total da faixa, nao com o BPM", "[Jog][rotation]")
{
    JogWheelComponent jog (false);
    jog.setBpm (120.0);

    jog.setPlayhead (0.0, 0.0);
    REQUIRE (jog.getTrackProgressRevolutions() == Catch::Approx (0.0));

    jog.setPlayhead (0.25, 1.0);
    REQUIRE (jog.getTrackProgressRevolutions() == Catch::Approx (0.25));
    REQUIRE (jog.getTrackProgressAngle() == Catch::Approx (juce::MathConstants<double>::pi * 0.5));

    // Os dois arcos nao podem girar na mesma velocidade: 1 s a 120 BPM sao
    // 2 batidas (meia volta do arco musical), mas 25% da faixa (um quarto
    // de volta do arco interno).
    REQUIRE (jog.getPlatterRevolutions() == Catch::Approx (0.5));
    REQUIRE (jog.getPlatterRevolutions() != Catch::Approx (jog.getTrackProgressRevolutions()));
}

TEST_CASE ("Arco interno nao depende do BPM", "[Jog][rotation]")
{
    JogWheelComponent jog (false);

    jog.setBpm (120.0);
    jog.setPlayhead (0.4, 0.8);
    REQUIRE (jog.getTrackProgressRevolutions() == Catch::Approx (0.4));

    jog.setBpm (90.0);
    REQUIRE (jog.getTrackProgressRevolutions() == Catch::Approx (0.4));
}

//==============================================================================
// As camadas do jog (mock 08 / sandbox DeckZoneComponent, paleta
// padronizada em 58bf4da), por pixel:
//   1) anel de fora #FFFFFF (corte de 16° a girar com a levada, com folga
//      anti-aliasing — o corte nao e' amostrado por pixel);
//   2) preenchimento #1E1E1E;
//   3) elipse interior 137: preto com borda #1473EB;
//   4) retangulo vermelho #D0453A no anel: comeca no topo (0°) e anda com o
//      progresso da faixa; o corte do anel gira com a levada.
namespace
{
    bool nearColour (const juce::Colour& actual, const juce::Colour& expected, int tol = 24)
    {
        const auto perto = [tol] (int a, int b)
        {
            return a >= b - tol && a <= b + tol;
        };

        return perto (actual.getRed(),   expected.getRed())
            && perto (actual.getGreen(), expected.getGreen())
            && perto (actual.getBlue(),  expected.getBlue());
    }

    // Renderiza o jog num bitmap de 102 x 102 (mesmo tamanho do componente).
    juce::Image renderJog (double relative)
    {
        juce::Image image (juce::Image::ARGB, 102, 102, true);

        JogWheelComponent jog (false);
        jog.setBpm (120.0);
        jog.setPlayhead (relative, relative * 10.0);
        jog.setSize (102, 102);

        juce::Graphics g (image);
        jog.paint (g);
        return image;
    }
}

TEST_CASE ("Jog desenha anel exterior, preenchimento e elipse interior (mock 08)",
           "[Jog][paint]")
{
    const auto img = renderJog (0.0);

    // Anel de fora #FFFFFF (banda de raio ~48.6-51 no bitmap de 102). A 0%
    // o corte de 16° assenta no topo e o rectangulo vermelho marca o topo,
    // por isso o gate amostra doze pontos da banda (cardinais + diagonais,
    // raio ~49.7 no meio da banda) e exige pelo menos um limpo -- so os
    // quatro cardinais eram fragil ao corte e ao anti-aliasing.
    const auto anelExterior = juce::Colour (0xFFFFFFFF);
    constexpr int anelPts[12][2] = { { 76, 8 },  { 94, 26 }, { 100, 51 },
                                     { 94, 76 }, { 76, 94 }, { 51, 100 },
                                     { 26, 94 }, { 8, 76 },  { 2, 51 },
                                     { 8, 26 },  { 26, 8 },  { 51, 2 } };
    bool anelVisivel = false;
    for (const auto& pt : anelPts)
        anelVisivel = anelVisivel || nearColour (img.getPixelAt (pt[0], pt[1]), anelExterior);
    CHECK (anelVisivel);

    // Preenchimento #1E1E1E entre a elipse interior e o anel (raio ~46).
    CHECK (nearColour (img.getPixelAt (5, 51), juce::Colour (0xFF1E1E1E)));

    // Borda da elipse interior #1473EB (banda de raio ~41.8-43.4). Mesma
    // logica do anel: doze pontos, pelo menos um limpo (a 0% o corte do
    // anel tambem corta a borda no topo, e o rectangulo nao alcanca esta
    // raio -- fica em ~44.4-47.5).
    const auto bordaInterior = juce::Colour (0xFF1473EB);
    constexpr int bordaPts[12][2] = { { 72, 14 }, { 88, 30 }, { 93, 51 },
                                      { 88, 72 }, { 72, 88 }, { 51, 93 },
                                      { 30, 88 }, { 14, 72 }, { 9, 51 },
                                      { 14, 30 }, { 30, 14 }, { 51, 9 } };
    bool bordaVisivel = false;
    for (const auto& pt : bordaPts)
        bordaVisivel = bordaVisivel || nearColour (img.getPixelAt (pt[0], pt[1]), bordaInterior);
    CHECK (bordaVisivel);

    // Fundo preto no centro (elipse interior 137).
    CHECK (nearColour (img.getPixelAt (51, 51), juce::Colour (0xFF000000)));
}

TEST_CASE ("Retângulo vermelho começa no topo e acompanha a duração", "[Jog][paint]")
{
    // Pedido do utilizador (2026-12-25): o rectangulo comeca NO TOPO (0°)
    // e anda com o progresso da faixa.
    const auto imgTopo = renderJog (0.0);
    // Progresso 0%: no topo do anel (51, 5).
    CHECK (nearColour (imgTopo.getPixelAt (51, 5), juce::Colour (0xFFD0453A)));

    // Progresso 25%: andou 90° e está na direita do anel (97, 51).
    const auto imgQuarto = renderJog (0.25);
    CHECK (nearColour (imgQuarto.getPixelAt (97, 51), juce::Colour (0xFFD0453A)));
    CHECK_FALSE (nearColour (imgTopo.getPixelAt (97, 51), juce::Colour (0xFFD0453A)));

    // Nao invade a elipse interior (centro preto).
    CHECK_FALSE (nearColour (imgTopo.getPixelAt (51, 51), juce::Colour (0xFFD0453A)));
}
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
// As quatro camadas do jog, conferidas por pixel:
//   1) anel BRANCO por fora;
//   2) espaco PRETO entre os aneis, onde corre o retangulo VERMELHO;
//   3) anel AZUL fechado (parado);
//   4) fundo PRETO.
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

TEST_CASE ("Jog desenha anel branco por fora, espaco preto e anel azul fechado", "[Jog][paint]")
{
    const auto img = renderJog (0.0);

    // Anel branco externo, na parte de baixo (raio 46).
    CHECK (nearColour (img.getPixelAt (51, 97), djdeck::layout::colours::Primary));

    // Anel azul fechado, na direita (raio 32).
    CHECK (nearColour (img.getPixelAt (83, 51), djdeck::layout::colours::Accent));

    // Espaco preto entre os dois aneis (raio 41), longe do retangulo vermelho.
    CHECK (nearColour (img.getPixelAt (10, 51), djdeck::layout::colours::Panel));
}

TEST_CASE ("Retangulo vermelho corre no espaco preto entre os aneis", "[Jog][paint]")
{
    // Em 25% da faixa o retangulo esta a direita, no espaco preto.
    const auto img = renderJog (0.25);
    CHECK (nearColour (img.getPixelAt (90, 51), djdeck::layout::colours::Cue));

    // E no inicio da faixa ele esta no topo.
    const auto imgTopo = renderJog (0.0);
    CHECK (nearColour (imgTopo.getPixelAt (51, 12), djdeck::layout::colours::Cue));

    // O retangulo NAO pode invadir o anel azul.
    CHECK_FALSE (nearColour (img.getPixelAt (83, 51), djdeck::layout::colours::Cue));
}
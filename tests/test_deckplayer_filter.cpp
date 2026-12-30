//==============================================================================
// Filtro bipolar do DeckPlayer:
//   -1.0 = passa-alta (corte 20 kHz), 0.0 = bypass, +1.0 = passa-baixa (corte 20 Hz).
// O knob do canal emite -1..+1; o player aplica o coeficiente no bloco de audio.
//==============================================================================

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include "DeckPlayer.h"

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_core/juce_core.h>

using Catch::Approx;

static juce::AudioFormatManager& formatManager()
{
    static juce::AudioFormatManager fm;
    static bool registered = false;
    if (!registered)
    {
        fm.registerBasicFormats();
        registered = true;
    }
    return fm;
}

TEST_CASE ("DeckPlayer::setFilterAmount / getFilterAmount - filtro bipolar",
           "[DeckPlayer][Filter]")
{
    DeckPlayer player(formatManager());

    // Neutro por omissao.
    REQUIRE (player.getFilterAmount() == Approx (0.0));

    // Passa-baixa (positivo).
    player.setFilterAmount (1.0);
    REQUIRE (player.getFilterAmount() == Approx (1.0));

    // Passa-alta (negativo).
    player.setFilterAmount (-1.0);
    REQUIRE (player.getFilterAmount() == Approx (-1.0));

    // Clamp fora de [-1, 1].
    player.setFilterAmount (5.0);
    REQUIRE (player.getFilterAmount() == Approx (1.0));

    player.setFilterAmount (-5.0);
    REQUIRE (player.getFilterAmount() == Approx (-1.0));

    // Volta ao neutro.
    player.setFilterAmount (0.0);
    REQUIRE (player.getFilterAmount() == Approx (0.0));
}

//==============================================================================
// Mapeamento valor do knob -> frequencia de corte (DeckPlayer::filterCutoffHz).
//
// Gate do bug dos "trancos": o mapeamento antigo era (1) LINEAR em Hz e
// (2) com o lado passa-alta INVERTIDO — corte ~20 kHz colado ao centro e
// 20 Hz na deflexao maxima, ou seja, o som sumia ao virar uma fracao de grao
// para a esquerda e voltava no fim do curso. As assercoes abaixo falham nas
// duas variantes erradas (controle negativo calibrado contra o comportamento
// antigo).
TEST_CASE ("DeckPlayer::filterCutoffHz - varrimento exponencial, direcao correta",
           "[DeckPlayer][Filter]")
{
    // Lado passa-baixa (amount >= 0): o corte DESCE de 20 kHz (centro)
    // para 20 Hz (+1). No centro tem de ficar quase transparente.
    REQUIRE (DeckPlayer::filterCutoffHz (0.0f)  == Approx (20000.0f));
    REQUIRE (DeckPlayer::filterCutoffHz (1.0f)  == Approx (20.0f));
    REQUIRE (DeckPlayer::filterCutoffHz (0.5f)  == Approx (632.46f).margin (1.0f));

    // Lado passa-alta (amount < 0): o corte SOBE de 20 Hz (centro) para
    // 20 kHz (-1). CONTROLE NEGATIVO: o mapeamento antigo invertido devolvia
    // 20 Hz em -1.0 e ~20 kHz em -0.001 — estas duas linhas pegam os dois.
    REQUIRE (DeckPlayer::filterCutoffHz (-1.0f) == Approx (20000.0f));
    REQUIRE (DeckPlayer::filterCutoffHz (-0.5f) == Approx (632.46f).margin (1.0f));

    // Quase transparente colado ao centro dos dois lados: a travessia do
    // zero (bypass -> outro lado) nao pode soltar pulso nenhum.
    REQUIRE (DeckPlayer::filterCutoffHz ( 0.001f) > 19000.0f);   // LP ~19,9 kHz
    REQUIRE (DeckPlayer::filterCutoffHz (-0.001f) < 21.0f);      // HP ~20,1 Hz

    // Varrimento GEOMETRICO: incrementos iguais do knob produzem razoes de
    // frequencia iguais (audicao logaritmica). Com o mapeamento linear isto
    // falha — a razao entre passos crescia com o curso.
    const auto r1 = DeckPlayer::filterCutoffHz (0.0f)  / DeckPlayer::filterCutoffHz (0.25f);
    const auto r2 = DeckPlayer::filterCutoffHz (0.25f) / DeckPlayer::filterCutoffHz (0.5f);
    const auto r3 = DeckPlayer::filterCutoffHz (0.5f)  / DeckPlayer::filterCutoffHz (0.75f);
    REQUIRE (r1 == Approx (r2).margin (0.01));
    REQUIRE (r2 == Approx (r3).margin (0.01));

    // Simetria: |amount| igual devolve o MESMO corte nos dois lados
    // (632 Hz a meio do curso, nos dois sentidos).
    REQUIRE (DeckPlayer::filterCutoffHz ( 0.5f) == Approx (DeckPlayer::filterCutoffHz (-0.5f)).margin (0.01f));

    // Monotonicidade: afasta-se do centro => o corte sai do "quase
    // transparente" em direcao ao extremo, dos dois lados.
    float prevLP = DeckPlayer::filterCutoffHz (0.0f);
    for (float a = 0.1f; a <= 1.0f; a += 0.1f)
    {
        const auto c = DeckPlayer::filterCutoffHz (a);
        REQUIRE (c < prevLP);   // LP: corte desce a cada passo
        prevLP = c;
    }
    // (Atencao: -0.0f cai no ramo LP porque -0.0 >= 0.0 e verdade — a
    // referencia do lado HP tem de ser um negativo minimo, nao -0.0.)
    float prevHP = DeckPlayer::filterCutoffHz (-0.001f);
    for (float a = -0.1f; a >= -1.0f; a -= 0.1f)
    {
        const auto c = DeckPlayer::filterCutoffHz (a);
        REQUIRE (c > prevHP);   // HP: corte sobe a cada passo
        prevHP = c;
    }

    // Clamp defensivo: valores fora de [-1, 1] (a GUI clampa, mas a funcao
    // e pura) nao podem sair da faixa 20 Hz..20 kHz nem dar NaN.
    for (float a : { -3.0f, -1.5f, 1.5f, 3.0f })
    {
        const auto c = DeckPlayer::filterCutoffHz (a);
        REQUIRE (c >= 20.0f);
        REQUIRE (c <= 20000.0f);
    }
}

//==============================================================================
// A4: a matemática do sync.
//
// `DeckSyncController` é uma classe PURA: sem áudio, sem GUI, sem JUCE.
// Tudo entra por valor e tudo sai por valor — por isso testa-se sem ecrã.
//
// O que se fixa aqui:
//
//   1. A razão do escravo para igualar o BPM do mestre.
//   2. O que acontece quando um dos BPM é desconhecido (nada).
//   3. O truncamento aos limites do MOTOR (0.01× a 2.0×) — e o sinal de que
//      o truncamento aconteceu, para o produto poder avisar.
//   4. O alinhamento de fase: o deslocamento a aplicar ao escravo para o
//      alinhar com o mestre, limitado a meio beat.
//   5. A razão do SYNC com o SYNC a mandar no tempo (`syncRatioFor`) e a
//      posição a que o escravo vai para ficar na fase do mestre
//      (`phaseAlignedPosition`, um SEEK único).
//
// NOTA (v0.7.12): a correcção de fase por DERIVA (`phaseCorrectionRatio`) foi
// REMOVIDA. Ela corrigia a VELOCIDADE com base num erro de POSIÇÃO — e a
// diferença constante de latência entre o motor do mestre (vinyl) e o do
// escravo (key lock), medida nas posições audíveis, nunca se fecha com
// velocidade. O resultado, medido no ecrã do utilizador: o escravo a 125.95
// contra os 128.48 do mestre, porque a correcção saturada nos seus ±2%
// empurrava o BPM para baixo. Uma posição só se fecha movendo-a.
//
// A matemática é testada aqui; quem a orquestra (o MainComponent) é a A5.
//==============================================================================

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include "DeckSyncController.h"

#include <cmath>

using Catch::Approx;

namespace
{
    // O valor minimo e maximo que o motor aceita (ver DeckPlayer::setSpeed).
    constexpr double minRatio = 0.01;
    constexpr double maxRatio = 2.0;
}

//==============================================================================
TEST_CASE ("DeckSyncController: a razao do escravo segue o mestre",
           "[SyncMath]")
{
    // 128 BPM no escravo, 100 BPM no mestre -> toca a 0.78125x.
    const auto r = DeckSyncController::matchBpm (128.0, 100.0);

    REQUIRE (r.ratio == Approx (100.0 / 128.0));
    REQUIRE (r.clamped == false);
}

TEST_CASE ("DeckSyncController: mestres iguais nao mudam nada",
           "[SyncMath]")
{
    const auto r = DeckSyncController::matchBpm (128.0, 128.0);

    REQUIRE (r.ratio == Approx (1.0));
    REQUIRE (r.clamped == false);
}

//==============================================================================
TEST_CASE ("DeckSyncController: BPM desconhecido nao produz razao",
           "[SyncMath]")
{
    // Sem BPM num dos lados, não há o que igualar: a razão fica neutra e
    // NADA é truncado (truncar aqui seria mentir sobre o motivo).
    const auto semEscravo = DeckSyncController::matchBpm (0.0, 128.0);
    REQUIRE (semEscravo.ratio == Approx (1.0));
    REQUIRE (semEscravo.clamped == false);

    const auto semMestre = DeckSyncController::matchBpm (128.0, 0.0);
    REQUIRE (semMestre.ratio == Approx (1.0));
    REQUIRE (semMestre.clamped == false);

    // BPM negativo também não é um BPM.
    const auto negativo = DeckSyncController::matchBpm (-10.0, 128.0);
    REQUIRE (negativo.ratio == Approx (1.0));
    REQUIRE (negativo.clamped == false);
}

//==============================================================================
//==============================================================================
// v0.7.14: a razao tem de ser RE-DERIVADA, nao escrita uma vez.
//
// O trim multiplica a base do escravo, e a compensacao do `syncRatioFor` e'
// uma fotografia do trim no momento da escrita. Se o trim mudar depois, o
// tempo efectivo foge do mestre sem que nada de pelo — foi o que produziu
// os 0,2% (130,60 contra 130,86) que apareceram na captura.
//==============================================================================
TEST_CASE ("DeckSyncController: a razao re-deriva-se quando o tempo efectivo foge",
           "[SyncMath]")
{
    // O par de BPMs NAO mudou (a mesma faixa, o mesmo mestre), mas o tempo
    // efectivo do escravo fugiu: o trim mudou depois de a razao ser escrita.
    REQUIRE (DeckSyncController::needsRatioUpdate (130.86, 126.40,
                                                   130.86, 126.40,
                                                   130.60, 130.86));

    // Dentro da tolerancia: nao ha nada a fazer (o motor fica quieto).
    REQUIRE_FALSE (DeckSyncController::needsRatioUpdate (130.86, 126.40,
                                                          130.86, 126.40,
                                                          130.86, 130.86));

    // O par mudou (faixa nova, trim do mestre): re-derivar.
    REQUIRE (DeckSyncController::needsRatioUpdate (130.86, 126.40,
                                                   130.86, 126.00,
                                                   130.86, 130.86));

    // Sem BPM nenhum: nao ha o que comparar.
    REQUIRE_FALSE (DeckSyncController::needsRatioUpdate (130.86, 126.40,
                                                          130.86, 126.40,
                                                          0.0, 0.0));
}

//==============================================================================
// A invariante que o re-assert restaura: com QUALQUER trim, o tempo
// efectivo do escravo e' o do mestre. E' o que fecha os 0,2%.
//==============================================================================
TEST_CASE ("DeckSyncController: com qualquer trim, o tempo efectivo e' o do mestre",
           "[SyncMath]")
{
    for (const auto trim : { -16.0, -0.2, 0.0, 3.5, 16.0 })
    {
        const auto target = DeckSyncController::syncRatioFor (126.40, trim, 130.86);
        const auto effective = 126.40 * target.ratio * (1.0 + trim / 100.0);

        REQUIRE (effective == Approx (130.86).margin (0.001));
    }
}

//==============================================================================
// O pitch e' do utilizador em todo o deck que nao e' escravo de um sync.
// (O defeito: o timer re-activava o slider do ESCRAVO 30 vezes por segundo.)
//==============================================================================
TEST_CASE ("DeckSyncController: o pitch e' do utilizador so fora do escravo",
           "[SyncMath]")
{
    REQUIRE (DeckSyncController::pitchOwnedByUser (0, 1));   // sem mestre
    REQUIRE (DeckSyncController::pitchOwnedByUser (0, 2));

    REQUIRE (DeckSyncController::pitchOwnedByUser (1, 1));   // o mestre e' o deck 1
    REQUIRE_FALSE (DeckSyncController::pitchOwnedByUser (1, 2));  // o deck 2 e' escravo

    REQUIRE_FALSE (DeckSyncController::pitchOwnedByUser (2, 1));
    REQUIRE (DeckSyncController::pitchOwnedByUser (2, 2));
}

TEST_CASE ("DeckSyncController: a razao e' truncada aos limites do motor",
           "[SyncMath]")
{
    // 40 BPM no escravo, 200 no mestre -> 5.0x, acima do máximo (2.0).
    const auto alta = DeckSyncController::matchBpm (40.0, 200.0);
    REQUIRE (alta.ratio == Approx (maxRatio));
    REQUIRE (alta.clamped == true);

    // 400 BPM no escravo, 100 no mestre -> 0.25x: DENTRO dos limites (o
    // mínimo do motor é 0.01, não 0.25) — não há truncamento.
    const auto dentro = DeckSyncController::matchBpm (400.0, 100.0);
    REQUIRE (dentro.ratio == Approx (0.25));
    REQUIRE (dentro.clamped == false);

    // Para cair abaixo do mínimo (0.01) a razão tem de ser mesmo extrema:
    // 20.000 BPM no escravo e 100 no mestre -> 0.005x.
    const auto baixa = DeckSyncController::matchBpm (20000.0, 100.0);
    REQUIRE (baixa.ratio == Approx (minRatio));
    REQUIRE (baixa.clamped == true);
}

//==============================================================================
TEST_CASE ("DeckSyncController: dentro dos limites nao ha truncamento",
           "[SyncMath]")
{
    // 2.0x exactamente é o limite — e é um valor pedido, não truncado.
    const auto noLimite = DeckSyncController::matchBpm (50.0, 100.0);
    REQUIRE (noLimite.ratio == Approx (maxRatio));
    REQUIRE (noLimite.clamped == false);

    // 0.01x exactamente: 10.000 BPM no escravo, 100 no mestre. E' um valor
    // PEDIDO, não truncado.
    const auto noMinimo = DeckSyncController::matchBpm (10000.0, 100.0);
    REQUIRE (noMinimo.ratio == Approx (minRatio));
    REQUIRE (noMinimo.clamped == false);
}

//==============================================================================
TEST_CASE ("DeckSyncController: o alinhamento de fase cabe num meio beat",
           "[SyncMath]")
{
    // Mesma velocidade: o escravo está meio beat atrasado -> o deslocamento
    // tem de ser meio beat (0.25 s a 120 BPM), não um beat inteiro.
    const auto meioBeat = DeckSyncController::alignPhaseSeconds (120.0, 120.0,
                                                                  10.0, 10.25);
    REQUIRE (std::abs (meioBeat) == Approx (0.25).margin (1.0e-6));

    // Já alinhados: deslocamento zero.
    const auto alinhado = DeckSyncController::alignPhaseSeconds (120.0, 120.0,
                                                                 10.0, 10.0);
    REQUIRE (alinhado == Approx (0.0).margin (1.0e-9));

    // O escravo um beat atrasado: o deslocamento volta a zero (um beat é
    // múltiplo do período).
    const auto umBeat = DeckSyncController::alignPhaseSeconds (120.0, 120.0,
                                                               10.0, 9.5);
    REQUIRE (std::abs (umBeat) == Approx (0.0).margin (1.0e-6));
}

//==============================================================================
TEST_CASE ("DeckSyncController: o alinhamento devolve o sinal do atraso",
           "[SyncMath]")
{
    // O escravo está ATRASADO: o deslocamento é negativo (tem de recuar).
    const auto atrasado = DeckSyncController::alignPhaseSeconds (120.0, 120.0,
                                                                 10.0, 10.1);
    REQUIRE (atrasado < 0.0);

    // O escravo está ADIANTADO: o deslocamento é positivo.
    const auto adiantado = DeckSyncController::alignPhaseSeconds (120.0, 120.0,
                                                                   10.0, 9.9);
    REQUIRE (adiantado > 0.0);
}

//==============================================================================
TEST_CASE ("DeckSyncController: BPM desconhecido nao alinha nada",
           "[SyncMath]")
{
    const auto semEscravo = DeckSyncController::alignPhaseSeconds (0.0, 120.0,
                                                                   10.0, 10.1);
    REQUIRE (semEscravo == Approx (0.0).margin (1.0e-9));

    const auto semMestre = DeckSyncController::alignPhaseSeconds (120.0, 0.0,
                                                                  10.0, 10.1);
    REQUIRE (semMestre == Approx (0.0).margin (1.0e-9));
}

//==============================================================================
// C1: o ratio do SYNC poe o BPM efectivo do escravo EXACTAMENTE no do mestre.
//
// Este e' o RED do bug da v0.7.11: a correccao de fase por deriva era
// alimentada com um ERRO DE POSICAO (a diferenca constante de latencia entre
// o mestre em vinyl e o escravo em key lock, medida nas posicoes audiveis).
// Uma correccao de VELOCIDADE nunca fecha um erro de posicao — por isso a
// correccao saturava nos seus ±2% e empurrava o BPM do escravo 2% abaixo do
// mestre, para sempre.
//
// Medido no ecrã do utilizador: mestre a 128.48, escravo a 125.95, quando
// devia estar a 128.48. A aritmetica confirmava: 128.48/126.40 = 1.01646,
// 1.01646 - 0.02 = 0.99646, e 126.40 x 0.99646 = 125.95.
//
// A invariant: com o SYNC ligado, o BPM efectivo do escravo e' o do mestre.
//==============================================================================
TEST_CASE ("DeckSyncController: o ratio do sync poe o BPM do escravo no do mestre",
           "[SyncMath]")
{
    // 126.40 no escravo, 128.48 no mestre (o mesmo par da captura).
    const auto t = DeckSyncController::syncRatioFor (126.40, 0.0, 128.48);

    REQUIRE (126.40 * t.ratio == Approx (128.48).margin (1.0e-9));
    REQUIRE_FALSE (t.clamped);
}

TEST_CASE ("DeckSyncController: com trim, o BPM efectivo continua a ser o do mestre",
           "[SyncMath]")
{
    // O SYNC manda no tempo: o trim do escravo e' compensado na base, por isso
    // o que se OUVE e' o BPM do mestre, com ou sem trim.
    const auto comTrim = DeckSyncController::syncRatioFor (126.40, 16.0, 128.48);

    REQUIRE (126.40 * (1.0 + 0.16) * comTrim.ratio == Approx (128.48).margin (1.0e-9));
}

TEST_CASE ("DeckSyncController: sem BPM nao ha razao a aplicar", "[SyncMath]")
{
    const auto t = DeckSyncController::syncRatioFor (0.0, 0.0, 120.0);
    REQUIRE (t.ratio == Approx (1.0).margin (1.0e-12));
    REQUIRE_FALSE (t.clamped);

    const auto s = DeckSyncController::syncRatioFor (120.0, 0.0, 0.0);
    REQUIRE (s.ratio == Approx (1.0).margin (1.0e-12));
    REQUIRE_FALSE (s.clamped);
}

TEST_CASE ("DeckSyncController: o ratio e' estavel (a mesma entrada, o mesmo numero)",
           "[SyncMath]")
{
    // O sync NAO recalcula a cada quadro: o numero tem de ser o mesmo de
    // frame para frame (e o motor nao pode levar uma escrita por frame).
    const auto a = DeckSyncController::syncRatioFor (126.40, 0.0, 128.48);
    const auto b = DeckSyncController::syncRatioFor (126.40, 0.0, 128.48);

    REQUIRE (a.ratio == b.ratio);
}

TEST_CASE ("DeckSyncController: o trim pode levar a base ao limite do motor",
           "[SyncMath]")
{
    // Trim de -16% a pedir uma base acima de 2,0: a base e' limitada e dito —
    // a truncadura nunca e' silenciosa (era o defeito da v0.7.8).
    const auto t = DeckSyncController::syncRatioFor (10.0, -16.0, 120.0);

    REQUIRE (t.clamped);
    REQUIRE (t.ratio == Approx (DeckSyncController::maxRatio).margin (1.0e-12));
}

//==============================================================================
// A fase alinha-se com um SEEK unico, nao com uma correccao de velocidade.
//
// A posicao audivel a que o escravo tem de ir para ficar na fase do mestre.
// A correccao de fase por DERIVA (phaseCorrectionRatio) saiu: um erro de
// posicao so se fecha movendo a posicao. A deriva so conseguia impedir que
// a fase se degradasse — e, com o erro de posicao constante da latencia entre
// os motores, ela empurrava o BPM do escravo para longe do mestre.
//==============================================================================
TEST_CASE ("DeckSyncController: a posicao alinhada leva o escravo ao mestre",
           "[SyncMath]")
{
    // O escravo 0,1 s atrasado (posicao 10.0, mestre 10.1) -> vai para 10.1.
    const auto atrasado = DeckSyncController::phaseAlignedPosition (10.0, 120.0, 120.0, 10.1,
                                                                   -1.0, -1.0);
    REQUIRE (atrasado == Approx (10.1).margin (1.0e-9));

    // O escravo adiantado (posicao 10.1, mestre 10.0) -> vai para 10.0.
    const auto adiantado = DeckSyncController::phaseAlignedPosition (10.1, 120.0, 120.0, 10.0,
                                                                     -1.0, -1.0);
    REQUIRE (adiantado == Approx (10.0).margin (1.0e-9));

    // Ja alinhado: fica onde esta.
    const auto alinhado = DeckSyncController::phaseAlignedPosition (10.0, 120.0, 120.0, 10.0,
                                                                    -1.0, -1.0);
    REQUIRE (alinhado == Approx (10.0).margin (1.0e-9));

    // Um beat inteiro de diferenca e' o mesmo que zero: nao se mexe.
    const auto umBeat = DeckSyncController::phaseAlignedPosition (9.5, 120.0, 120.0, 10.0,
                                                                  -1.0, -1.0);
    REQUIRE (umBeat == Approx (9.5).margin (1.0e-9));
}

//==============================================================================
// C2: a fase alinha as BATIDAS, não as POSIÇÕES.
//
// Cada grade tem a SUA âncora (o downbeat — `firstDownbeatMs`), que num ficheiro
// real quase nunca é 0. O alinhamento pelas posições cruas assume que as duas
// grades começam em 0: quando não é o caso, o erro medido é a diferença das
// âncoras — uma constante, que não é a diferença de fase.
//
// Exemplo (batida de 0,5 s a 120 BPM):
//   escravo: âncora 0,35 s -> os seus beats estão em 0,35 + k x 0,5
//   mestre:  âncora 0,00 s -> os seus beats estão em 0 + k x 0,5
// Posições: escravo em 10,35 (exatamente um beat seu) e mestre em 10,0
// (exatamente um beat seu). As BATIDAS COINCIDEM — as posições diferem 0,35 s.
// O alinhamento pelas posições vê "0,35 s de erro" (reduzidos a meia batida:
// -0,15 s) e MOVERIA o escravo, desfazendo um alinhamento perfeito.
//==============================================================================
TEST_CASE ("DeckSyncController: a fase e' a das batidas, nao a das posicoes",
           "[SyncMath]")
{
    // O alinhamento pelas POSIÇÕES (o de hoje) vê um erro onde não há.
    const auto erroPorPosicoes = DeckSyncController::alignPhaseSeconds (120.0, 120.0,
                                                                         10.35, 10.0);
    REQUIRE (std::abs (erroPorPosicoes) > 0.1);

    // O alinhamento com as ÂNCORAS das grades vê zero — as batidas coincidem.
    const auto erroComGrade = DeckSyncController::alignPhaseToGrid (120.0, 120.0,
                                                                     10.35, 10.0,
                                                                     0.35, 0.0);
    REQUIRE (std::abs (erroComGrade) < 1.0e-9);
}

TEST_CASE ("DeckSyncController: com a grade, um atraso de batida e' medido certo",
           "[SyncMath]")
{
    // O escravo está 0,1 s depois do beat (10,45 com a sua âncora em 0,35);
    // o mestre está em cima do beat (10,0). O erro é +0,1 s: o escravo tem de
    // recuar 0,1 s (o sinal e' o mesmo do `alignPhaseSeconds`: o deslocamento
    // a aplicar ao escravo).
    const auto erro = DeckSyncController::alignPhaseToGrid (120.0, 120.0, 10.45, 10.0,
                                                             0.35, 0.0);
    REQUIRE (erro == Approx (0.1).margin (1.0e-9));
}

TEST_CASE ("DeckSyncController: a grade tambem corrige o caso inverso",
           "[SyncMath]")
{
    // O escravo adiantado 0,1 s em termos de batida: recua 0,1 s.
    const auto adiantado = DeckSyncController::alignPhaseToGrid (120.0, 120.0, 10.25, 10.0,
                                                                   0.35, 0.0);
    REQUIRE (adiantado == Approx (-0.1).margin (1.0e-9));

    // E meio beat de diferença reduz-se a meio beat (o mais proximo possível).
    const auto meioBeat = DeckSyncController::alignPhaseToGrid (120.0, 120.0, 10.60, 10.0,
                                                                 0.35, 0.0);
    REQUIRE (std::abs (meioBeat) == Approx (0.25).margin (1.0e-9));
}

TEST_CASE ("DeckSyncController: sem grade, o alinhamento e' o das posicoes",
           "[SyncMath]")
{
    // Sem âncora conhecida (nenhuma grade), cai-se ao comportamento antigo.
    const auto erro = DeckSyncController::alignPhaseToGrid (120.0, 120.0, 10.35, 10.0,
                                                             -1.0, -1.0);
    REQUIRE (erro == Approx (DeckSyncController::alignPhaseSeconds (120.0, 120.0,
                                                                    10.35, 10.0)).margin (1.0e-12));
}

//==============================================================================
// D3: cada deck mede a fase na SUA grade.
//
// O defeito: `alignPhaseToGrid` media a fase dos DOIS decks com o PERIODO DO
// MESTRE. Com periodos diferentes, a fraccao do escravo saia errada — e o erro
// crescia com a posicao, porque a fase real do escravo avanca com o periodo
// DELE. Sintoma: faixas com BPM nativo diferente (com o pitch acertado) em que
// a grade do escravo "nao bate".
//
// Caso minimo: cada deck esta exactamente NO INICIO do seu beat. As fraccoes
// sao 0 e 0, logo o erro de fase e ZERO. O alinhamento antigo, por medir o
// escravo pelo periodo do mestre, via ~16 ms e moveria o escravo sem motivo.
//
// (Este e' o caso medido na spec v0.8.0: 16,169 ms em 130/126.)
//==============================================================================
TEST_CASE ("DeckSyncController: a fase e' medida na grade local de cada deck",
           "[SyncMath]")
{
    // Mestre a 130,86 BPM (periodo 458,6 ms), escravo a 126,40 BPM (474,68 ms).
    const double masterBpm = 130.86;
    const double slaveBpm = 126.40;
    const double masterBeat = 60.0 / masterBpm;
    const double slaveBeat = 60.0 / slaveBpm;

    // Cada deck na SUA primeira batida: as fraccoes sao 0 e 0.
    const auto erro = DeckSyncController::alignPhaseToGrid (slaveBpm, masterBpm,
                                                            slaveBeat, masterBeat,
                                                            0.0, 0.0);
    REQUIRE (std::abs (erro) < 1.0e-9);
}

//==============================================================================
// D3 (a peça que fecha o defeito): o erro é a diferença das FRACÇÕES de
// batida, traduzida para segundos com o período do ESCRAVO.
//==============================================================================
TEST_CASE ("DeckSyncController: fraccoes iguais dao deslocamento zero", "[SyncMath]")
{
    // Fraccoes iguais por periodos diferentes: nada a mexer.
    const auto zero = DeckSyncController::alignPhaseByBeatFraction (0.25, 0.25, 0.47468);
    REQUIRE (zero == Approx (0.0).margin (1.0e-12));

    // O escravo está ADIANTADO (0,5 contra 0,25 do mestre): recua (positivo).
    const auto adiantado = DeckSyncController::alignPhaseByBeatFraction (0.25, 0.5, 0.47468);
    REQUIRE (adiantado == Approx (0.25 * 0.47468).margin (1.0e-12));

    // O escravo está ATRASADO: avança (negativo), como no alignPhaseSeconds.
    const auto atrasado = DeckSyncController::alignPhaseByBeatFraction (0.5, 0.25, 0.47468);
    REQUIRE (atrasado == Approx (-0.25 * 0.47468).margin (1.0e-12));
}

TEST_CASE ("DeckSyncController: o offset reduz-se a meia batida", "[SyncMath]")
{
    // 0,75 de batida de diferença é o mesmo que -0,25 (o caminho mais curto).
    const auto tresQuartos = DeckSyncController::alignPhaseByBeatFraction (0.0, 0.75, 0.5);
    REQUIRE (tresQuartos == Approx (-0.125).margin (1.0e-12));

    // E simétrico pelo outro lado.
    const auto oposto = DeckSyncController::alignPhaseByBeatFraction (0.75, 0.0, 0.5);
    REQUIRE (oposto == Approx (0.125).margin (1.0e-12));
}

TEST_CASE ("DeckSyncController: sem periodo local nao ha deslocamento", "[SyncMath]")
{
    REQUIRE (DeckSyncController::alignPhaseByBeatFraction (0.1, 0.2, 0.0)
             == Approx (0.0).margin (1.0e-12));
}

//==============================================================================
// O invariante que o defeito quebrava: cada deck medido na batida DELE.
//
// Com o período do MESTRE para os dois, dois decks que estão exactamente no
// início do seu beat (fracções 0 e 0) viam um deslocamento de ~16 ms e o
// escravo era movido sem motivo. É o caso medido na spec: 16,169 ms em 130/126.
//==============================================================================
TEST_CASE ("DeckSyncController: periodos diferentes nao criam erro de fase", "[SyncMath]")
{
    const double masterBpm = 130.86;   // período 458,6 ms
    const double slaveBpm = 126.40;    // período 474,68 ms
    const auto masterBeat = 60.0 / masterBpm;
    const auto slaveBeat = 60.0 / slaveBpm;

    // Cada deck NO INÍCIO do seu beat: fracções 0 e 0.
    const auto ambosNoBeat = DeckSyncController::alignPhaseToGrid (
        slaveBpm, masterBpm, slaveBeat, masterBeat, 0.0, 0.0);
    REQUIRE (std::abs (ambosNoBeat) < 1.0e-9);
}

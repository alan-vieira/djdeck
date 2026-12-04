//==============================================================================
// A matemática do sync entre decks.
//
// Classe PURA: sem áudio, sem GUI, sem JUCE. Tudo entra por valor e tudo
// sai por valor — por isso se testa sem ecrã e sem device.
//
// O que se decide aqui (e NÃO no produto):
//
//   - que razão de velocidade iguala o BPM do escravo ao do mestre;
//   - o que fazer quando essa razão está fora dos limites do motor;
//   - que deslocamento alinha a FASE do escravo com a do mestre.
//
// A orquestração (quem é o mestre, quando se aplica o ratio) é do
// MainComponent — a etapa A5.
//==============================================================================

#pragma once

struct SyncRatio
{
    // Razão a aplicar ao escravo: `mestreBpm / escravoBpm`.
    // 1.0 = mesma velocidade.
    double ratio = 1.0;

    // Verdadeiro quando a razão pedida estava fora dos limites do motor e
    // foi truncada. O produto usa isto para AVISAR (o log), não para
    // falhar em silêncio.
    bool clamped = false;
};

//==============================================================================
class DeckSyncController
{
public:
    // Limites do motor de velocidade (ver DeckPlayer::setSpeed: 0.01× a 2.0×).
    static constexpr double minRatio = 0.01;
    static constexpr double maxRatio = 2.0;

    // Banda morta do alinhamento de fase: abaixo disto o desalinhamento não se
    // ouve, e mexer no que já está alinhado é pior que o desalinhamento.
    static constexpr double phaseDeadbandSeconds = 0.010;

    // Constantes do alinhamento de fase POR DERIVA. Ponto de partida, a
    // ajustar depois de as ouvir — NÃO são medidas: a previsão é a fórmula
    // (fechar d segundos a uma velocidade relativa c leva d / c segundos).
    static constexpr double phaseCatchUpBeats = 8.0;  // ~4 s a 120 BPM
    static constexpr double phaseMaxRatio = 0.02;     // 1/3 de semitom

    //==========================================================================
    // Razão que iguala o BPM do escravo ao do mestre.
    //
    // Sem BPM num dos lados não há o que igualar: devolve a razão neutra
    // (1.0) e `clamped == false` — truncar aqui seria mentir sobre o motivo
    // (não foi um limite do motor, faltou a informação).
    static SyncRatio matchBpm (double slaveBpm, double masterBpm);

    //==========================================================================
    // Deslocamento (em segundos) a aplicar ao escravo para o alinhar com o
    // mestre.
    //
    // O resultado está sempre dentro de meio beat: alinhar por um beat
    // inteiro seria o mesmo que não alinhar, e o escravo ficaria meio beat
    // fora de fase em relação ao que o ouvinte espera.
    //
    // Negativo = o escravo está atrasado (tem de recuar).
    static double alignPhaseSeconds (double slaveBpm, double masterBpm,
                                      double slavePositionSeconds,
                                      double masterPositionSeconds);

    //==========================================================================
    // Velocidade relativa (adimensional) com que o escravo entra na fase, por
    // DERIVA — não por salto.
    //
    // O resultado SOMA-SE à razão do `matchBpm`: adiantado, o escravo abranda
    // (correcção negativa); atrasado, acelera. Fechar `d` segundos de
    // desalinhamento a esta velocidade leva `d / |correcção|` segundos.
    //
    // `offsetSeconds` sai do `alignPhaseSeconds` (já reduzido a meio beat).
    // `catchUpBeats` é em batidas do mestre: o tempo que se aceita levar para
    // entrar na fase. `maxRatio` satura a correcção (acima disso ouve-se mais a
    // deriva que o desalinhamento) e a banda morta devolve 0.0 — ver
    // `phaseDeadbandSeconds`.
    //
    // Dentro da banda morta ou com BPM desconhecido: 0.0.
    // `maxCorrection` NAO se chama `maxRatio`: isso esconderia o membro da
    // classe (o limite do MOTOR) e o C4458 que a v0.7.3 eliminou voltava.
    static double phaseCorrectionRatio (double offsetSeconds, double masterBpm,
                                        double catchUpBeats, double maxCorrection);

    //==========================================================================
    // A razão COMPLETA a aplicar ao escravo num quadro de sync contínuo: a
    // do `matchBpm` mais a correcção de fase, quando a fase segue.
    //
    // `alignPhase` é do lado de quem chama: a deriva precisa de áudio a andar
    // dos DOIS lados (com o escravo parado a posição não fecha). Com
    // `alignPhase == false` a razão é só a do `matchBpm` (ajustada pelo trim).
    //
    // `slaveTrimPercent` é o trim do escravo: com o SYNC ligado, o SYNC é quem
    // manda no tempo (decisão do utilizador, como no Serato/Rekordbox). O trim
    // multiplica a BASE no `DeckPlayer` (`applyCurrentSpeed`), por isso a base
    // desce pelo factor do trim e o tempo AUDÍVEL continua a ser o do mestre —
    // sem isso, mexer no pitch do escravo afastava a faixa e o sync deixava de
    // ser sync.
    //
    // `clamped` reporta a truncatura FINAL aos limites do motor — seja a do
    // `matchBpm`, seja a que a fase ou o trim provocaram. Nunca é silenciosa.
    struct SyncTarget
    {
        double ratio = 1.0;
        bool   clamped = false;
    };

    static SyncTarget syncRatioFor (double slaveBpm, double slaveTrimPercent,
                                    double masterBpm,
                                    double slavePositionSeconds,
                                    double masterPositionSeconds,
                                    bool alignPhase);
};
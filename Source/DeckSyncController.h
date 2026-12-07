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

    //==========================================================================
    // Razão que iguala o BPM do escravo ao do mestre.
    //
    // Sem BPM num dos lados não há o que igualar: devolve a razão neutra
    // (1.0) e `clamped == false` — truncar aqui seria mentir sobre o motivo
    // (não foi um limite do motor, faltou a informação).
    static SyncRatio matchBpm (double slaveBpm, double masterBpm);

    //==========================================================================
    // A razão que o escravo aplica para ter o BPM efectivo do mestre.
    //
    // Com o SYNC ligado, o SYNC é quem manda no tempo (decisão do
    // utilizador, como no Serato/Rekordbox): o trim do escravo é compensado
    // na base, por isso o que se OUVE é o BPM do mestre, com ou sem trim.
    //
    // `slaveTrimPercent` é o trim do escravo: no `DeckPlayer` ele multiplica
    // a base (`applyCurrentSpeed`), por isso a base desce pelo factor do trim.
    //
    // `clamped` reporta a truncatura FINAL aos limites do motor — nunca é
    // silenciosa.
    struct SyncTarget
    {
        double ratio = 1.0;
        bool   clamped = false;
    };

    static SyncTarget syncRatioFor (double slaveBpm, double slaveTrimPercent,
                                    double masterBpm);

    //==========================================================================
    // O deslocamento (segundos) a aplicar ao escravo, a partir das FRACÇÕES de
    // batida de cada deck (D3 da spec v0.8.0).
    //
    // Cada deck mede a sua fracção na SUA grade (ver `beatPhaseAt`): a fracção
    // é a posição dentro do beat, e é isso que tem de coincidir para as
    // batidas baterem certo. O erro é a diferença mais curta entre as duas
    // fracções, traduzida para segundos com o período do ESCRAVO — porque é o
    // escravo que se move.
    //
    // Comparar FRACÇÕES (e não posições em segundos) é o que fecha o defeito:
    // com períodos diferentes, medir os dois decks pelo período do MESTRE dá
    // um erro que não é de fase nenhuma — e ele CRESCE com a posição, porque
    // a fase do escravo avança com o período dele.
    //
        // Negativo = o escravo está atrasado: tem de avançar.
    // Positivo = o escravo está adiantado: tem de recuar.
    static double alignPhaseByBeatFraction (double masterBeatFraction,
                                            double slaveBeatFraction,
                                            double slavePeriodSeconds);

    //==========================================================================
    // O escravo precisa de reescrever a razão?
    //
    // Duas condições, e as duas importam:
    //
    //  - o par (BPM do mestre, BPM do escravo) mudou: faixa nova, trim do
    //    mestre, grade editada;
    //  - o BPM EFECTIVO do escravo deixou de coincidir com o do mestre.
    //
    // A segunda fecha o buraco do TRIM. O trim multiplica a base do escravo
    // (`DeckPlayer::applyCurrentSpeed`: base × (1 + trim/100)), e a
    // compensação que o `syncRatioFor` faz é uma FOTOGRAFIA do trim no
    // momento da escrita. Se o trim mudar depois, o tempo efectivo foge do
    // mestre sem que nada dê pelo — foi o que produziu os 0,2% (130,60 contra
    // 130,86) que apareceram na captura: 0,119 s por minuto, uma batida
    // inteira numa faixa de 4 minutos.
    //
    // Com esta condição, a razão é RE-DERIVADA (não escrita uma vez), como no
    // Mixxx: o `rate_ratio` do seguidor é reposto sempre que o líder muda.
    static bool needsRatioUpdate (double masterBpm, double slaveBpm,
                                  double lastMasterBpm, double lastSlaveBpm,
                                  double slaveEffectiveBpm,
                                  double masterEffectiveBpm,
                                  double toleranceBpm = 0.01);

    //==========================================================================
    // O slider de pitch deste deck é do utilizador?
    //
    // Só o escravo de um sync perde o pitch: com o sync ligado, quem manda
    // no tempo é o sync (e o trim é compensado na base). Todo o resto — sem
    // mestre, ou o próprio mestre — é do utilizador.
    //
    // `masterDeckId`: 0 = sem mestre, 1 = deck 1, 2 = deck 2.
    static bool pitchOwnedByUser (int masterDeckId, int deckId);
};

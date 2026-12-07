//==============================================================================
// Implementação da matemática do sync.
//
// Ver `DeckSyncController.h` para o contrato.
//==============================================================================

#include "DeckSyncController.h"

#include <cmath>

//==============================================================================
DeckSyncController::SyncTarget DeckSyncController::syncRatioFor (
    double slaveBpm, double slaveTrimPercent, double masterBpm)
{
    SyncTarget target;
    const auto match = matchBpm (slaveBpm, masterBpm);

    target.ratio   = match.ratio;
    target.clamped = match.clamped;

    // Sem BPM não há o que igualar (o matchBpm já devolveu a razão neutra).
    if (slaveBpm <= 0.0 || masterBpm <= 0.0)
        return target;

    // O trim multiplica a base; o SYNC manda no tempo, por isso a razão que
    // se pede ao motor tem de descer pelo factor do trim. O trim está limitado
    // a ±16% (DeckPlayer::setSpeedTrim), logo o factor nunca é zero — mas um
    // valor degenerado não pode dividir a razão.
    const auto factor = 1.0 + slaveTrimPercent / 100.0;

    if (factor <= 0.0)
        return target;

    const auto desejada = match.ratio / factor;
    const auto limitada = desejada < minRatio ? minRatio
                       : desejada > maxRatio ? maxRatio
                       : desejada;

    target.ratio   = limitada;
    target.clamped = match.clamped || limitada != desejada;

    return target;
}

//==============================================================================
double DeckSyncController::phaseAlignedPosition (double slavePositionSeconds,
                                                double slaveBpm, double masterBpm,
                                                double masterPositionSeconds,
                                                double slaveGridAnchorSeconds,
                                                double masterGridAnchorSeconds)
{
    if (slaveBpm <= 0.0 || masterBpm <= 0.0)
        return slavePositionSeconds;

    // `alignPhaseToGrid` devolve o deslocamento a aplicar ao escravo para o
    // alinhar com o mestre. A posição alinhada é a posição MENOS esse
    // deslocamento: o escravo atrasado (deslocamento negativo) avança; o
    // adiantado recua.
    const auto offset = alignPhaseToGrid (slaveBpm, masterBpm,
                                          slavePositionSeconds, masterPositionSeconds,
                                          slaveGridAnchorSeconds, masterGridAnchorSeconds);

    return slavePositionSeconds - offset;
}

//==============================================================================
double DeckSyncController::alignPhaseByBeatFraction (double masterBeatFraction,
                                                      double slaveBeatFraction,
                                                      double slavePeriodSeconds)
{
    if (slavePeriodSeconds <= 0.0 || ! std::isfinite (slavePeriodSeconds))
        return 0.0;

    auto offset = slaveBeatFraction - masterBeatFraction;

    // Reduz-se a meia batida: alinhar por uma batida inteira é o mesmo que não
    // alinhar.
    while (offset > 0.5)
        offset -= 1.0;
    while (offset < -0.5)
        offset += 1.0;

    return offset * slavePeriodSeconds;
}

//==============================================================================
double DeckSyncController::alignPhaseToGrid (double slaveBpm, double masterBpm,
                                              double slavePositionSeconds,
                                              double masterPositionSeconds,
                                              double slaveGridAnchorSeconds,
                                              double masterGridAnchorSeconds)
{
    if (slaveBpm <= 0.0 || masterBpm <= 0.0)
        return 0.0;

    // Sem âncora conhecida (nenhuma grade), cai-se ao alinhamento pelas
    // posições — o comportamento antigo.
    if (slaveGridAnchorSeconds < 0.0 || masterGridAnchorSeconds < 0.0)
        return alignPhaseSeconds (slaveBpm, masterBpm,
                                  slavePositionSeconds, masterPositionSeconds);

    // D3: a fase de cada deck é medida na batida DELE. Usar o período do
    // mestre para os dois era o defeito: com BPMs nativos diferentes (e o
    // pitch acertado), a fracção do escravo saía errada e o erro crescia com
    // a posição — a grade do escravo nunca batia com a do mestre.
    const auto slaveBeatSeconds  = 60.0 / slaveBpm;
    const auto masterBeatSeconds = 60.0 / masterBpm;

    // A fase de cada deck: a distância da sua posição até o primeiro pico da
    // SUA grade, dentro da batida DELE.
    const auto slavePhase  = std::fmod (slavePositionSeconds  - slaveGridAnchorSeconds, slaveBeatSeconds);
    const auto masterPhase = std::fmod (masterPositionSeconds - masterGridAnchorSeconds, masterBeatSeconds);

    // A diferença de fase é uma diferença de FRACÇÕES de batida: converte-se
    // cada lado para fraccao [0,1) antes de comparar — senão a diferença em
    // segundos continua a ser dominada pelo período do mestre.
    auto slaveFraction  = slaveBeatSeconds  > 0.0 ? slavePhase  / slaveBeatSeconds  : 0.0;
    auto masterFraction = masterBeatSeconds > 0.0 ? masterPhase / masterBeatSeconds : 0.0;

    auto offset = slaveFraction - masterFraction;

    // Reduz-se a meia batida: alinhar por uma batida inteira é o mesmo que não
    // alinhar.
    if (offset > 0.5)
        offset -= 1.0;
    else if (offset < -0.5)
        offset += 1.0;

    return offset * slaveBeatSeconds;
}

//==============================================================================
bool DeckSyncController::needsRatioUpdate (double masterBpm, double slaveBpm,
                                           double lastMasterBpm, double lastSlaveBpm,
                                           double slaveEffectiveBpm,
                                           double masterEffectiveBpm,
                                           double toleranceBpm)
{
    // O par de BPMs mudou: faixa nova, trim do mestre, grade editada.
    if (masterBpm != lastMasterBpm || slaveBpm != lastSlaveBpm)
        return true;

    // O tempo EFECTIVO do escravo fugou do mestre. É aqui que o trim entra:
    // ele multiplica a base, e a base foi escrita com a compensação de um
    // trim anterior.
    if (masterEffectiveBpm <= 0.0 || slaveEffectiveBpm <= 0.0)
        return false;

    return std::abs (slaveEffectiveBpm - masterEffectiveBpm) > toleranceBpm;
}

//==============================================================================
bool DeckSyncController::pitchOwnedByUser (int masterDeckId, int deckId)
{
    // Sem mestre: o pitch é de todos.
    if (masterDeckId == 0)
        return true;

    // O mestre: o pitch é dele (o sync é que o escravo segue).
    return masterDeckId == deckId;
}

//==============================================================================
SyncRatio DeckSyncController::matchBpm (double slaveBpm, double masterBpm)
{
    if (slaveBpm <= 0.0 || masterBpm <= 0.0)
        return {};

    const auto requested = masterBpm / slaveBpm;
    const auto limited = requested < minRatio ? minRatio
                       : requested > maxRatio ? maxRatio
                       : requested;

    return { limited, limited != requested };
}

//==============================================================================
double DeckSyncController::alignPhaseSeconds (double slaveBpm, double masterBpm,
                                               double slavePositionSeconds,
                                               double masterPositionSeconds)
{
    if (slaveBpm <= 0.0 || masterBpm <= 0.0)
        return 0.0;

    // O período da batida do mestre é a unidade de fase: alinhar por uma
    // batida inteira é o mesmo que não alinhar, por isso o deslocamento é
    // reduzido a meio beat.
    const auto beatSeconds = 60.0 / masterBpm;
    auto offset = std::fmod (slavePositionSeconds - masterPositionSeconds, beatSeconds);

    if (offset > beatSeconds * 0.5)
        offset -= beatSeconds;
    else if (offset < -beatSeconds * 0.5)
        offset += beatSeconds;

    return offset;
}
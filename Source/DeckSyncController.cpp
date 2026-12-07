//==============================================================================
// Implementação da matemática do sync.
//
// Ver `DeckSyncController.h` para o contrato.
//==============================================================================

#include "DeckSyncController.h"

#include <cmath>

//==============================================================================
DeckSyncController::SyncTarget DeckSyncController::syncRatioFor (
    double slaveBpm, double slaveTrimPercent, double masterBpm,
    double phaseFactor)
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

    // spec v0.8.0 §5.3: `ratioDoMotor = (baseRatio * factorDeFase) /
    // trimEscravo`. O factor e' o do servo de fase (ver `phaseServoFactor`),
    // e o trim continua a dividir — porque o que se OUVE tem de ser
    // `baseRatio * factor`, com o trim compensado na base.
    const auto desejada = (match.ratio * phaseFactor) / factor;
    const auto limitada = desejada < minRatio ? minRatio
                       : desejada > maxRatio ? maxRatio
                       : desejada;

    target.ratio   = limitada;
    target.clamped = match.clamped || limitada != desejada;

    return target;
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
DeckSyncController::PhaseFactor DeckSyncController::phaseServoFactor (
    double masterBeatFraction, double slaveBeatFraction)
{
    // O erro e' a FRACCAO DE BATIDA, reduzida a meia batida: 0,75 de batida
    // de desalinhamento e' o mesmo que -0,25 (o caminho mais curto).
    auto erro = slaveBeatFraction - masterBeatFraction;
    while (erro >  0.5)
        erro -= 1.0;
    while (erro < -0.5)
        erro += 1.0;

    if (! std::isfinite (erro))
        return {};

    PhaseFactor factor;

    // Banda morta: abaixo de 1% de batida nao se ouve, e mexer no que ja'
    // esta' alinhado e' pior que o desalinhamento. O factor volta a 1.0 — o
    // escravo fica na razao limpa, sem desvio de tom residual.
    if (std::abs (erro) <= phaseServoDeadband)
        return factor;

    // Ganho proporcional, com o passo maximo por actualizacao: um servo que
    // da o passo inteiro de uma vez ouve-se como um empurrao.
    auto correccao = -phaseServoGain * erro;
    correccao = correccao >  phaseServoMaxStep ?  phaseServoMaxStep
             : correccao < -phaseServoMaxStep ? -phaseServoMaxStep
             : correccao;

    factor.factor = 1.0 + correccao;

    // O tecto total: o factor nunca sai de 0,95..1,05 (o passo maximo ja'
    // garante a folga; a linha e' a rede, e nao a condicao que decide).
    factor.factor = factor.factor > phaseServoMaxFactor ? phaseServoMaxFactor
                : factor.factor < phaseServoMinFactor ? phaseServoMinFactor
                : factor.factor;

    factor.active = true;
    return factor;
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

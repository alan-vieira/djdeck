//==============================================================================
// Implementação da matemática do sync.
//
// Ver `DeckSyncController.h` para o contrato.
//==============================================================================

#include "DeckSyncController.h"

#include <cmath>

//==============================================================================
double DeckSyncController::phaseCorrectionRatio (double offsetSeconds,
                                                double masterBpm,
                                                double catchUpBeats,
                                                double maxCorrection)
{
    if (masterBpm <= 0.0 || catchUpBeats <= 0.0)
        return 0.0;

    // Dentro da banda morta não se mexe: 10 ms de desalinhamento não se ouvem.
    if (std::abs (offsetSeconds) <= phaseDeadbandSeconds)
        return 0.0;

    const auto beatSeconds    = 60.0 / masterBpm;
    const auto catchUpSeconds = catchUpBeats * beatSeconds;

    // Sinal: o escravo ADIANTADO (offset > 0) tem de abrandar, logo a correcção
    // é negativa. É exactamente o simétrico do deslocamento do `alignPhaseSeconds`
    // (ali, positivar o offset era RECUAR o escravo).
    const auto desejada = -offsetSeconds / catchUpSeconds;

    const auto limite = maxCorrection < 0.0 ? -maxCorrection : maxCorrection;
    if (desejada > limite)
        return limite;
    if (desejada < -limite)
        return -limite;

    return desejada;
}

//==============================================================================
DeckSyncController::SyncTarget DeckSyncController::syncRatioFor (
    double slaveBpm, double slaveTrimPercent, double masterBpm,
    double slavePositionSeconds, double masterPositionSeconds,
    bool alignPhase)
{
    SyncTarget target;
    const auto match = matchBpm (slaveBpm, masterBpm);

    target.ratio   = match.ratio;
    target.clamped = match.clamped;

    // Sem BPM não há o que alinhar (o matchBpm já devolveu a razão neutra).
    if (slaveBpm <= 0.0 || masterBpm <= 0.0)
        return target;

    // O trim multiplica a base; o SYNC manda no tempo, por isso a razão que se
    // pede ao motor tem de descer pelo factor do trim. O trim está limitado a
    // ±16% (DeckPlayer::setSpeedTrim), logo o factor nunca é zero — mas um
    // valor degenerado não pode dividir a razão.
    const auto factor = 1.0 + slaveTrimPercent / 100.0;

    if (factor <= 0.0)
        return target;

    auto desejada = match.ratio;

    if (alignPhase)
    {
        const auto offset = alignPhaseSeconds (slaveBpm, masterBpm,
                                               slavePositionSeconds, masterPositionSeconds);

        const auto correccao = phaseCorrectionRatio (offset, masterBpm,
                                                     phaseCatchUpBeats, phaseMaxRatio);

        desejada += correccao;
    }

    desejada /= factor;

    // A razão TOTAL volta a ser limitada aos limites do MOTOR.
    //
    // Sem isto, a correcção de fase empurrava a razão para lá do limite
    // (2,0 + 0,02 = 2,02) e o motor truncava em silêncio — exactamente o
    // defeito que a v0.7.8 corrigiu. O `clamped` passa a reportar a
    // truncadura FINAL, seja a do matchBpm ou a que a fase ou o trim
    // provocaram.
    const auto limitada = desejada < minRatio ? minRatio
                       : desejada > maxRatio ? maxRatio
                       : desejada;

    target.ratio   = limitada;
    target.clamped = match.clamped || limitada != desejada;

    return target;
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
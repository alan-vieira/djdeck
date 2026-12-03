//==============================================================================
// Implementação da matemática do sync.
//
// Ver `DeckSyncController.h` para o contrato.
//==============================================================================

#include "DeckSyncController.h"

#include <cmath>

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
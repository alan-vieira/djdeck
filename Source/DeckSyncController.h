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
};
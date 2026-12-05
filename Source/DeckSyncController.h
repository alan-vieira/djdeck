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
    // A posição audível a que o escravo tem de ir para ficar na fase do
    // mestre.
    //
    // A fase alinha-se com um SEEK único, não com uma correcção de
    // velocidade: uma diferença de POSIÇÃO só se fecha movendo a posição. A
    // correcção por deriva (que existiu na v0.7.11) só conseguia impedir que
    // a fase se degradasse — e, com o erro de posição constante da latência
    // entre o motor do mestre e o do escravo, ela empurrava o BPM do escravo
    // para longe do mestre em vez de o alinhar.
    //
    // A posição é a AUDÍVEL (a que se ouve), porque é essa que as waveforms
    // mostram: o `DeckPlayer::setAudiblePosition` compensa a latência do
    // motor, de modo que o áudio começa exactamente onde a waveform aponta.
    static double phaseAlignedPosition (double slavePositionSeconds,
                                        double slaveBpm, double masterBpm,
                                        double masterPositionSeconds,
                                        double slaveGridAnchorSeconds,
                                        double masterGridAnchorSeconds);

    //==========================================================================
    // O deslocamento a aplicar ao escravo, medido na FASE DAS BATIDAS.
    //
    // Cada grade tem a sua âncora — o primeiro pico da faixa (medido em 17
    // faixas reais: de 0,045 s a 4,5 s). A fase de um deck é a distância da sua
    // posição até a âncora da SUA grade, dentro da batida; o erro é a diferença
    // entre as duas fases.
    //
    // Alinhar pelas POSIÇÕES cruas (o `alignPhaseSeconds`) assume que as duas
    // grades começam em 0 — quando não é o caso, o "erro" medido é a diferença
    // das âncoras, uma constante que não é diferença de fase: o alinhamento
    // moveria o escravo mesmo com as batidas perfeitamente coincidentes.
    //
    // Com âncora desconhecida (-1) cai-se ao alinhamento pelas posições.
    static double alignPhaseToGrid (double slaveBpm, double masterBpm,
                                    double slavePositionSeconds,
                                    double masterPositionSeconds,
                                    double slaveGridAnchorSeconds,
                                    double masterGridAnchorSeconds);
};

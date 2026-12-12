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
    // Parametros do servo de fase continua (spec v0.8.0 §5.3).
    //
    // O servo corrige a fase por RAZAO — nao por seek. A distincao que o
    // torna estavel: o erro mede-se em FRACCAO DE BATIDA, nunca em posicao
    // absoluta. Um erro de posicao (a diferenca constante da latencia entre
    // o motor do mestre e o do escravo) nao se fecha com velocidade e faz a
    // correccao saturar; em fraccao de batida o erro e' limitado por
    // construcao (+-1/2 batida), e a correccao CONVERGE.
    //
    // Os numeros sao os do Mixxx (`BpmControl::calcSyncAdjustment`), que
    // resolve o mesmo problema com o mesmo criterio.
    static constexpr double phaseServoDeadband  = 0.01;  // banda morta: 1% de batida
    static constexpr double phaseServoGain      = 0.7;   // ganho proporcional
    static constexpr double phaseServoMaxStep   = 0.02;  // maximo por actualizacao
    static constexpr double phaseServoMinFactor = 0.95;  // tecto total do factor
    static constexpr double phaseServoMaxFactor = 1.05;

    //==========================================================================
    // O factor de fase: multiplica a razao de base do escravo.
    //
    // `ratioDoMotor = (baseRatio * factor) / trimEscravo`, pelo que o que se
    // OUVE e' `baseRatio * factor` — o trim do escravo nao entra (o sync
    // manda no tempo e o trim e' compensado na base).
    //
    // Fora da banda morta o servo corrige; dentro dela o factor vem a 1.0 —
    // o escravo volta a correr na razao limpa, sem desvio de tom residual.
    struct PhaseFactor
    {
        double factor = 1.0;
        bool   active = false;   // o servo esta' a corrigir agora
    };

    // `measurementNoiseBeats` e' o RUÍDO da medição da fraccao, em fracção de
    // batida. Passa quem conhece os marcadores (ver MainComponent): os
    // marcadores da grade vêm da rede Beat This a 50 fps — uma rede de 20 ms —
    // e a posição audível é contínua. A fracção medida contra um marcador
    // quantificado carrega, por isso, um desvio de arredondamento de meia rede
    // (~2% de batida a 126 BPM).
    //
    // A banda morta passa a ser max(phaseServoDeadband, measurementNoise).
    // Sem isto o servo persegue o fantasma do arredondamento a cada batida e
    // reescreve a razão sem parar — o "escravo ajusta a grade toda hora".
    // O valor por omissão (0) é o comportamento anterior.
    static PhaseFactor phaseServoFactor (double masterBeatFraction,
                                          double slaveBeatFraction,
                                          double measurementNoiseBeats = 0.0);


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
                                    double masterBpm,
                                    double phaseFactor = 1.0);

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

    //======================================================================
    // O WATCHDOG DE FASE — a política do salto.
    //
    // O rekordbox divide o trabalho da fase em duas velocidades
    // (`SlavePlayerFunctions::0x184a480` e `0x184a850`):
    //
    //   - abaixo de um limiar, AFAINA: o servo de fase corrige por razão,
    //     sem salto audível;
    //   - acima do limiar, SALTA: um ÚNICO seek.
    //
    // O limiar do rekordbox é o literal `9`, comparado contra um valor que a
    // descompilação mostra ser em AMOSTRAS a 44,1 kHz
    // (`FUN_141849e50`: `(60000/BPM) * batidas * factor * 44.1`) — a escala
    // exacta do factor não está confirmada, por isso o valor não é portado.
    //
    // Aqui o limiar é um QUARTO DE BATIDA, por uma razão que é do djdeck e
    // não do rekordbox: o servo de fase já fecha erros pequenos depressa
    // (1 % de batida leva ~0,24 s), por isso o limiar do watchdog tem de
    // estar ACIMA do alcance do servo. Abaixo de um quarto de batida, um
    // salto audível de até meia batida seria peor do que o servo resolver
    // em segundos.
    static constexpr double phaseSeekDeadbandBeats = 0.25;

    // O tecto de salto: meia batida. É o máximo quando o alvo é a batida
    // mais próxima, e é o `param_5` do rekordbox ("salto máximo") — a rede
    // de segurança que impede que um toque no pitch a meio da faixa
    // telemove o deck uma música inteira.
    static constexpr double phaseSeekMaxJumpBeats = 0.5;

    //======================================================================
    // O SEEK DE FASE — a decisão de saltar.
    //
    // A função decide se o seek deve acontecer. O desvio é medido em BATIDAS
    // — nunca em segundos — que é a lição do §12.6 do relatório RE ("medir o
    // desvio em batidas, não em segundos") e a razão de o rekordbox
    // funcionar com BPMs diferentes: o mesmo desvio musical dá a mesma
    // resposta a qualquer BPM.
    //
    // `phaseErrorBeats` é o DESVIO DE FASE (medido nas fracções de batida de
    // cada deck); `jumpBeats` é o SALTO que o seek faria. São grandezas
    // diferentes: a primeira decide se se mexe, a segunda se o salto é seguro.
    struct PhaseSeek
    {
        bool   shouldSeek = false;
        // Onde saltar: a posição alvo, em segundos de ficheiro.
        double targetSeconds = 0.0;
        // O desvio medido, em batidas (com sinal).
        double deltaBeats = 0.0;
    };

    static PhaseSeek decidePhaseSeek (double phaseErrorBeats,
                                      double jumpBeats,
                                      double targetSeconds,
                                      double deadbandBeats,
                                      double maxJumpBeats);

    //======================================================================
    // O slider de pitch deste deck é do utilizador?
    //
    // Só o escravo de um sync perde o pitch: com o sync ligado, quem manda
    // no tempo é o sync (e o trim é compensado na base). Todo o resto — sem
    // mestre, ou o próprio mestre — é do utilizador.
    //
    // `masterDeckId`: 0 = sem mestre, 1 = deck 1, 2 = deck 2.
    static bool pitchOwnedByUser (int masterDeckId, int deckId);
};

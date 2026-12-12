#pragma once

#include <juce_core/juce_core.h>

#include <cmath>

//==============================================================================
// Filtro puro dos marcadores de batida ANTES de virarem grade.
//
// A rede Beat This (fps = 50, um frame a cada 20 ms) acerta o BPM — o
// TempoEstimator descarta os intervalos que nao pertencem ao nucleo — mas
// o peak-picking deixa marcadores a mais: na biblioteca real do utilizador
// mediu-se ate 114 marcadores falsos numa faixa (intervalos de 80 a 220 ms
// entre batidas reais, o que desvia a grade 32,7 s no fim da faixa).
//
// O BPM continua a ser derivado pelos marcadores (a invariante da skill:
// periodo/BPM vem dos timestamps). Este filtro so' devolve a sequencia que a
// propria estimativa sustenta:
//
//  - o primeiro marcador e sempre guardado;
//  - cada marcador seguinte e guardado se o intervalo desde o ultimo GUARDADO
//    for um multiplo inteiro do periodo (1x, 2x, 3x...) dentro da tolerancia;
//  - um marcador que caia no MEIO de uma batida conhecida e descartado — nao
//    ha batida ali, e o beat jump contaria um batimento que nao existe;
//  - nada e inventado: um intervalo que nao encaixe em nenhum multiplo nao
//    gera marcador novo, apenas nao move o ultimo guardado.
//
// Nao depende de audio, de ficheiros, do banco nem da GUI: testavel sem app.
//==============================================================================

//==============================================================================
// beatTimes: marcadores crus, em segundos, estritamente crescentes.
// periodSeconds: periodo (segundos por batida). Se <= 0 ou nao-finito, a
// funcao devolve a entrada tal qual (nada a afirmar sobre eles).
[[nodiscard]] inline juce::Array<double> filterBeatTimes (
        const juce::Array<double>& beatTimes,
        double periodSeconds) noexcept
{
    juce::Array<double> out;
    if (beatTimes.size() < 3)
        return beatTimes;               // nada a filtrar sem sequencia

    if (! std::isfinite (periodSeconds) || periodSeconds <= 0.0)
        return beatTimes;

    out.ensureStorageAllocated (beatTimes.size());
    out.add (beatTimes.getFirst());     // o primeiro e sempre valido

    const double tolerance = juce::jmax (0.030, 0.05 * periodSeconds);

    for (int i = 1; i < beatTimes.size(); ++i)
    {
        const double gap = beatTimes[i] - out.getLast();

        // Cai na mesma batida: duplicado ou sub-batida do peak-picking.
        if (gap <= tolerance)
            continue;

        // UM intervalo de batida: so' passa se assentar no periodo. Um
        // marcador a meio (sub-batida a 80-220 ms de uma batida real) nao e
        // batida nenhuma — contar-mo no beat jump daria um salto que nao bate
        // com nada.
        if (gap < 1.5 * periodSeconds)
        {
            if (std::abs (gap - periodSeconds) <= tolerance)
                out.add (beatTimes[i]);
            continue;
        }

        // Varias batidas de intervalo: o marcador e' REAL (houve batidas em
        // falta — silencio, introducao, corte). Nao se exige que encaixe num
        // multiplo exacto do periodo: o erro acumula-se com a distancia
        // (medido na biblioteca real: um intervalo de 1300 ms num periodo de
        // 420 ms = 3,1 batidas). Exigir o multiplo exacto deitava fora TODOS
        // os marcadores seguintes ao primeiro intervalo grande — que era pior
        // que o defeito que se estava a corrigir. A grade e' dinamica: estes
        // marcadores sao a verdade, o BPM e' que e derivado do nucleo.
        out.add (beatTimes[i]);
    }

    return out;
}

//==============================================================================
// Conveniencia para o pipeline: deriva o periodo do nucleo com o MESMO
// criterio do TempoEstimator (mediana, tolerancia max(30 ms, 5%), maioria
// estrita do nucleo, periodo = media do nucleo) e filtra. Quando a estimativa
// nao e valida devolve a entrada tal qual — nada se pode afirmar sobre ela.
[[nodiscard]] inline juce::Array<double> filterBeatTimes (
        const juce::Array<double>& beatTimes) noexcept
{
    if (beatTimes.size() < 3)
        return beatTimes;

    juce::Array<double> intervals;
    intervals.ensureStorageAllocated (beatTimes.size() - 1);
    for (int i = 1; i < beatTimes.size(); ++i)
        intervals.add (beatTimes[i] - beatTimes[i - 1]);

    if (intervals.isEmpty())
        return beatTimes;

    auto medianOf = [] (juce::Array<double> values)
    {
        std::sort (values.begin(), values.end());
        const auto middle = values.size() / 2;
        return (values.size() % 2 == 1) ? values[middle]
                                        : (values[middle - 1] + values[middle]) * 0.5;
    };

    const auto medianInterval = medianOf (intervals);
    if (! std::isfinite (medianInterval) || medianInterval <= 0.0)
        return beatTimes;

    const auto tolerance = juce::jmax (0.030, 0.05 * medianInterval);

    double coreSum = 0.0;
    int coreCount = 0;
    for (double interval : intervals)
        if (std::abs (interval - medianInterval) <= tolerance)
        {
            coreSum += interval;
            ++coreCount;
        }

    if (coreCount == 0 || coreCount * 2 <= intervals.size())
        return beatTimes;               // nucleo nao e maioria: nao filtra

    const auto period = coreSum / static_cast<double> (coreCount);
    return filterBeatTimes (beatTimes, period);
}
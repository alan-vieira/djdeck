#pragma once

#include <juce_core/juce_core.h>

//==============================================================================
// A escala do desenho: o tempo que se VE, em vez do tempo que esta no FICHEIRO.
//
// A grande waveform do djdeck desenha a onda e a grade em segundos de ficheiro
// (a posicao do transporte menos a latencia). O pitch, porem, so age no MOTOR:
// o audio corre a outra velocidade, mas o desenho continua no tempo do ficheiro.
// Resultado: com o sync ligado, as duas grades NUNCA coincidem — e o usuario
// ve duas grades que deviam encaixar como dentes e nao encaixam.
//
// O modelo aqui e' o do Mixxx: a taxa do motor multiplica a escala de pixels, e
// a waveform e a grade partilham o eixo. Duas grades coincidem se e so se os
// BPMs EFECTIVOS coincidirem — que e' exactamente o que o sync escreve. Nao ha
// seek nem offset: ha uma so formula de escala.
//
// A inspiracao vem do comportamento observado no rekordbox (as duas faixas
// vivem no mesmo relogio) e da leitura do codigo do Mixxx (a taxa no eixo do
// desenho). Nenhum codigo foi copiado: sao tres linhas de aritmetica e uma
// condicao.
//
// Ver docs/references/grade-tempo-efectivo.md e o levantamento no workspace RE.
//==============================================================================

//==============================================================================
// O que o desenho precisa para estar no tempo certo.
//
// A janela visivel e' um intervalo de SEGUNDOS MUSICAIS (o que se ouve). O que
// o motor entrega ao desenho e' o tempo de FICHEIRO. A conversao e' a divisao
// pela taxa: em um segundo musical correm `rate` segundos de ficheiro.
//
// Com `rate = 1` isto e' a identidade — o que explica porque, com o pitch a
// zero, as duas grades coincidiam por acidente.
//
// fileWindow = windowSeconds * rate
// startTime  = positionSeconds - fileWindow * 0.5     (tempo de ficheiro)
// pxPerSecond = largura / fileWindow
// x          = (tBeat - startTime) * pxPerSecond
//==============================================================================
struct WaveformDrawScale
{
    // Segundos de FICHEIRO visiveis (a janela multiplicada pela taxa).
    double fileWindow = 0.0;
    // Tempo de ficheiro do primeiro pixel.
    double startTime = 0.0;
    // Tempo de ficheiro do ultimo pixel.
    double endTime = 0.0;
    // Pixels por segundo de ficheiro.
    double pxPerSecond = 0.0;
    // A taxa que entrou na conta (1 = sem pitch).
    double rate = 1.0;

    [[nodiscard]] bool isValid() const noexcept
    {
        return fileWindow > 0.0 && pxPerSecond > 0.0
               && std::isfinite (startTime) && std::isfinite (endTime);
    }

    // A coluna (em pixels, relativa a `areaLeft`) de um instante de FICHEIRO.
    [[nodiscard]] double xForFileTime (double fileTimeSeconds) const noexcept
    {
        return (fileTimeSeconds - startTime) * pxPerSecond;
    }
};

//==============================================================================
// Calcula a escala do desenho.
//
//   positionSeconds  posicao audivel do deck, em SEGUNDOS DE FICHEIRO
//                    (e o que o MainComponent ja le do player)
//   windowSeconds    a janela musical pretendida (30 s por omissao)
//   rate             a taxa do motor (a RAMPADA: e a taxa a que o audio esta
//                    realmente a correr). <= 0 ou nao-finita = 1.
//   widthPixels      a largura da banda, em pixels
//==============================================================================
[[nodiscard]] inline WaveformDrawScale computeWaveformDrawScale (
        double positionSeconds,
        double windowSeconds,
        double rate,
        double widthPixels) noexcept
{
    WaveformDrawScale scale;

    scale.rate = (std::isfinite (rate) && rate > 0.0) ? rate : 1.0;

    if (! (windowSeconds > 0.0) || ! (widthPixels > 0.0)
        || ! std::isfinite (positionSeconds) || ! std::isfinite (windowSeconds))
    {
        scale.fileWindow = 0.0;
        scale.pxPerSecond = 0.0;
        return scale;
    }

    // A janela musical vira janela de ficheiro: em `rate` segundos de ficheiro
    // passam `rate` segundos de tempo que se ouve.
    scale.fileWindow = windowSeconds * scale.rate;
    scale.startTime = positionSeconds - scale.fileWindow * 0.5;
    scale.endTime = positionSeconds + scale.fileWindow * 0.5;
    scale.pxPerSecond = widthPixels / scale.fileWindow;
    return scale;
}

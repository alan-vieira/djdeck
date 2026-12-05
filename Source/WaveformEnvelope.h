#pragma once

//==============================================================================
// Derivacao do ENVELOPE de magnitude a partir dos picos persistidos.
//
// A analise persiste os picos no formato "jatm" do `juce::AudioThumbnail`:
// NAO e' um envelope, sao os pares [min int8, max int8] por canal e por ponto.
// O envelope de magnitude e' o max(|min|, |max|) de cada ponto.
//
// O blob e' auto-descritivo (o cabecalho traz os samples por ponto, o total de
// samples e a taxa), por isso nao e' preciso nada do banco para o interpretar.
//
// A resolucao e' a do nivel do blob: 1024 samples por ponto = 23,2 ms a
// 44,1 kHz. Serve para alinhar o desvio SISTEMATICO da grade, nao para
// milissegundos.
//==============================================================================

#include <juce_core/juce_core.h>

// Deriva o envelope do blob de picos.
//
// `envelopeOut` e' preenchido com um valor por ponto (a magnitude maxima do
// ponto). `secondsPerPointOut` recebe a duracao de cada ponto.
//
// Devolve false quando o blob nao e' do formato "jatm" ou quando esta
// incompleto no fim (a ultima janela parcial de uma faixa pode ficar com um
// ponto a menos — happened em 1 das 17 faixas medidas).
bool buildEnvelopeFromPeaks (const juce::MemoryBlock& peaksBlob,
                              juce::Array<float>& envelopeOut,
                              double& secondsPerPointOut);

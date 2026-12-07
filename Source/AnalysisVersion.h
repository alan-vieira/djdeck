#pragma once

//==============================================================================
// Versao do ANALISADOR (nao do esquema do banco).
//
// Entra na chave de cache de analise: um resultado persistido com outra
// versao nao e reaproveitado e a faixa volta a ser analisada. Incrementar
// sempre que a logica de derivacao de BPM/grade mudar — foi o que a v1 nao
// fez quando o estimador de histograma foi substituido pelo de periodo.
inline constexpr int currentAnalysisVersion = 2;
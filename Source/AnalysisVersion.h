#pragma once

//==============================================================================
// Versao do ANALISADOR (nao do esquema do banco).
//
// Entra na chave de cache de analise: um resultado persistido com outra
// versao nao e reaproveitado e a faixa volta a ser analisada. Incrementar
// sempre que a logica de derivacao de BPM/grade mudar — foi o que a v1 nao
// fez quando o estimador de histograma foi substituido pelo de periodo.
// v3: o CQT do detector de tom passou a ser o do upstream (o anterior dava
// 37x a escala e deslocava o tom), o que torna obsoleto o tom ja guardado.
inline constexpr int currentAnalysisVersion = 3;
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
// v4: os marcadores da grade passam a ser filtrados antes de persistir (o
// peak-picking deixava sub-batidas a 80-220 ms de uma batida real - numa
// faixa da biblioteca real eram 114 marcadores falsos e 32,7 s de desvio no
// fim). As grades persistidas com a v3 contraem esse lixo, por isso a versao
// sobe e as faixas voltam a ser analisadas.
inline constexpr int currentAnalysisVersion = 4;
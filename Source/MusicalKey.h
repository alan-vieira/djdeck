#pragma once

#include <juce_core/juce_core.h>

//==============================================================================
// Tabela de tom musical — fonte UNICA de verdade para o badge e o analyzer.
//
// Usa a roda Harmonia canonica (12 numeros x A/B = 24 entradas). A ordem das
// 24 classes e a do treino do KeyNet (upstream dataset.py::CAMELOT_MAPPING):
// indice 0..11 = menores (1A..12A), indice 12..23 = maiores (1B..12B).
//
// Antes da Task 11 existiam DUAS tabelas divergentes: o analyzer usava a
// Harmonia correta e o CamelotKeyComponent usava 6 numeros (roda Traktor),
// com um parser que nao reconhecia " minor"/" major" com espaco. Resultado
// medido: 24 de 24 keys detectadas viravam "--" no badge.
//
// Todas as funcoes sao puras: sem estado, sem UI, deterministica.
//==============================================================================

// Notacao classica da classe 0..23, ex.: "G# minor", "C major".
// Fora do dominio devolve vazio. Grafia com sustenido, igual a do treino.
juce::String musicalKeyClassicalAt (int classIndex);

// Codigo Harmonia da classe 0..23, ex.: "1A", "8B".
// Fora do dominio devolve vazio.
juce::String musicalKeyCamelotAt (int classIndex);

// Notacao classica -> (numero, letra) Harmonia.
// Aceita "C", "C#", "Db", "C#m", "Dbm", "G# minor", "C major", "maj", "min"
// e os aliases enharmonicos. Retorna false para entrada vazia ou desconhecida.
bool musicalKeyToCamelot (const juce::String& key, int& numberOut, char& letterOut);

// (numero, letra) Harmonia -> notacao classica, ex.: (8,'B') -> "C major".
// Valida 1..12 e 'A'/'B'; entrada invalida devolve vazio.
// A letra 'A' e MENOR; a letra 'B' e MAIOR (nao devolver a tonica menor).
juce::String camelotToMusicalKey (int number, char letter);

// Normaliza um codigo Camelot: "8b" -> "8B", " 12a " -> "12A".
// Exige numero 1..12 e letra explicita; entrada invalida devolve vazio.
juce::String canonicalCamelotCode (const juce::String& code);

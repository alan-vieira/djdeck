#include "MusicalKey.h"

//==============================================================================
// As duas tabelas abaixo estao na ORDEM DAS CLASSES DO TREINO, nao na ordem
// cromatica. Essa ordem e contrato do modelo (dataset.py::CAMELOT_MAPPING):
//   0..11  = 1A..12A (menores)
//   12..23 = 1B..12B (maiores)
// Copiar a tabela "por conhecimento de domínio" (ex.: começar em C) gera
// codigo Bonito e errado — é exatamente o que aconteceu com a tabela antiga.
//==============================================================================
namespace
{
struct Tonic
{
    const char* sharp;
    const char* flat;   // nullptr quando a tonica nao tem alias bemol
};

const Tonic minorTonics[12] =
{
    { "G#", "Ab" }, { "D#", "Eb" }, { "A#", "Bb" }, { "F", nullptr },
    { "C",  nullptr }, { "G", nullptr }, { "D", nullptr }, { "A", nullptr },
    { "E",  nullptr }, { "B", nullptr }, { "F#", "Gb" }, { "C#", "Db" }
};

const Tonic majorTonics[12] =
{
    { "B", nullptr }, { "F#", "Gb" }, { "C#", "Db" }, { "G#", "Ab" },
    { "D#", "Eb" }, { "A#", "Bb" }, { "F", nullptr }, { "C", nullptr },
    { "G", nullptr }, { "D", nullptr }, { "A", nullptr }, { "E", nullptr }
};

const char* const chromaticNames[12] =
{
    "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"
};

// Semitono relativo a C (0..11). -1 se o nome nao for uma tonica conhecida.
// Aceita tanto a grafia com sustenido quanto a com bemol.
int semitoneOf (const juce::String& name)
{
    for (int i = 0; i < 12; ++i)
        if (name.equalsIgnoreCase (chromaticNames[i]))
            return i;

    const char* const flats[5] = { "Ab", "Bb", "Db", "Eb", "Gb" };
    const int flatSemis[5] = { 8, 10, 1, 3, 6 };

    for (int i = 0; i < 5; ++i)
        if (name.equalsIgnoreCase (flats[i]))
            return flatSemis[i];

    if (name.equalsIgnoreCase ("Cb")) return 11;
    if (name.equalsIgnoreCase ("B#")) return 0;

    return -1;
}

// Normaliza aliases de bemol para a grafia com sustenido usada nas tabelas.
juce::String toSharpSpelling (const juce::String& tonic)
{
    if (tonic.equalsIgnoreCase ("Ab")) return "G#";
    if (tonic.equalsIgnoreCase ("Bb")) return "A#";
    if (tonic.equalsIgnoreCase ("Db")) return "C#";
    if (tonic.equalsIgnoreCase ("Eb")) return "D#";
    if (tonic.equalsIgnoreCase ("Gb")) return "F#";
    if (tonic.equalsIgnoreCase ("Cb")) return "B";
    if (tonic.equalsIgnoreCase ("B#")) return "C";
    return tonic;
}
} // namespace

//==============================================================================
juce::String musicalKeyClassicalAt (int classIndex)
{
    if (classIndex < 0 || classIndex >= 24)
        return {};

    const bool minor = classIndex < 12;
    const auto& tonic = minor ? minorTonics[classIndex] : majorTonics[classIndex - 12];
    return juce::String (tonic.sharp) + (minor ? " minor" : " major");
}

juce::String musicalKeyCamelotAt (int classIndex)
{
    if (classIndex < 0 || classIndex >= 24)
        return {};

    const int number = classIndex % 12 + 1;
    const char letter = classIndex < 12 ? 'A' : 'B';
    return juce::String (number) + juce::String::charToString (letter);
}

//==============================================================================
bool musicalKeyToCamelot (const juce::String& key, int& numberOut, char& letterOut)
{
    numberOut = 0;
    letterOut = ' ';

    auto text = key.trim();
    if (text.isEmpty())
        return false;

    // Remove o sufixo de modo. A ordem importa: " minor" e " major" (com
    // espaco) tem de ser testados ANTES de "m"/"min"/"maj" colados — senao
    // "G# minor" termina em "r" e nenhum sufixo e removido (bug antigo).
    bool minor = false;

    if (text.endsWithIgnoreCase (" minor"))
    {
        text = text.substring (0, text.length() - 6);
        minor = true;
    }
    else if (text.endsWithIgnoreCase (" major"))
    {
        text = text.substring (0, text.length() - 6);
    }
    else if (text.endsWithIgnoreCase ("min"))
    {
        text = text.substring (0, text.length() - 3);
        minor = true;
    }
    else if (text.endsWithIgnoreCase ("maj"))
    {
        text = text.substring (0, text.length() - 3);
    }
    else if (text.endsWithIgnoreCase ("m"))
    {
        text = text.substring (0, text.length() - 1);
        minor = true;
    }

    text = text.trim();
    if (text.isEmpty())
        return false;

    // Compara por SEMITONO, nao por string: assim "Db" e "C#" caem na mesma
    // entrada sem precisar de uma lista manual de aliases em cada tabela.
    const int semitone = semitoneOf (text);
    if (semitone < 0)
        return false;

    const Tonic* table = minor ? minorTonics : majorTonics;
    for (int i = 0; i < 12; ++i)
    {
        if (semitoneOf (toSharpSpelling (table[i].sharp)) != semitone)
            continue;

        numberOut = i + 1;
        letterOut = minor ? 'A' : 'B';
        return true;
    }

    return false;
}

//==============================================================================
juce::String camelotToMusicalKey (int number, char letter)
{
    if (number < 1 || number > 12 || (letter != 'A' && letter != 'a' && letter != 'B' && letter != 'b'))
        return {};

    const int index = (number - 1) + ((letter == 'B' || letter == 'b') ? 12 : 0);
    return musicalKeyClassicalAt (index);
}

//==============================================================================
juce::String canonicalCamelotCode (const juce::String& code)
{
    const auto text = code.trim().toUpperCase();
    if (text.isEmpty())
        return {};

    int digits = 0;
    while (digits < text.length() && text[digits] >= '0' && text[digits] <= '9')
        ++digits;

    if (digits == 0 || digits > 2 || digits == text.length())
        return {};

    const int number = text.substring (0, digits).getIntValue();
    if (number < 1 || number > 12)
        return {};

    const auto letter = text[digits];
    if (letter != 'A' && letter != 'B')
        return {};

    return juce::String (number) + juce::String::charToString (letter);
}

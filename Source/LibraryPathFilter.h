#pragma once

#include <juce_core/juce_core.h>

// Verdadeiro se `file` esta em `directory` ou em qualquer subpasta.
// Comparacao case-insensitive, aceita barras '/' e '\\', e exige limite de
// separador no prefixo — assim D:\Music nunca casa D:\Music2.
//
// Header-only e puro (sem GUI): usado pelo filtro da tabela da biblioteca e
// testado em tests/test_library_path_filter.cpp.
inline bool pathIsUnder (const juce::File& file, const juce::File& directory)
{
    const auto normalise = [] (const juce::String& s)
    {
        return s.replaceCharacter ('\\', '/')
                .toLowerCase()
                .trimCharactersAtEnd ("/");
    };

    const auto candidate = normalise (file.getFullPathName());
    const auto prefix    = normalise (directory.getFullPathName());

    if (prefix.isEmpty())
        return false;

    return candidate == prefix || candidate.startsWith (prefix + "/");
}

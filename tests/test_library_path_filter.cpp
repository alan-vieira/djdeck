#include <catch2/catch_test_macros.hpp>

#include "LibraryPathFilter.h"

TEST_CASE ("pathIsUnder: mesmo diretorio e subpasta", "[PathFilter]")
{
    REQUIRE (pathIsUnder (juce::File ("D:/Music/a.mp3"), juce::File ("D:/Music")));
    REQUIRE (pathIsUnder (juce::File ("D:/Music/sub/a.mp3"), juce::File ("D:/Music")));
}

TEST_CASE ("pathIsUnder: irmao de nome parecido nao casa (limite de separador)", "[PathFilter]")
{
    REQUIRE_FALSE (pathIsUnder (juce::File ("D:/Music2/a.mp3"), juce::File ("D:/Music")));
}

TEST_CASE ("pathIsUnder: barras mistas e case-insensitive", "[PathFilter]")
{
    REQUIRE (pathIsUnder (juce::File ("d:\\Music\\Album\\A.mp3"), juce::File ("D:/music")));
}

TEST_CASE ("pathIsUnder: raiz de unidade", "[PathFilter]")
{
    REQUIRE (pathIsUnder (juce::File ("D:/x.mp3"), juce::File ("D:/")));
    REQUIRE_FALSE (pathIsUnder (juce::File ("C:/x.mp3"), juce::File ("D:/")));
}

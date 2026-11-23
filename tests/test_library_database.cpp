#include <catch2/catch_test_macros.hpp>

#include "LibraryDatabase.h"

#include <juce_core/juce_core.h>

TEST_CASE ("LibraryDatabase abre e_version", "[Database]")
{
    const auto file = juce::File::getSpecialLocation (juce::File::tempDirectory)
                      .getChildFile ("djdeck_db_test.sqlite");
    file.deleteFile();

    LibraryDatabase db;
    REQUIRE (db.open (file));
    REQUIRE (db.getUserVersion() == 1);

    db.close();
    file.deleteFile();
}

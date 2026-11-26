#pragma once

#include <juce_core/juce_core.h>
#include "Song.h"

struct PlaylistColumnDefinition
{
    juce::String header;
    int id;
    int width; // Used for TableListBox column sizing
};

// Define the exact 7 columns required by Task 8, Step 6.
juce::Array<PlaylistColumnDefinition> getPlaylistColumnDefinitions();

// Helper functions for rendering required cell values for Task 8, Step 6.
juce::String formatBpm(double bpm);
juce::String formatDuration(double seconds);
juce::String formatKey(const Song& song);

// Implementation of Task 8 Column Definitions and Formatters
#include "PlaylistColumns.h"
#include "CamelotKeyComponent.h"
#include "Song.h"

juce::Array<PlaylistColumnDefinition> getPlaylistColumnDefinitions()
{
    juce::Array<PlaylistColumnDefinition> definitions;
    // Columns: # | Título | Artista | Álbum | BPM | Tempo | Tonalidade
    definitions.add({ "#", 0, 30 });
    definitions.add({ "Título", 1, 300 });
    definitions.add({ "Artista", 2, 200 });
    definitions.add({ "Álbum", 3, 200 });
    definitions.add({ "BPM", 4, 70 });
    definitions.add({ "Tempo", 5, 70 });
    definitions.add({ "Tonalidade", 6, 120 });
    return definitions;
}

juce::String formatBpm(double bpm)
{
    if (bpm > 0.0)
        return juce::String (bpm, 2);
    return "--.--";
}

juce::String formatDuration(double seconds)
{
    if (seconds > 0.0)
    {
        int minutes = static_cast<int>(seconds / 60.0);
        int secs = static_cast<int>(std::fmod(seconds, 60.0));
        return juce::String (minutes) + ":" + juce::String (secs, 2); // MM:SS format, but for simplicity m:ss
    }
    return "--:--";
}

juce::String formatKey(const Song& song)
{
    // 1. Use detected Camelot if available (Task 8, Step 6)
    if (!song.keyCamelot.isEmpty())
    {
        return song.keyCamelot;
    }
    
    // 2. Fallback to canonical converter using classical key (Task 8, Step 6)
    // This uses the existing converter from juce_gui_basics.
    int number = 0;
    char letter = ' ';
    if (CamelotKeyComponent::musicalKeyToCamelot (song.key, number, letter))
    {
        return CamelotKeyComponent::getCamelotCode();
    }

    // 3. Final fallback
    return "--";
}
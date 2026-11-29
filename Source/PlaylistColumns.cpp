// Implementation of Task 8 Column Definitions and Formatters
#include "PlaylistColumns.h"
#include "CamelotKeyComponent.h"
#include "Song.h"

juce::Array<PlaylistColumnDefinition> getPlaylistColumnDefinitions()
{
    juce::Array<PlaylistColumnDefinition> definitions;
    // Columns: # | Título | Artista | Álbum | BPM | Tempo | Tonalidade
    definitions.add({ "#", 0, 30 });
    definitions.add({ juce::String::fromUTF8 (u8"Título"), 1, 300 });
    definitions.add({ "Artista", 2, 200 });
    definitions.add({ juce::String::fromUTF8 (u8"Álbum"), 3, 200 });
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
        const int total = static_cast<int> (seconds);
        const int minutes = total / 60;
        const int secs = total % 60;
        return juce::String (minutes) + ":" + juce::String (secs).paddedLeft ('0', 2);
    }
    return "--:--";
}

juce::String formatKey(const Song& song)
{
    // 1. Camelot detectado (Task 8, Step 6): tem prioridade sobre tudo.
    if (! song.keyCamelot.isEmpty())
        return song.keyCamelot;

    // 2. Fallback: converte a key classica efetiva em Camelot.
    int number = 0;
    char letter = ' ';

    if (CamelotKeyComponent::musicalKeyToCamelot (song.key, number, letter)
        && number >= 1 && number <= 12
        && (letter == 'A' || letter == 'B'))
    {
        return juce::String (number) + juce::String::charToString (letter);
    }

    // 3. Sem tom conhecido.
    return "--";
}
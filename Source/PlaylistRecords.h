#pragma once

#include <juce_core/juce_core.h>

// Registro de uma pasta virtual da biblioteca (arvore "Playlists").
// parentId == 0 significa "filha direta de Playlists" — gravado como NULL
// no banco, porque 0 nao e um id valido (ids comecam em 1).
struct PlaylistFolderRecord
{
    juce::int64 id = -1;
    juce::String name;
    juce::int64 parentId = 0;
};

// Registro de uma playlist virtual. folderId == 0 = sem pasta (raiz).
struct PlaylistRecord
{
    juce::int64 id = -1;
    juce::String name;
    juce::int64 folderId = 0;
};

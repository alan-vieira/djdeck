#pragma once

#include <juce_core/juce_core.h>

#include "LibraryPathFilter.h"

// Modo de visao da tabela da biblioteca. Vive fora da GUI para poder ser
// testado sem instanciar o PlaylistComponent.
enum class LibraryViewMode { all, playlist, playlistFolderUnion, path };

// Devolve os INDICES em `trackIds`/`files` que devem aparecer na tabela, na
// ordem em que devem aparecer. A tabela usa este mapa como `visibleRows`:
// linha visivel -> indice na lista completa de faixas.
//
// `allowedIds` vem do banco ( loadPlaylistTrackIds / loadPlaylistFolderTrackIds )
// e ja chega na ordem desejada; as entradas ausentes em `trackIds` sao
// ignoradas. No modo `path`, `directory` filtra por prefixo com limite de
// separador (ver LibraryPathFilter.h).
inline juce::Array<int> buildVisibleRows (const juce::Array<juce::int64>& trackIds,
                                          const juce::Array<juce::File>& files,
                                          LibraryViewMode mode,
                                          const juce::Array<juce::int64>& allowedIds,
                                          const juce::File& directory)
{
    juce::Array<int> rows;
    rows.ensureStorageAllocated (trackIds.size());

    switch (mode)
    {
        case LibraryViewMode::all:
            for (int i = 0; i < trackIds.size(); ++i)
                rows.add (i);
            break;

        case LibraryViewMode::playlist:
        case LibraryViewMode::playlistFolderUnion:
            for (const auto id : allowedIds)
            {
                const int index = trackIds.indexOf (id);
                if (index >= 0)
                    rows.add (index);
            }
            break;

        case LibraryViewMode::path:
            for (int i = 0; i < files.size(); ++i)
                if (pathIsUnder (files.getUnchecked (i), directory))
                    rows.add (i);
            break;
    }

    return rows;
}

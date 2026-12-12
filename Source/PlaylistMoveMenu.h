#pragma once

#include <juce_core/juce_core.h>

//==============================================================================
// Plano do menu "mover para pasta" da arvore de playlists.
//
// O banco ja tem movePlaylist (id, newFolderId) — declarado, implementado e
// testado — mas NENHUM sitio da UI o chama: a unica forma de organizar uma
// playlist numa pasta era cria-la la' dentro. Mover ficava preso na API.
//
// Este header decide, de forma pura, o que o menu oferece:
//   - a raiz ("Playlists") e sempre destino possivel;
//   - cada pasta e' destino, EXCEPTO a pasta onde a playlist ja esta;
//   - nenhuma pasta e' destino da PROPRIA pasta (evitar ciclo) — o mover de
//     PASTAS e' outro problema, nao tratado aqui.
//
// A logica vive fora da GUI, no mesmo estilo de PlaylistRemovalMenu.h.
//==============================================================================

// Um destino possivel para a playlist: a raiz ou uma pasta.
struct MoveTarget
{
    juce::int64 folderId = 0;    // 0 = raiz ("Playlists")
    juce::String name;
};

// O que o menu deve oferecer.
enum class MoveMenuKind
{
    none,     // nada a mover (nao ha destinos diferentes do actual)
    submenu   // "Mover para pasta" com uma entrada por destino
};

struct MoveMenuPlan
{
    MoveMenuKind kind = MoveMenuKind::none;
    juce::Array<MoveTarget> targets;
};

//==============================================================================
// `folders` = todas as pastas da arvore (par id/nome). `currentFolderId` =
// pasta onde a playlist esta hoje (0 = raiz).
//==============================================================================
inline MoveMenuPlan planPlaylistMove (const juce::Array<MoveTarget>& folders,
                                      juce::int64 currentFolderId)
{
    MoveMenuPlan plan;

    // A raiz e sempre destino — a nao ser que a playlist ja la' esteja.
    if (currentFolderId != 0)
        plan.targets.add ({ 0, juce::String::fromUTF8 (u8"Playlists") });

    for (const auto& folder : folders)
    {
        if (folder.folderId == currentFolderId)
            continue;                  // mover para onde ja esta' nao faz nada
        plan.targets.add (folder);
    }

    if (plan.targets.isEmpty())
        return plan;                   // nenhum destino possivel

    plan.kind = MoveMenuKind::submenu;
    return plan;
}

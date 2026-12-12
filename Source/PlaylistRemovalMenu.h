#pragma once

#include <juce_core/juce_core.h>

#include "LibraryVisibleRows.h"

//==============================================================================
// Plano do menu "remover de playlist", a partir de QUALQUER vista.
//
// Fora de uma playlist concreta (vista "Biblioteca", uniao de pastas ou
// Explorador) a faixa pode pertencer a varias playlists — a remocao tem de
// dizer DE QUAL. Por isso o plano devolve um submenu com as playlists que
// contem a faixa. Dentro de uma playlist, o destino e' conhecido e o item
// fica directo (um clique, como era).
//
// Logica pura: vive fora da GUI para poder ser testada sem instanciar a
// tabela, no mesmo estilo de LibraryVisibleRows.h.
//==============================================================================

// Uma playlist que contem a faixa — alvo possivel da remocao.
struct PlaylistRemovalTarget
{
    juce::int64 playlistId = -1;
    juce::String name;
};

// O que o menu deve oferecer.
enum class RemovalMenuKind
{
    none,     // nada a remover (a faixa nao esta em nenhuma playlist)
    direct,   // item directo: a playlist visivel
    submenu   // "Remover de" com uma entrada por playlist
};

struct RemovalMenuPlan
{
    RemovalMenuKind kind = RemovalMenuKind::none;

    // kind == direct: a playlist a remover.
    juce::int64 directPlaylistId = -1;

    // kind == submenu: as playlists que contem a faixa, na ordem dada.
    juce::Array<PlaylistRemovalTarget> submenuTargets;
};

//==============================================================================
inline RemovalMenuPlan planPlaylistRemoval (
        LibraryViewMode mode,
        juce::int64 activePlaylistId,   // id da playlist em exibicao, -1 se outra vista
        const juce::Array<PlaylistRemovalTarget>& targets)
{
    RemovalMenuPlan plan;

    // Dentro de uma playlist: o destino e' conhecido. Um item directo, sem
    // submenu, porque perguntar "de qual?" seria um passo sem informacao.
    if (mode == LibraryViewMode::playlist && activePlaylistId > 0)
    {
        if (targets.isEmpty())
            return plan;                    // sem alvo: nada a mostrar

        // Se a playlist visivel nao contem a faixa (nao deveria acontecer —
        // a linha so existe porque o banco a deixou passar), o plano honesto
        // e' o submenu: o destino tem de ser escolhido.
        for (const auto& target : targets)
            if (target.playlistId == activePlaylistId)
            {
                plan.kind = RemovalMenuKind::direct;
                plan.directPlaylistId = activePlaylistId;
                return plan;
            }

        plan.kind = RemovalMenuKind::submenu;
        plan.submenuTargets = targets;
        return plan;
    }

    // Qualquer outra vista: submenu com os destinos reais.
    if (targets.isEmpty())
        return plan;                        // nada a remover, nada a mostrar

    plan.kind = RemovalMenuKind::submenu;
    plan.submenuTargets = targets;
    return plan;
}

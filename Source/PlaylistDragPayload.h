#pragma once

#include <juce_core/juce_core.h>

#include "BeatGrid.h"

//==============================================================================
// Payload transportado durante o drag-and-drop interno da aplicação.
//
// A JUCE transporta o payload do drag dentro de um juce::var. Como o var não
// oferece templates is<T>()/get<T>() genéricos no JUCE 9, usamos um
// ReferenceCountedObject próprio: o var o armazena com contagem de referência
// e o getObject() permite recuperar o ponteiro para um dynamic_cast.
//
// Usar um payload TIPADO (em vez de uma String crua) é importante porque
// distingue o drag interno "playlist -> deck" do drop de arquivos vindo do
// sistema operacional, que trafega por um caminho completamente diferente
// (FileDragAndDropTarget::filesDropped).
//
// O token "type" evita que um drop de texto externo (ex.: arrastar uma URL do
// navegador para dentro da janela) seja interpretado como uma faixa.
class PlaylistDragPayload : public juce::ReferenceCountedObject
{
public:
    static constexpr const char* typeToken = "djdeck/playlistTrack";

    PlaylistDragPayload (juce::File fileToUse,
                         double bpmToUse = 0.0,
                         juce::String titleToUse = {},
                         juce::String artistToUse = {},
                         juce::String keyToUse = {},
                         juce::int64 trackIdToUse = -1,
                         const BeatGrid& gridToUse = {},
                         juce::String keyCamelotToUse = {})
        : file (std::move (fileToUse)),
          bpm (bpmToUse),
          title (std::move (titleToUse)),
          artist (std::move (artistToUse)),
          key (std::move (keyToUse)),
          trackId (trackIdToUse),
          grid (gridToUse),
          keyCamelot (std::move (keyCamelotToUse))
    {
    }

    juce::File file;
    double bpm = 0.0;
    juce::String title;
    juce::String artist;
    juce::String key;

    // Task 9: identificador estavel da faixa na biblioteca. -1 = a faixa
    // ainda nao foi registada (ex.: ficheiro solto arrastado de fora).
    // Permite ao deck ir buscar a grade e os picos persistidos.
    juce::int64 trackId = -1;

    // Task 9: grade de batidas ativa da faixa (detectada ou editada pelo
    // utilizador). Vazia = sem grade.
    BeatGrid grid;

    // Task 11: codigo Camelot DETECTADO pela analise offline ("8B"). Vazio =
    // a faixa ainda nao foi analisada; o badge entao usa a key classica.
    juce::String keyCamelot;

    // T13: todas as faixas da selecao que originou o arraste. O deck usa
    // `trackId` (primeira faixa); a arvore usa esta lista para adicionar a
    // playlist inteira de uma vez. Vazia = payload antigo / uma so faixa.
    juce::Array<juce::int64> trackIds;

    static bool isPayload (const juce::var& value)
    {
        if (value.isVoid())
            return false;

        return dynamic_cast<PlaylistDragPayload*> (value.getObject()) != nullptr;
    }

    static PlaylistDragPayload* getFrom (const juce::var& value)
    {
        return dynamic_cast<PlaylistDragPayload*> (value.getObject());
    }

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PlaylistDragPayload)
};

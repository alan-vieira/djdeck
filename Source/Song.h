#pragma once

#include <juce_core/juce_core.h>
#include "TrackMetadata.h"

// Modelo simples de faixa da playlist
struct Song
{
    juce::File file;
    juce::String title;
    juce::String artist;
    double lengthInSeconds = 0.0;

    // Metadados lidos pelo TagLib (docs/ROADMAP.md — "Biblioteca para
    // metadados"). Preenchidos quando a faixa e adicionada a biblioteca.
    juce::String album;
    juce::String genre;
    juce::String key;          // notacao classica: "C#m", "Eb", ...
    juce::String keyCamelot;   // Task 8: Camelot detectado (8A, 11B, ...)
    juce::String year;
    juce::String trackNumber;
    double bpm = 0.0;          // 0 = desconhecido
    int rating = 0;            // 0..5 estrelas

    // Identidade e estado de analise persistidos no SQLite (fonte da verdade
    // da biblioteca desde a Task 3). trackId = -1 significa "ainda nao
    // persistido". content_hash fica vazio ate o pipeline de hash (Task 7).
    juce::int64 trackId = -1;
    juce::String contentHash;
    juce::String analysisStatus = "not_analyzed";
    juce::String analysisError;

    Song() = default;
    explicit Song(const juce::File& f);

    // Aplica os metadados lidos do arquivo.
    void applyMetadata (const TrackMetadata& metadata);

    juce::String getDisplayName() const;

    // Duracao formatada, ex.: "3:45".
    juce::String getFormattedLength() const;
};
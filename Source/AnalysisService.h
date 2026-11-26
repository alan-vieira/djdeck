#pragma once

#include "LibraryDatabase.h"
#include "AnalysisResult.h"
#include "AnalysisCacheKey.h" // Assuming this is where the struct lives, or LibraryDatabase.h
#include "KeyAnalyzer.h"
#include "BeatThisFeatureExtractor.h"
#include "TrackAnalysisPipeline.h"
#include <memory>

// Define a wrapper for the service instance if needed, but for now, a singleton-like manager is fine.
class AnalysisService
{
public:
    // Constructor takes necessary dependencies
    AnalysisService(std::shared_ptr<LibraryDatabase> db,
                     std::shared_ptr<KeyAnalyzer> keyAnalyzer,
                     std::shared_ptr<BeatThisFeatureExtractor> bte,
                     std::shared_ptr<TrackAnalysisPipeline> pipeline);

    // Main entry point for analysis
    // Returns true if a usable result was generated or reused, false otherwise.
    [[nodiscard]] bool runAnalysis (juce::int64 trackId, const juce::File& trackFile);

    // Helper to get the cache key for a given file/model
    [[nodiscard]] AnalysisCacheKey generateCacheKey (const juce::File& trackFile) const;
    [[nodiscard]] bool runAnalysis (juce::int64 trackId, const juce::File& trackFile);

    // Helper to get the cache key for a given file/model
    [[nodiscard]] AnalysisCacheKey generateCacheKey (const juce::File& trackFile) const;

private:
    std::shared_ptr<LibraryDatabase> database;
    std::shared_ptr<KeyAnalyzer> keyAnalyzer;
    std::shared_ptr<BeatThisFeatureExtractor> bte;
    std::shared_ptr<TrackAnalysisPipeline> pipeline;

    // Internal method to run ML detection and build result struct
    [[nodiscard]] bool performMLAnalysis (const juce::File& trackFile, AnalysisResult& result);
};
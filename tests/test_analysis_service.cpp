// File: tests/test_analysis_service.cpp
// Task 8, Step 1: Test queue/callback flow.
#include "catch2/catch_test_macros.hpp"
#include "AnalysisService.h"
#include "LibraryDatabase.h"
#include "MockDependencies.h" // Assumes mocks for pipeline/BTE/KeyAnalyzer exist
#include <memory>

TEST_CASE("AnalysisService Queueing and Callback", "[analysis][task8]") {
    // Setup dependencies (using mocks for isolation)
    auto mockDb = std::make_shared<MockLibraryDatabase>();
    auto mockKey = std::make_shared<MockKeyAnalyzer>();
    auto mockBte = std::make_shared<MockBeatThisFeatureExtractor>();
    auto mockPipeline = std::make_shared<MockTrackAnalysisPipeline>();

    // Instantiate service
    AnalysisService service(mockDb, mockKey, mockBte, mockPipeline);
    service.initialise();

    // Setup callback mechanism
    std::atomic<bool> callbackReceived{false};
    AnalysisResult receivedResult;
    service.setCompletionCallback([&](const AnalysisResult& result) {
        receivedResult = result;
        callbackReceived = true;
    });

    // Track ID and dummy file path
    juce::int64 testTrackId = 999;
    juce::File dummyFile ("dummy_track.wav");
    juce::String dummyPath = "dummy_track.wav";

    // ACT: Submit job
    service.submit(testTrackId, dummyFile, dummyPath);

    // ASSERT: Wait for callback (must be asynchronous)
    // In a real test environment, we wait on a condition variable or poll gracefully.
    // For this test, we wait a short, fixed duration simulating async completion.
    juce::Thread::sleep(500);

    // ASSERT
    REQUIRE(callbackReceived.load() == true);
    REQUIRE(receivedResult.analysisStatus == "completed"); // Assuming mock returns success
    
    service.shutdown();
}
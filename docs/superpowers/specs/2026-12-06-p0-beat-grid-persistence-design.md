# P0 Beat Grid & Tempo Repair — Design

**Status:** Approved for implementation by the user on 2026-12-06 (`pode começar`).

**Scope:** P0 only — robust tempo estimation and persistence repair.

**Related approved specification:** `docs/superpowers/specs/2026-12-05-track-editor-beatsync-design.md`. This document does not rewrite it. It adds the executable repair slice that must be correct before the v0.8.0 editor/sync work is built on the detected grid.

---

## 1. Problem statement

The current analysis path has two independent defects:

1. `BeatThisDetector::computeBpmConfidence()` derives BPM from a log2 histogram and returns the **center** of the selected bin. It then applies a `[70,180]` octave preference after quantization.
2. `LibraryDatabase::persistAnalysisResult()` and `LibraryDatabase::replaceDetectedBeatGrid()` replace the ML-detected Dynamic grid with a Linear grid created from the scalar BPM.

The first defect changes the musical period. The second destroys the timestamps that were already correct and creates drift.

### 1.1 Verified current code

- `Source/BeatThisDetector.cpp:461-564` builds aliases, quantizes to 0.05 log2-BPM bins, returns the bin center, penalizes octave mass, and finally prefers `[70,180]`.
- `Source/LibraryDatabase.cpp:1103-1114` derives the active grid with `makeLinearGrid(result.beatGrid, result.beatGrid.bpm)`.
- `Source/LibraryDatabase.cpp:740-751` repeats the same Linear derivation in `replaceDetectedBeatGrid()`.
- `Source/AnalysisService.cpp:28` has `analyzerVersion = 1`; changing tempo semantics therefore requires a cache-version bump.

### 1.2 Verified real-library evidence

Read-only inspection of `%APPDATA%/djdeck/library.sqlite` on 2026-12-06 produced:

| Track | Detected grid | Measured interval evidence | Stored BPM |
|---|---:|---|---:|
| Pump Up The Jam | 446 Dynamic beats | mean 0.480898876 s → **124.766355 BPM** | 126.403324 BPM |
| Out Of Control | 957 Dynamic beats | trimmed core mean 0.454733333 s → **131.945463 BPM** | 130.860928 BPM |
| Hey Boy Hey Girl | 555 Dynamic beats | trimmed core mean 0.472358318 s → **127.022215 BPM** | 126.403324 BPM |

Out Of Control also contains a 0.08 s extra beat and an 8.64 s gap. Hey Boy Hey Girl contains a 29.86 s gap. These must be rejected as tempo evidence without deleting the timestamps from the Dynamic grid.

---

## 2. Goals

1. Derive BPM from the actual ML beat timestamps, not from a histogram-bin center.
2. Keep the detected Dynamic grid and its timestamps intact.
3. Make the detected Dynamic grid the active grid by default.
4. Preserve a user-edited active grid byte-for-byte across reanalysis.
5. Never combine a newly persisted BPM with an older grid when the new analysis has no valid grid.
6. Invalidate stale cached analyses and backfill existing detected grids deterministically.
7. Keep this slice UI-, sync-, key-, and DJBG-v2-independent.

## 3. Non-goals

- No new UI, Figma work, or Track Editor changes.
- No TAP, half/double controls, or provenance fields.
- No DJBG v2, meter inference, downbeat inference, or gap markers.
- No KeyNet/KeyAnalyzer changes.
- No changes to the audio engine, player speed, or sync mathematics.
- No hard BPM clamp in the automatic estimator.

---

## 4. Architecture

### 4.1 `TempoEstimator` — pure analysis component

Create:

- `Source/TempoEstimator.h`
- `Source/TempoEstimator.cpp`

The component has no ONNX, filesystem, database, GUI, or audio dependency. It consumes beat timestamps and returns a deterministic estimate.

```cpp
struct TempoEstimate
{
    double bpm = 0.0;
    double confidence = 0.0;
    juce::Array<double> alternatives;
    double octaveAmbiguity = 0.0;
    bool valid = false;
};

TempoEstimate estimateTempo (const juce::Array<double>& beatTimes,
                             const juce::Array<double>& downbeatTimes = {});
```

The public result intentionally keeps the musical period as the source of truth. `alternatives` and `octaveAmbiguity` expose harmonic alternatives for later UI; they do not silently rewrite the selected period.

### 4.2 Estimation algorithm

For valid, strictly increasing beat timestamps:

1. Compute positive adjacent intervals `dt[i]`.
2. Compute `medianDt`.
3. Define the core tolerance as:

   ```text
   tolerance = max(30 ms, 5% of medianDt)
   ```

   The 30 ms floor corresponds to the detector's 50 fps / 20 ms timestamp quantum and admits the ±20 ms quantization pattern without admitting half- or double-beat gaps.
4. Keep core intervals where `abs(dt - medianDt) <= tolerance`.
5. Require a strict majority of intervals in the core.
6. `periodSeconds = mean(coreIntervals)`.
7. `bpm = 60 / periodSeconds`, with no `[70,180]` clamp and no histogram quantization.
8. Confidence combines:
   - **coverage** = core intervals / all intervals;
   - **residual** = median absolute deviation of core intervals around their mean;
   - `confidence = coverage * max(0, 1 - 2 * residual / periodSeconds)`.
9. Harmonic alternatives are `bpm / 2` and `bpm * 2`, reported only when finite and positive.
10. `octaveAmbiguity` reports how closely a half/double candidate also explains the core; it does not override the selected timestamp-derived BPM.

This rejects:

- missing beats (approximately `2 * period`);
- extra subdivisions (approximately `period / 2`);
- long silence/gaps;
- isolated timestamp outliers.

It does not throw away the offending timestamps: they remain in the Dynamic grid.

### 4.3 Detector integration

`BeatThisDetector::detect()` calls `estimateTempo(beatTimes, downbeatTimes)` and stores the estimate in `BeatDetection`.

The old private `computeBpmConfidence()` implementation is removed rather than left as an unused alternative.

### 4.4 Persistence contract

The persisted model becomes:

```text
detected_grid = latest valid ML Dynamic grid
active_grid   = userEdited active grid, if one exists
              = otherwise the detected Dynamic grid
```

Rules:

- `persistAnalysisResult()` writes the valid detected Dynamic grid to `detected_grid`.
- If the existing `active_grid.source == userEdited`, preserve its encoded bytes exactly.
- Otherwise, `active_grid` is a byte-equivalent copy of the new detected Dynamic grid.
- `replaceDetectedBeatGrid()` follows the same rule.
- Linear grids are created only by an explicit user operation in the editor.

### 4.5 Reanalysis without a valid grid

If a new analysis has no valid detected grid but an existing grid exists:

- preserve the existing detected and active grids;
- preserve the previous analysis BPM/confidence/source pair rather than writing fallback BPM beside an older grid;
- still persist key, waveform, file snapshot, and analysis status.

If no grid exists, a valid fallback DSP BPM may be persisted normally because there is no older grid to contradict.

### 4.6 Cache version and backfill

Create `Source/AnalysisVersion.h` as the single source of truth:

```cpp
inline constexpr int currentAnalysisVersion = 2;
```

- `AnalysisService` uses this value in its cache key.
- `LibraryDatabase::open()` runs an idempotent, transactional backfill after schema initialization.
- For each existing row with a valid detected Dynamic grid:
  - recompute BPM/confidence from `detected_grid.beatTimesMs`;
  - rewrite `detected_grid` with the corrected estimate;
  - if `active_grid.source != userEdited`, replace it with the corrected detected Dynamic grid;
  - if `active_grid.source == userEdited`, preserve the active blob byte-for-byte;
  - update the matching detected-analysis BPM/confidence and analyzer version.
- Rows that cannot be decoded or estimated are left untouched and remain cache-stale.

No SQLite schema version bump is required: this is a data repair, not a schema change. The already-approved v0.8.0 schema work remains separate.

---

## 5. Error handling and invariants

| Condition | Required behaviour |
|---|---|
| Fewer than 2 positive intervals | invalid estimate; detector result remains invalid |
| Fewer than a strict majority in the core | invalid estimate |
| Non-finite BPM/confidence | invalid estimate; no persistence |
| Existing manual active grid | active blob bytes unchanged |
| No existing grid + valid fallback BPM | persist fallback BPM normally |
| Existing grid + invalid new grid | preserve prior BPM/grid pair; update other analysis fields |
| Corrupt existing DJBG blob during backfill | skip that row; do not abort opening the database |
| Backfill transaction failure | roll back the complete backfill and report database open failure |

---

## 6. Acceptance gates

### 6.1 Estimator

- Synthetic BPM: 60, 70, 90, 120, 128, 140, 150, 175, 180.
- Relative error below 0.2% after 20 ms timestamp quantization.
- No octave inversion.
- A missing beat does not halve/double BPM.
- One extra subdivision does not halve/double BPM.
- Long gaps do not contaminate BPM.
- Real interval distributions:
  - Pump Up The Jam ≈ 124.766 BPM;
  - Out Of Control ≈ 131.945 BPM;
  - Hey Boy Hey Girl ≈ 127.022 BPM.

### 6.2 Persistence

- New analysis without an existing active grid: detected and active are both Dynamic and contain the same timestamps.
- Existing manual active grid: active blob bytes unchanged.
- Existing automatic active grid: replaced by the new detected Dynamic grid.
- Reanalysis without a valid grid does not create a new BPM/grid mismatch.
- Backfill is idempotent and preserves manual active blobs byte-for-byte.

### 6.3 Repository gates

- Debug build and complete `djdeck_tests` suite.
- Release build and complete `djdeck_tests` suite.
- Synthetic gate passes in both configurations.
- Configure with `DJDECK_ENABLE_TESTS=OFF` succeeds.
- `git diff --check` succeeds.
- No new compiler warnings.

---

## 7. Delivery slicing

| Commit | Deliverable | Independently revertible? |
|---|---|---|
| 1 | Pure `TempoEstimator`, detector integration, synthetic/real-regression tests | Yes |
| 2 | Dynamic active-grid persistence and manual-edit preservation | Yes |
| 3 | Analyzer version bump and idempotent backfill | Yes |

UI/sync/key work starts only after these three gates pass.

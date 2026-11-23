# djdeck — Lightweight Offline Analysis: Algorithm & Test Strategy Review

> **Status:** proposal / review document. **No source file is modified by this document.** It is a contract for future work: implement only after the user approves the approach. Written in the spirit of `superpowers:writing-plans` (tasks with acceptance criteria, interfaces first) but deliberately stops at the plan because the task constraint is "do not modify files".

## 1. Goal

A single, dependency-free (C++17 / JUCE 9 only) offline analysis pipeline that, per track, produces: metadata (TagLib reuse), BPM with confidence, waveform peaks for Big/Mini waveform components, a beat phase/grid with downbeat, musical key via chroma/template correlation with Camelot code, and a per-module confidence + status model. All processing must be lightweight: bounded memory, one decode pass per track, reusable across BPM / peaks / key.

Existing pieces to build on (read-only in this plan):
- `Source/BpmDetector.{h,cpp}` — spectral-flux onset envelope + autocorrelation, first 30 s, 60–200 BPM, message-thread async wrapper.
- `Source/TagLibReader.{h,cpp}` + `TrackMetadata.h` — ID3/Vorbis/MP4/APE metadata, `key` in classical notation, `bpm`, `durationSeconds`, validity flags.
- `Source/CamelotKeyComponent.{h,cpp}` — Camelot badge UI; its `musicalKeyToCamelot` table is **incorrect** and must be replaced by the canonical 12×A/B table (Section 9).
- `BigWaveformComponent` / `MiniWaveformComponent` — already accept `juce::Array<BeatMarker>` beat grids; no offline peaks wired yet.
- Tests: Catch2 v3.5.2 suite under `tests/`, `DJDECK_ENABLE_TESTS`, `djdeck_tests.exe`.

## 2. Constraints (global, copied verbatim)

- C++17, JUCE 9 only — no new external dependencies (no essentia, librosa, aubio, FFTW).
- Offline / lightweight: bounded memory per track, one decode pass shared by every analyzer, cancelable, do not block the message thread.
- Deterministic: same file bytes → same results, run after run.
- Do not modify existing source files in this phase; new files only. Integration points with existing components are documented as read-only contracts.
- Key detection ≠ key lock / time-stretch (Section 6): analysis only *identifies* key; it never time-stretches or pitch-shifts audio.

## 3. Architecture — one decode, many analyzers

```
AnalysisRequest (file + options)
        |
        v
AnalysisService (job queue, background thread pool, results cache)
        |
        v
AnalysisJob per track:
   1. Open reader once (AudioFormatManager)  <--- SHARED DECODE
   2. Decode to mono mixdown in blocks (native or 22.05 kHz), first N seconds
      -> feed ALL analyzers block-by-block; never store full PCM vector
   3. Analyzers:
      - MetadataReader (TagLib)         [tag parse, no decode]
      - BpmAnalyzer (onset flux + autocorr)
      - PeakAnalyzer (RMS/peak envelope per column)
      - BeatGridAnalyzer (BPM + downbeat phase -> grid times)
      - ChromaKeyAnalyzer (chroma + 24 templates -> key + Camelot)
   4. AnalysisResult { status, confidence[per module], bpm, key, camelot,
                       peakEnvelope, beatGrid, diagnostics }
   5. Persist to LibraryStore XML + optional sidecar JSON
```

### Design units

| Unit | Responsibility | Depends on |
|---|---|---|
| `AnalysisResult` | Immutable result bundle: status, confidence map, BPM, key, Camelot, peak envelope, beat grid, errors | JUCE containers only |
| `AnalysisService` | Job queue, thread pool (size = hardware concurrency, capped 4), cache keyed by file + modification time, callback on completion | JUCE threads |
| `MetadataAnalyzer` | TagLib read (existing `TagLibReader`), normalize fields, set `MetadataStatus` | `TagLibReader` |
| `BpmAnalyzer` | Reuse `BpmDetector` core; add top-3 candidates, octave-error arbitration, confidence model | `BpmDetector` (unchanged core) |
| `PeakAnalyzer` | Decimated peak/RMS envelope per waveform column, shared with AudioThumbnail peak cache | JUCE DSP |
| `BeatGridAnalyzer` | BPM → grid period; downbeat phase from onset alignment; grid times + downbeat flags | BpmAnalyzer output |
| `ChromaKeyAnalyzer` | 12-bin chroma, segment median, 24 major/minor templates, key + Camelot + confidence | JUCE DSP FFT |
| `CamelotTable` | Canonical 12×A/B bidirectional table (Section 9), replaces ad-hoc logic in `CamelotKeyComponent` | none |

Each analyzer exposes:
```cpp
struct AnalyzerOutput { double confidence; bool reliable; std::string diagnostics; };
// e.g.
double analyzeBpm(const float* block, int n, double sampleRate, ...);  // block streaming or whole-signal
```

## 4. Module specs

### 4.1 Metadata (reuse TagLib, no change to TagLibReader)

- Read: title, artist, album, genre, comment, key (classical notation), year, track number, bpm (if tagged), duration, rating, hasTags/isValid.
- Status model: `TagAbsent` / `TagPresentUnreliable` / `TagReliable`. Confidence = 1.0 when TagLib reports a valid tag with the field present; 0.0 when absent.
- Precedence for display: audio-analysis BPM/key wins when tag value is missing or marked unreliable; tag value wins when analysis confidence is below threshold. Never overwrite tags on disk by default; write-back only via explicit user action (existing `writeMetadata` semantics: empty fields do not erase).
- Deterministic: TagLib parse is deterministic; cache by file path + last-modified timestamp.

### 4.2 BPM (refine existing `BpmDetector`, do not rewrite core)

Keep the existing pipeline (30 s mono, spectral flux FFT 2048/hop 128 Hann, normalized autocorrelation, 120 BPM log-normal prior, parabolic lag refinement). Add on top (new file, existing core untouched):

1. **Candidate set**: top-3 local peaks of the autocorrelation score, not just the best.
2. **Octave-error arbitration**: for each candidate BPM, also score BPM/2 and BPM×2 (and 3/2 ×2 for triplets) at the same lags; prefer the candidate whose confidence margin over its octave aliases is largest. This fixes "half-time/double-time" flips.
3. **Confidence** = `correlation(chosenLag) × tempoPrior(bpm) × clarity`, where `clarity = (bestPeak − secondPeak) / bestPeak` over non-aliased candidates. Range [0,1].
4. **Status**: `Reliable` if confidence ≥ 0.7; `Uncertain` if 0.4–0.7; `Failed` if < 0.4 or no valid peak (returns 0.0 today → keep 0.0 as sentinel).
5. Output `bpm`, `confidence`, `status`, plus the raw top-3 candidates for the beat-grid step.

Known limitation of current core to note (not fixed here): `detectAsync` runs `estimate()` on the message thread via `callAsync` — blocks UI. New `AnalysisService` runs analysis on background threads and posts only the result callback.

### 4.3 Waveform peaks (offline, wired to Big/Mini)

Big/Mini already declare `setBeatGrid(juce::Array<BeatMarker>)` and draw from `AudioThumbnail` (async, peaks cached in `AudioThumbnailCache`). Gap: no offline peaks are computed or supplied.

Plan:
- `PeakAnalyzer` consumes the same shared decode blocks used by BPM and emits a decimated envelope: one peak/RMS value per `columnCount` columns (e.g. 2 columns per pixel of the target waveform width, min/max pair per column for the classic "sample-and-hold" look).
- Reuse path: if `AudioThumbnailCache` already holds peaks for the file (from a prior load), read them instead of recomputing — **decode sharing #2**: zero additional decode, just copy `audioThumb.getPeakFile` data into the component's column envelope.
- Components keep their current API: analysis job calls `setBeatGrid(...)` and a new `setPeakEnvelope(const juce::AudioBuffer<float>&)` (or column-wise min/max vector) on the message thread after decode completes.
- Memory: envelope for a 10 min track at 2000 columns × 2 channels × 4 B ≈ 32 KB. Negligible.

### 4.4 Beat phase / grid

Input: BPM (from BpmAnalyzer) + onset envelope.

1. **Grid period**: `T = 60 / BPM` seconds.
2. **Phase / downbeat**: find the phase offset φ ∈ [0, T) that best aligns grid ticks with onset-envelope peaks. Method: circular cross-correlation of onset energy sampled on a grid of candidate phases (e.g. 48 phase candidates per period) over the first 8–16 bars; pick phase with max alignment score. The first downbeat = earliest strong onset after track start consistent with the chosen phase; mark every 4th beat `isDownbeat = true` (assume 4/4; expose a `timeSignature` hint defaulting to 4/4).
3. **Grid times**: `t_k = t0 + k·T` for k = 0 … duration/T, clamped to track duration; emit `BeatMarker{timeSeconds, isDownbeat}`.
4. **Confidence**: phase alignment score normalized [0,1] × BPM confidence. Status: Reliable if phase score ≥ 0.6 and BPM reliable.
5. Edge cases: no onsets (ambient/atmospheric) → grid empty, status Failed, confidence 0; very short tracks (< 2 bars) → grid marked Uncertain.

### 4.5 Key detection — chroma / template correlation (new file)

Pipeline (block-streamed, one pass over the shared decode):

1. **Front-end**: for each hop (e.g. 4096 samples @ 44.1 kHz ≈ 93 ms), compute magnitude spectrum (FFT 8192, Hann), map to 12 chroma bins with a standard log-frequency weighting (bass roll-off below ~40 Hz, treble smoothing above ~5 kHz to reduce noise bias).
2. **Temporal smoothing**: exponential smoothing (α ≈ 0.7) across frames to suppress transient noise.
3. **Segment aggregation**: split the analyzed window (first 60 s, or full track if shorter) into 4–8 equal segments; compute the **median** chroma vector per segment (median resists single loud outliers), then average segment vectors → track chroma profile `c[0..11]`, L1-normalized.
4. **Templates**: 24 templates — 12 major + 12 minor Krumhansl-Kessler / Temperley profiles, transposed to all 12 tonics. Template `T[k]` = expected chroma distribution for key k.
5. **Score**: Pearson correlation (or cosine similarity) between `c` and each template → 24 scores. Key = argmax.
6. **Confidence** = margin between best and second-best score, normalized: `(best − runnerUp) / (best + runnerUp)` clamped to [0,1]; plus a "flatness" penalty when all scores are similar (atonal/noise). Confidence [0,1].
7. **Output**: classical notation (`"C#m"`, `"Eb"`), Camelot code via Section 9 table, status (Reliable ≥ 0.6, Uncertain 0.35–0.6, Failed < 0.35 or silence).
8. **Determinism**: fixed FFT plan, fixed hop, no randomness, median not mean-of-random-subset.

### 4.6 Confidence & status model (track-level)

```cpp
enum class AnalysisStatus { Queued, Decoding, Analyzing, Done, Failed, Cancelled };
struct ModuleResult { double confidence; // 0..1
                      AnalysisStatus status; };
struct AnalysisResult {
    ModuleResult metadata, bpm, peaks, beatGrid, key;
    double bpm = 0.0;
    juce::String keyClassical;   // "C#m"
    juce::String camelot;        // "3A"
    juce::Array<BeatMarker> beatGrid;
    juce::AudioBuffer<float> peakEnvelope; // min/max per column
    juce::String diagnostics;
};
```

- Track-level status = `Done` only if all modules are `Done/Failed` with at least BPM or key `Reliable`; otherwise `Partial` / `Failed`.
- Confidence is per-module; UI shows `--` when `status != Reliable`, following existing placeholder convention.
- Results cached in `LibraryStore` XML (existing) plus optional sidecar `.djdeck-analysis.json`; cache key = file path + last-modified time + analysis version.

## 5. Key Lock / time-stretch vs key detection — boundary

These are **different layers** and must not be conflated:

| | Key Detection (this plan) | Key Lock / Time-Stretch |
|---|---|---|
| What it is | Offline analysis: identifies the musical key of a file | Playback DSP: changes tempo without changing pitch (time-stretch) or changes pitch without changing tempo (pitch shift / key lock) |
| Reads audio? | Yes, once, at import/analysis time | Yes, continuously on the playback path |
| Modifies audio? | No (read-only) | Yes (resampler / phase vocoder / granular on DeckPlayer output) |
| Produces | key name, Camelot code, confidence | pitch-corrected audio stream at new rate |
| Where it lives | `AnalysisService` / new analyzer files | `DeckPlayer` + mixer DSP (future work, out of scope) |
| Dependency | Key detection *feeds* key-lock UI (shows current key) | Key lock *consumes* detected key as a starting reference |

The analysis pipeline must not contain any time-stretch or pitch-shifting code. If the user later wants key lock, it is a DeckPlayer DSP feature that reads the detected key from `Song.key` / `TrackMetadata.key` — nothing in this plan touches the playback path.

## 6. Decode-sharing opportunities

1. **Single decode pass**: one `AudioFormatReader` per track; mono mixdown blocks feed BPM, peaks, chroma, and beat-grid analyzers simultaneously. Today `BpmDetector` decodes independently and `AudioThumbnail` decodes again — that duplication is eliminated.
2. **Thumbnail peak reuse**: Big/Mini already hold an `AudioThumbnail` with a disk cache. If peaks exist in `AudioThumbnailCache`, `PeakAnalyzer` copies them (no decode at all); otherwise it computes from the shared decode blocks and populates the thumbnail cache so the waveform components get their peaks "for free" on next load.
3. **TagLib first, audio second**: metadata duration and tagged BPM/key are read without any audio decode; audio analysis only runs when tags are missing/unreliable.
4. **Batch + concurrency**: job queue over `std::thread::hardware_concurrency()` workers (cap 4); each worker holds one reader at a time; memory bounded by per-track block buffer (~64 KB) + envelope state.
5. **Cache invalidation**: cache keyed by `{absolute path, last-modified time, analysis version}`; re-analyze only when the file changes.

## 7. Memory & time budgets (per track, worst case 10 min @ 44.1 kHz stereo)

| Item | Budget | Notes |
|---|---|---|
| Decode block buffer | 64 KB | 8192-sample stereo block, streamed; full PCM never resident |
| Analyzed window | first 60 s mono @ 22.05 kHz | 5.3 MB if buffered; preferred: stream blocks, keep only features |
| Onset envelope | ~40 KB | 30 s @ hop 128, float |
| Autocorrelation workspace | ~40 KB | envelope reused; lag window restricted to 60–220 BPM |
| Chroma frames | ~2 KB | 645 frames × 12 floats @ hop 4096 |
| Peak envelope | ~32 KB | 2000 columns × min/max × 2 ch × 4 B |
| **Peak RAM per track** | **< 8 MB** (buffered variant) / **~1 MB** (pure streaming) | |
| CPU time per track | **≈ 50–150 ms** on a modern desktop core | BPM ~20–60 ms, chroma ~10–30 ms, peaks ~10 ms |
| Batch 1000 tracks | ~100 s single core; parallel across cores | Background queue, UI never blocked |

The current `BpmDetector` reads 30 s into a full `std::vector<float>` mono (≈ 5.3 MB @ 44.1 kHz) — acceptable for a single track but the shared pipeline should stream blocks instead to keep the batch case bounded.

## 8. Test strategy

### 8.1 Deterministic synthetic tests (all in `tests/`, Catch2, seeded/fixed signals)

No randomness (or fixed-seed PRNG), same binary input → same output every run.

| Test ID | Input (synthetic WAV, generated in-test) | Expected | Tolerance / assertion |
|---|---|---|---|
| T-BPM-01 | Click train: 10 ms clicks at exactly 128 BPM, 30 s, 44.1 kHz, + low fixed-seed noise | 128 BPM | \|bpm − 128\| < 0.5, status Reliable |
| T-BPM-02 | Click train at 90 / 140 / 170 / 200 BPM | exact BPM | \|Δbpm\| < 0.5 each |
| T-BPM-03 | Click train with strong every-4th accent (suggests half-time) | 128 BPM (not 64) | bpm ∈ [120, 136], octave-arbitration exercised |
| T-BPM-04 | Phase-shifted clicks (first click at t = 0.373 s) | same BPM as T-BPM-01 | Δbpm < 0.1 — phase invariance |
| T-BPM-05 | Silence 10 s | 0.0 / Failed | status Failed, confidence 0 |
| T-BPM-06 | Pink noise only (fixed seed) | 0.0 or Uncertain | no crash; confidence < 0.4 |
| T-BPM-07 | Short file 3 s @ 128 BPM | 128 or Uncertain | no crash; graceful degradation |
| T-BPM-08 | Stereo file, L = clicks, R = different clicks | downmix works | BPM matches L-channel train |
| T-BPM-09 | Sample rates 44.1 / 48 / 96 kHz | correct BPM at each | no resampling assumptions |
| T-PEAK-01 | Sine sweep + silence | envelope non-empty, min/max sane | envelope columns == requested; all finite |
| T-PEAK-02 | Silence | flat envelope | max == 0 |
| T-GRID-01 | Click train 128 BPM, 60 s | grid period 0.46875 s | \|period − 60/128\| < 0.005; downbeat every 4th |
| T-GRID-02 | Phase-shifted clicks | grid aligned to clicks | mean |t_k − nearest click| < 5 ms |
| T-KEY-01 | Synthesized C major chord progression (tonic/dominant/subdominant partials), harmonic timbre | key = C major / Camelot 3B (verify vs canonical table) | exact match |
| T-KEY-02 | A minor progression | A minor / 11A | exact match |
| T-KEY-03 | Chroma template sweep: each of 24 keys synthesized from its own template | round-trip ≥ 22/24 correct, others within 1 Camelot step | margin-based confidence high |
| T-KEY-04 | Noise / atonal | Failed or Uncertain | confidence < 0.35 |
| T-KEY-05 | Determinism: same file analyzed twice | bit-identical results | == on bpm, key, camelot, confidence |
| T-CAMELOT-01 | Full 24-entry canonical table round trip (classical → Camelot → classical) | identity for all 24 | exact string match |
| T-CAMELOT-02 | Enharmonics: C#m ↔ Db major aliases, Bb ↔ A#, etc. | consistent mapping | per alias table |
| T-CAMELOT-03 | Garbage input ("", "XYZ", "C##m") | unknown → 0 / "--" | no crash, false returned |
| T-SHARE-01 | One decode feeds BPM + peaks + key on same reader | results consistent | no second decode observed (mock reader count == 1) |
| T-CONC-01 | 64 tracks analyzed concurrently on queue | all Done/Failed, no deadlock | completion within budget; thread sanitizer clean |

### 8.2 Contract tests for existing code (unchanged files)

Keep existing `tests/test_bpm_detector.cpp` tests passing (128/90/170 BPM clicks, silence → 0.0). New tests exercise the **added** candidate/arbitration/confidence layer via a new analyzer wrapper, without touching `BpmDetector` core.

### 8.3 Golden / integration tests (non-deterministic, labeled)

Real tracks with known BPM/key (from tagged library). Assert within tolerance (±1 BPM, key match or Camelot neighbor). These live behind a `DJDECK_TEST_GOLDEN` flag and require sample audio files checked into `tests/audio/` (LFS) — not part of deterministic CI.

### 8.4 Where tests hook into the build

- Add `tests/test_analysis_service.cpp`, `tests/test_bpm_analyzer.cpp`, `tests/test_chroma_key.cpp`, `tests/test_camelot_table.cpp`, `tests/test_peak_analyzer.cpp` to `djdeck_tests` sources in `CMakeLists.txt` (plan-only: document the exact `target_sources` additions; no file edited here).
- `tests/main.cpp` already initializes JUCE — reuse as-is.
- Deterministic suite must run in debug and release; golden suite optional.

### 8.5 Acceptance criteria for the analysis feature (when implemented)

- Every synthetic test above passes deterministically (5 consecutive runs, identical output).
- Per-track analysis < 200 ms p99 on reference hardware; peak RAM < 8 MB.
- UI never blocks: `estimate()` never invoked on the message thread; callbacks posted via `MessageManager::callAsync` with the result struct.
- Camelot badge shows canonical codes only; existing `CamelotKeyComponent` tests (if any) updated to the canonical table — read-only note: `CamelotKeyComponent.cpp` will need the table swap in a later change.

## 9. Canonical Camelot 12×A/B table (the fix)

Current `camelotWheel` in `CamelotKeyComponent.cpp` has wrong entries (e.g. 1B minor/major fields swapped, 4A/4B mismatch). Replace ad-hoc matching with the canonical Mixed In Key table (same number = relative minor/major; A = minor, B = major; ascending numbers = ascending fifths):

| # | A (minor) | B (major) | # | A (minor) | B (major) |
|---|-----------|-----------|---|-----------|-----------|
| 1 | Bm | D | 7 | Fm | Ab |
| 2 | F#m | A | 8 | Cm | Eb |
| 3 | C#m | E | 9 | Gm | Bb |
| 4 | G#m | B | 10 | Dm | F |
| 5 | D#m | F# | 11 | Am | C |
| 6 | A#m | C# | 12 | Em | G |

Implementation spec (new `CamelotTable` unit, used by `CamelotKeyComponent`):
- Bidirectional maps: classical (normalized, enharmonic-aware) ↔ Camelot `{number, letter}`.
- Accepted spellings: C, C#/Db, D, D#/Eb, E, F, F#/Gb, G, G#/Ab, A, A#/Bb, B; suffixes `m`, `min`, `maj`; case-insensitive.
- Unknown input → `{0, ' '}`, `"--"` badge (existing behavior preserved).
- Unit test T-CAMELOT-01 asserts all 24 entries both directions.

Note: display spelling (sharps vs flats) to be harmonized with the existing wheel's spellings at implementation time; the numeric/letter mapping above is canonical.

## 10. File map

**New files (to be created after approval):**
- `Source/AnalysisResult.h` — result bundle + status model
- `Source/AnalysisService.h/.cpp` — job queue, thread pool, cache
- `Source/BpmAnalyzer.h/.cpp` — BPM confidence layer over existing `BpmDetector`
- `Source/PeakAnalyzer.h/.cpp` — waveform column envelope
- `Source/BeatGridAnalyzer.h/.cpp` — phase, downbeat, grid times
- `Source/ChromaKeyAnalyzer.h/.cpp` — chroma + templates + key
- `Source/CamelotTable.h/.cpp` — canonical 12×A/B table
- `tests/test_analysis_service.cpp`, `tests/test_bpm_analyzer.cpp`, `tests/test_chroma_key.cpp`, `tests/test_camelot_table.cpp`, `tests/test_peak_analyzer.cpp`, `tests/test_beat_grid.cpp`
- `tests/audio/` — synthetic fixtures are generated in-test (no binary assets needed for deterministic suite)

**Integration points (read-only in this plan — no edits now):**
- `Source/BpmDetector.{h,cpp}` — core reused unchanged; async wrapper moves to background thread in `AnalysisService`
- `Source/TagLibReader.{h,cpp}`, `TrackMetadata.h` — reused unchanged
- `Source/CamelotKeyComponent.{h,cpp}` — consumes `CamelotTable` (table swap in a later change)
- `Source/BigWaveformComponent.{h,cpp}`, `MiniWaveformComponent.{h,cpp}` — consume `setPeakEnvelope` + `setBeatGrid` from analysis results
- `Source/Song.h/.cpp`, `Source/LibraryStore.{h,cpp}` — persist analysis results alongside metadata
- `CMakeLists.txt` — add new sources + test files to `djdeck_tests`

## 11. Risks & open questions

- **Octave errors**: 120 BPM prior suppresses half-time but does not eliminate; the top-3 + alias arbitration in §4.2 mitigates. Golden tracks will reveal residual error rate.
- **Downbeat assumption**: 4/4 fixed phase detection is a heuristic; waltzes/6-8 tracks may mark wrong downbeats. Expose `timeSignature` override later.
- **Key of EDM/drone tracks**: single-chord tracks correlate strongly with multiple templates → low margin → Uncertain; acceptable.
- **Cache correctness**: file modified-time granularity on network/NAS drives; fall back to full path + size + re-analyze on mismatch.
- **Open question**: should analysis run on import (library add) or lazily on first deck load? Recommend: on import, background, cancelable, with "analyze now" command.
- **Open question**: confidence thresholds (0.7 / 0.4 / 0.6 / 0.35) are starting values; tune against golden tracks.

## 12. Next steps

1. Review this document (algorithms, table, budgets, test list).
2. On approval: create the new files (Section 10), add tests to `CMakeLists.txt`, run `djdeck_tests`, then wire `AnalysisService` into `DeckPlayer`/`LibraryComponent` and the waveform components.
3. The Camelot converter fix (Section 9) can land independently as a bug fix with T-CAMELOT-01/T-02/T-03.

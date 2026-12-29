#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include <juce_core/juce_core.h>

#include <vector>

#include "LibraryDatabase.h"
#include "Song.h"
#include "AnalysisResult.h"
#include "BeatGrid.h"

using Catch::Approx;

//==============================================================================
// T6 — Property-based para DB/cache (plano de testes
// .hermes/plans/2026-12-28_202113-test-strategy-djdeck.md).
//
// Invariantes de round-trip e coerencia de cache PARA LA dos casos pontuais
// ja corrigidos (A4/A5/M5/M7 em test_library_database.cpp). A diferenca: os
// inputs vem de GERADORES SEMEADOS adversariais (unicode, vazio, muito longo,
// chars especiais, hash trocado mantendo size/mtime, truncamento), e as
// invariantes sao afirmadas sobre MUITAS faixas/ops, nao um caso fixo.
//
// Semente fixa -> corrida reproduzivel (criterio de aceicao do T6).
// Tags [library][prop]; gate: djdeck_tests.exe "[library][prop]".
//
// Invariantes cobertos:
//  1. upsert->load preserva todos os campos (round-trip adversarial).
//  2. cache de analise: so reutiliza com o MESMO hash; conteudo alterado
//     (incl. truncamento, e a licao do A5: hash trocado MANTENDO size/mtime)
//     deixa de ser reutilizavel e nao ha linha mista (A4).
//  3. playlists: add/remove/re-add -> ordem persistida estavel (M8).
//  4. migracao -> SQLite idempotente (rodar duas vezes nao duplica).
//
// Literais: ASCII com escapes \uXXXX (a guarda [utf8] exige source ASCII;
// com /utf-8 do MSVC os escapes viram UTF-8 e juce::String(const char*)
// decodifica UTF-8, logo os caracteres adversariais sobrevivem ao round-trip).
//==============================================================================

namespace
{
//==============================================================================
// LCG semeado (Numerical Recipes) — determinístico e reprodutível.
struct PropRng
{
    juce::uint32 state;
    explicit PropRng (juce::uint32 seed) noexcept : state (seed != 0u ? seed : 1u) {}
    juce::uint32 next() noexcept { state = state * 1664525u + 1013904223u; return state; }
    juce::uint32 below (juce::uint32 n) noexcept { return n == 0u ? 0u : next() % n; }
    double unit() noexcept { return static_cast<double> (next()) / 4294967296.0; }
};

//==============================================================================
// Fragmentos adversariais realistas (escapes ASCII — ver nota no topo).
// Cobre: vazio, acentuado (pt), CJK, apostrofo/aspas/backslash/% (hostis a
// encoding), emoji (par de surrogate UTF-16), tab/newline.
const char* const kAdversarialFragments[] = {
    "", "A", "x",
    "M\u00fasicas", "\u00c1lvaro", "Caf\u00e9", "na\u00efve", "A\u00e7\u00e3o",
    "\u4e2d\u6587\u6807\u9898", "\u65e5\u672c\u8a9e", "\ud55c\uad6d\uc5b4",
    "Don't", "Rock & Roll", "T\u00edtulo \"quotes\"", "bar\\slash",
    "100%", "emoji \U0001F3A7\U0001F3B5", "tab\there", "nl\nhere", " leading", "trailing ",
    "\u00dcn\u00efc\u00f6d\u00e9 T\u00eftle", "O'Brien", "Smith; DROP", "50% \"&\"",
    "\u00a1Exclamaci\u00f3n!", "\u00f1and\u00fa",
};
constexpr int kAdversarialCount = static_cast<int> (sizeof (kAdversarialFragments)
                                                      / sizeof (kAdversarialFragments[0]));

juce::String adversarialString (PropRng& rng, int maxExtra = 40)
{
    const int kind = static_cast<int> (rng.next() % 4u);
    if (kind == 0)   // fragmento do pool
        return juce::String (kAdversarialFragments[rng.below (static_cast<juce::uint32> (kAdversarialCount))]);
    if (kind == 1)   // vazio
        return juce::String();
    if (kind == 2)   // muito longo: pecas ASCII/acentuadas ate' dar tamanho
    {
        static const char* const pieces[] = { "abcdefghij", "klmnopqrst",
                                              "\u00e1\u00e9\u00ed", "uvwxyz0123", "ABCDEFGHIJKLMNOP" };
        const int numPieces = 8 + static_cast<int> (rng.next() % 20u);   // 8..27 pecas
        juce::String s;
        for (int i = 0; i < numPieces; ++i)
            s += juce::String (pieces[rng.below (5u)]);
        return s;
    }
    // combina dois fragmentos
    return juce::String (kAdversarialFragments[rng.below (static_cast<juce::uint32> (kAdversarialCount))])
         + juce::String (kAdversarialFragments[rng.below (static_cast<juce::uint32> (kAdversarialCount))]);
}

//==============================================================================
juce::File tempDbFile (const juce::String& name)
{
    auto file = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile (name);
    file.deleteFile();
    return file;
}

// Faixa adversarial com path único (o path é a chave do upsert).
Song makeAdversarialSong (PropRng& rng, int index)
{
    Song s { juce::File ("lib/track_" + juce::String (index) + ".mp3") };
    s.title       = adversarialString (rng);
    s.artist      = adversarialString (rng);
    s.album       = adversarialString (rng);
    s.genre       = adversarialString (rng);
    s.key         = adversarialString (rng, 8);
    s.keyCamelot  = adversarialString (rng, 4);
    s.year        = adversarialString (rng, 4);
    s.trackNumber = adversarialString (rng, 4);
    // bpm: 0 (desconhecido) ou positivo fracionário; rating 0..5; duração variada.
    s.bpm = (rng.below (4u) == 0u) ? 0.0 : 40.0 + rng.unit() * 200.0;
    s.rating = static_cast<int> (rng.next() % 6u);
    s.lengthInSeconds = rng.unit() * 600.0;
    // contentHash adversarial (unicode/vazio/longo) — o upsert persiste o não-vazio.
    s.contentHash = adversarialString (rng, 20);
    return s;
}

// Resultado de análise sintético PERSISTÍVEL (grade válida + waveform), como
// persistAnalysisResult exige (sem waveform a transação aborta).
AnalysisResult makePersistableResult (juce::int64 trackId, const juce::String& path,
                                      const juce::String& hash, double bpm)
{
    AnalysisResult r;
    r.trackId = trackId;
    r.filePath = path;
    r.contentHash = hash;
    r.bpm = bpm;
    r.bpmConfidence = 0.9;
    r.bpmSource = "beat_this_ml";
    r.keyClassical = "C major";
    r.keyCamelot = "8B";
    r.keyConfidence = 0.8;
    r.beatGrid.mode = BeatGridMode::dynamic;
    r.beatGrid.source = BeatGridSource::detected;
    r.beatGrid.bpm = bpm;
    r.beatGrid.confidence = 0.9;
    r.beatGrid.beatTimesMs.addArray ({ 0, 469, 938, 1406 });
    r.beatGrid.downbeatFlags.addArray ({ true, false, false, false });
    r.waveformSamplesPerPoint = 1024;
    r.waveformNumChannels = 2;
    r.waveformSampleRate = 44100;
    r.waveformTotalSamples = 4096;
    juce::MemoryBlock peaks;
    peaks.append ("jatm", 4);
    for (int i = 0; i < 32; ++i)
        peaks.append (&i, sizeof (i));
    r.waveformPeaks = peaks;
    return r;
}

AnalysisCacheKey makeCacheKey (const juce::String& hash, juce::int64 size, juce::int64 mtime)
{
    AnalysisCacheKey k;
    k.fileSize = size;
    k.fileMtimeMs = mtime;
    k.analyzerVersion = 3;
    k.modelId = "openkeyscan3";
    k.modelVersion = "1.0";
    k.contentHash = hash;
    return k;
}
} // namespace

//==============================================================================
// Invariante 1 — round-trip upsert->load preserva todos os campos, com inputs
// adversariais (unicode, vazio, longos, chars especiais).
//==============================================================================
TEST_CASE ("Property: upsert->load preserva todos os campos da faixa", "[library][prop]")
{
    PropRng rng (0x5EED1001u);   // semente fixa
    const auto file = tempDbFile ("djdeck_t6_roundtrip.sqlite");
    LibraryDatabase db;
    REQUIRE (db.open (file));

    constexpr int kTracks = 60;
    juce::Array<Song> generated;
    for (int i = 0; i < kTracks; ++i)
    {
        auto s = makeAdversarialSong (rng, i);
        generated.add (s);
        REQUIRE (db.upsertTrack (s) > 0);
    }

    auto loaded = db.loadTracks();
    REQUIRE (loaded.size() == kTracks);

    // Compara por path (a ordem de loadTracks não é garantida).
    for (const auto& expected : generated)
    {
        bool matched = false;
        for (const auto& actual : loaded)
        {
            if (actual.file.getFullPathName() != expected.file.getFullPathName())
                continue;
            matched = true;
            CHECK (actual.title == expected.title);
            CHECK (actual.artist == expected.artist);
            CHECK (actual.album == expected.album);
            CHECK (actual.genre == expected.genre);
            CHECK (actual.key == expected.key);
            CHECK (actual.year == expected.year);
            CHECK (actual.trackNumber == expected.trackNumber);
            CHECK (actual.bpm == Approx (expected.bpm));
            CHECK (actual.rating == expected.rating);
            CHECK (actual.lengthInSeconds == Approx (expected.lengthInSeconds));
            CHECK (actual.contentHash == expected.contentHash);
            break;
        }
        REQUIRE (matched);   // cada faixa gerada tem de aparecer no load
    }

    db.close();
    file.deleteFile();
}

//==============================================================================
// Invariante 2 — cache de análise: só reutiliza com o MESMO content hash.
// Conteúdo alterado (truncamento; e a lição do A5: hash trocado MANTENDO
// size/mtime) deixa de ser reutilizável; sem linha mista (A4).
//==============================================================================
TEST_CASE ("Property: cache de análise só reutiliza com o mesmo hash (A4/A5)", "[library][prop]")
{
    PropRng rng (0xCAFE2002u);
    const auto file = tempDbFile ("djdeck_t6_cache.sqlite");
    LibraryDatabase db;
    REQUIRE (db.open (file));

    constexpr int kTracks = 40;
    for (int i = 0; i < kTracks; ++i)
    {
        const juce::String path = "cache/track_" + juce::String (i) + ".mp3";
        Song s { juce::File (path) };
        s.title = "T" + juce::String (i);
        s.contentHash = "hash-A-" + juce::String (i);
        const auto trackId = db.upsertTrack (s);
        REQUIRE (trackId > 0);

        // 1a análise (hash A), persistível.
        auto keyA = makeCacheKey ("hash-A-" + juce::String (i), 1000 + i, 1000);
        auto resultA = makePersistableResult (trackId, path, "hash-A-" + juce::String (i), 120.0 + i);
        REQUIRE (db.persistAnalysisResult (trackId, resultA, keyA));
        REQUIRE (db.hasReusableAnalysis (trackId, keyA));   // mesmo hash -> reutiliza

        // Mudança de conteúdo, três modos adversariais:
        //  (a) truncamento: size/mtime/hash novos;
        //  (b) A5: hash novo com size/mtime IGUAIS (só o hash apanha);
        //  (c) reanálise sem grade (fallback) sobre conteúdo novo.
        const int mode = static_cast<int> (rng.next() % 3u);
        auto keyB = makeCacheKey ("hash-B-" + juce::String (i),
                                  mode == 1 ? keyA.fileSize   : 2048 + i,   // (b) mantém size
                                  mode == 1 ? keyA.fileMtimeMs : 2000);     // (b) mantém mtime
        auto resultB = makePersistableResult (trackId, path, "hash-B-" + juce::String (i), 90.0);
        if (mode == 2)   // (c) fallback sem grade
        {
            resultB.bpmSource = "fallback_dsp";
            resultB.beatGrid = BeatGrid{};
        }
        REQUIRE (db.persistAnalysisResult (trackId, resultB, keyB));

        // Coerência de cache: a chave nova bate, a antiga NÃO (conteúdo mudou).
        REQUIRE (db.hasReusableAnalysis (trackId, keyB));
        REQUIRE_FALSE (db.hasReusableAnalysis (trackId, keyA));

        // Sem linha mista (A4): o BPM persistido é o do conteúdo NOVO (90), não
        // o par antigo (120+i). O hash não é afirmado aqui porque
        // loadAnalysisResult não o devolve — ele vive na chave de cache / na
        // tabela tracks, e a sua coerência já está provada pelos dois
        // hasReusableAnalysis acima (incl. o modo A5: size/mtime iguais com
        // hash diferente -> a chave antiga deixa de bater).
        AnalysisResult persisted;
        REQUIRE (db.loadAnalysisResult (trackId, persisted));
        CHECK (persisted.bpm == Approx (90.0));
    }

    db.close();
    file.deleteFile();
}

//==============================================================================
// Invariante 3 — playlists: ordem persistida estável sob add/remove/re-add
// (M8). Duplicata ignorada; remoção não renumera; ordem de inserção mantém-se.
//==============================================================================
TEST_CASE ("Property: ordem de playlist estável sob add/remove (M8)", "[library][prop]")
{
    PropRng rng (0xBEEF3003u);
    const auto file = tempDbFile ("djdeck_t6_playlist.sqlite");
    LibraryDatabase db;
    REQUIRE (db.open (file));

    // N faixas reais (paths únicos) para associar.
    constexpr int kTracks = 30;
    juce::Array<juce::int64> trackIds;
    for (int i = 0; i < kTracks; ++i)
    {
        Song s { juce::File ("pl/track_" + juce::String (i) + ".mp3") };
        s.title = "T" + juce::String (i);
        trackIds.add (db.upsertTrack (s));
    }

    const auto playlistId = db.createPlaylist ("Property Set", 0);
    REQUIRE (playlistId > 0);

    // Insere numa ordem semeada (permutação), sem duplicatas.
    juce::Array<juce::int64> insertionOrder;
    {
        std::vector<int> pool;
        for (int i = 0; i < kTracks; ++i) pool.push_back (i);
        for (int i = pool.size() - 1; i > 0; --i)   // Fisher-Yates semeado (swap manual)
        {
            const int j = static_cast<int> (rng.below (static_cast<juce::uint32> (i + 1)));
            const int tmp = pool[i];
            pool[i] = pool[j];
            pool[j] = tmp;
        }
        for (int idx : pool)
        {
            insertionOrder.add (trackIds.getReference (idx));
            REQUIRE (db.addTracksToPlaylist (playlistId, { trackIds.getReference (idx) }));
        }
        // Duplicata: reinserir o primeiro não muda a ordem nem duplica.
        REQUIRE (db.addTracksToPlaylist (playlistId, { insertionOrder[0] }));
    }

    auto order = db.loadPlaylistTrackIds (playlistId);
    REQUIRE (order.size() == kTracks);
    for (int i = 0; i < kTracks; ++i)
        CHECK (order.getReference (i) == insertionOrder.getReference (i));   // ordem de inserção

    // Remove alguns (ordem semeada): os restantes mantêm a ordem relativa,
    // sem renumeração (M8).
    juce::Array<juce::int64> expected;
    for (int i = 0; i < kTracks; ++i)
    {
        if (rng.below (3u) == 0u)   // ~1/3 removido
            REQUIRE (db.removeTrackFromPlaylist (playlistId, insertionOrder.getReference (i)));
        else
            expected.add (insertionOrder.getReference (i));
    }

    order = db.loadPlaylistTrackIds (playlistId);
    REQUIRE (order.size() == expected.size());
    for (int i = 0; i < expected.size(); ++i)
        CHECK (order.getReference (i) == expected.getReference (i));   // ordem relativa estável

    db.close();
    file.deleteFile();
}

//==============================================================================
// Invariante 4 — migração idempotente: importar um lote duas vezes não
// duplica; com banco já contido, a migração devolve 0 (biblioteca é autoridade).
//==============================================================================
TEST_CASE ("Property: migração é idempotente (duas passagens não duplicam)", "[library][prop]")
{
    PropRng rng (0xF00D4004u);
    const auto file = tempDbFile ("djdeck_t6_migration.sqlite");
    LibraryDatabase db;
    REQUIRE (db.open (file));

    constexpr int kTrials = 12;
    for (int trial = 0; trial < kTrials; ++trial)
    {
        // Lote de faixas com metadados adversariais + path único por trial.
        const int n = static_cast<int> (rng.below (8u));   // 0..7 faixas por lote
        juce::Array<Song> batch;
        for (int i = 0; i < n; ++i)
        {
            auto s = makeAdversarialSong (rng, trial * 100 + i);
            s.file = juce::File ("mig/" + juce::String (trial) + "_" + juce::String (i) + ".mp3");
            batch.add (s);
        }

        const auto before = db.loadTracks().size();
        const int imported = db.migrateFromXml (batch);
        // Ou importa tudo o lote (banco vazio), ou 0 (banco já contido — a
        // biblioteca existente é a autoridade). Nunca mistura.
        if (before == 0)
            CHECK (imported == n);
        else
            CHECK (imported == 0);

        // Idempotência: rodar de novo não duplica.
        CHECK (db.migrateFromXml (batch) == 0);

        const auto after = db.loadTracks().size();
        if (before == 0)
            CHECK (after == n);
        else
            CHECK (after == before);   // inalterado
    }

    db.close();
    file.deleteFile();
}
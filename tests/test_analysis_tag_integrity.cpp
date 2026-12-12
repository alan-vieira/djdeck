#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include "AnalysisResult.h"
#include "BeatGrid.h"
#include "LibraryDatabase.h"
#include "Song.h"

#include <juce_core/juce_core.h>

using Catch::Approx;

//==============================================================================
// A tag do ficheiro (tracks.tagged_bpm / tracks.tagged_key) e o resultado da
// analise (analysis_results.*) sao DUAS coisas. A M5 fixou isto no caminho da
// biblioteca (upsertTrack preserva a tag byte a byte) e o teste da M5 em
// test_hotfix.cpp fixa a intencao:
//
//     "o resultado da analise vive em analysis_results, nao em
//      tagged_bpm/tagged_key"
//
// Falta fixar a MESMA intencao no caminho da ANALISE
// (LibraryDatabase::persistAnalysisResult), que hoje escreve a analise por
// cima das duas colunas da tag. Enquanto o fizer, a biblioteca perde a unica
// referencia independente que tem: a tag que veio do ficheiro.
//
// Este ficheiro fecha essa metade. RED primeiro: com o codigo anterior, a
// assercao sobre as colunas da tag falha (a analise sobrescreve-as).
//==============================================================================

namespace
{
juce::File tempDbFile (const juce::String& name)
{
    auto file = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile (name);
    file.deleteFile();
    return file;
}

// Le uma coluna REAL da linha da faixa — nao o valor que o loadTracks escolhe
// para a UI (onde a analise tem prioridade sobre a tag). A assercao e sobre a
// coluna do banco, por isso le-se a coluna.
bool readTrackColumn (LibraryDatabase& db, juce::int64 trackId,
                      const juce::String& column, juce::String& out)
{
    Statement s;
    if (! db.prepare ("SELECT " + column + " FROM tracks WHERE id = ?", s))
        return false;
    if (! s.bindInt64 (1, trackId))
        return false;
    if (! s.step())
    {
        s.reset();
        return false;
    }
    out = s.columnText (0);
    s.reset();
    return true;
}

bool readTrackBpm (LibraryDatabase& db, juce::int64 trackId, double& out)
{
    Statement s;
    if (! db.prepare ("SELECT tagged_bpm FROM tracks WHERE id = ?", s))
        return false;
    if (! s.bindInt64 (1, trackId))
        return false;
    if (! s.step())
    {
        s.reset();
        return false;
    }
    out = s.columnDouble (0);
    s.reset();
    return true;
}

// Uma faixa com a tag do ficheiro: BPM=100.0 e tom "C#m" (notacao classica).
juce::int64 insertTaggedTrack (LibraryDatabase& db)
{
    Song song { juce::File ("C:/musicas/tag_integrity.mp3") };
    song.title = "Faixa da tag";
    song.bpm = 100.0;      // valor que veio da tag do ficheiro
    song.key = "C#m";      // valor que veio da tag do ficheiro
    return db.upsertTrack (song);
}

// Resultado de analise completo o suficiente para persistir (a persistencia
// recusa um resultado sem waveform).
AnalysisResult makeAnalysisResult (juce::int64 trackId)
{
    AnalysisResult r;
    r.trackId = trackId;
    r.filePath = "C:/musicas/tag_integrity.mp3";
    r.contentHash = "0123456789abcdef";
    r.bpm = 128.0;
    r.bpmConfidence = 0.9;
    r.bpmSource = "beat_this_ml";
    r.keyClassical = "D#m";
    r.keyCamelot = "4B";
    r.keyConfidence = 0.87;

    BeatGrid grid;
    grid.mode = BeatGridMode::dynamic;
    grid.source = BeatGridSource::detected;
    grid.bpm = r.bpm;
    grid.confidence = r.bpmConfidence;
    grid.firstDownbeatMs = 0;
    grid.beatTimesMs.addArray ({ 0, 469, 938, 1406 });
    grid.downbeatFlags.addArray ({ true, false, false, false });
    r.beatGrid = grid;

    r.waveformPeaks.setSize (64);
    r.waveformSamplesPerPoint = 1024;
    r.waveformNumChannels = 2;
    r.waveformSampleRate = 44100;
    r.waveformTotalSamples = 44100;
    return r;
}
} // namespace

//==============================================================================
// A analise nao escreve por cima da tag do ficheiro.
//==============================================================================
TEST_CASE ("Analise preserva tagged_bpm e tagged_key do ficheiro",
           "[Database][analise][tag]")
{
    auto file = tempDbFile ("djdeck_analysis_tag_integrity.sqlite");
    LibraryDatabase db;
    REQUIRE (db.open (file));

    const auto trackId = insertTaggedTrack (db);
    REQUIRE (trackId > 0);

    // Antes: a tag esta la como veio do ficheiro.
    juce::String keyBefore;
    double bpmBefore = 0.0;
    REQUIRE (readTrackColumn (db, trackId, "tagged_key", keyBefore));
    REQUIRE (readTrackBpm (db, trackId, bpmBefore));
    REQUIRE (bpmBefore == Approx (100.0));
    REQUIRE (keyBefore == "C#m");

    AnalysisCacheKey cacheKey;
    cacheKey.fileSize = 1000;
    cacheKey.fileMtimeMs = 2000;
    cacheKey.analyzerVersion = 1;
    cacheKey.modelId = "beat_this_small0";
    cacheKey.modelVersion = "1.0";
    cacheKey.contentHash = "0123456789abcdef";

    REQUIRE (db.persistAnalysisResult (trackId, makeAnalysisResult (trackId), cacheKey));

    // DEPOIS: a tag continua a ser a do ficheiro. O resultado da analise fica
    // em analysis_results — verificado no proprio cenario abaixo, para que a
    // assercao da tag nao passe por acidente (ex.: persistencia que nao
    // escreve nada).
    juce::String keyAfter;
    double bpmAfter = -1.0;
    REQUIRE (readTrackColumn (db, trackId, "tagged_key", keyAfter));
    REQUIRE (readTrackBpm (db, trackId, bpmAfter));
    REQUIRE (bpmAfter == Approx (100.0));
    REQUIRE (keyAfter == "C#m");

    // E a analise ficou persistida, no sitio certo.
    AnalysisResult loaded;
    REQUIRE (db.loadAnalysisResult (trackId, loaded));
    REQUIRE (loaded.bpm == Approx (128.0));
    REQUIRE (loaded.keyCamelot == "4B");
    REQUIRE (loaded.keyClassical == "D#m");

    db.close ();
    file.deleteFile ();
}

//==============================================================================
// Segundo cenario: uma faixa SEM tag (BPM nulo) tambem nao ganha o valor da
// analise nessa coluna — senao a analise seguinte "descobriria" um BPM de tag
// que nunca existiu no ficheiro.
//==============================================================================
TEST_CASE ("Analise nao escreve uma tag de BPM onde o ficheiro nao tinha",
           "[Database][analise][tag]")
{
    auto file = tempDbFile ("djdeck_analysis_tag_null.sqlite");
    LibraryDatabase db;
    REQUIRE (db.open (file));

    Song song { juce::File ("C:/musicas/tag_integrity_semtag.mp3") };
    song.title = "Faixa sem tag";
    song.bpm = 0.0;   // o ficheiro nao traz BPM
    song.key = "";    // o ficheiro nao traz tom
    const auto trackId = db.upsertTrack (song);
    REQUIRE (trackId > 0);

    AnalysisCacheKey cacheKey;
    cacheKey.fileSize = 1000;
    cacheKey.fileMtimeMs = 2000;
    cacheKey.analyzerVersion = 1;
    cacheKey.contentHash = "0123456789abcdef";

    REQUIRE (db.persistAnalysisResult (trackId, makeAnalysisResult (trackId), cacheKey));

    // A coluna da tag continua vazia: BPM nulo e tom vazio.
    juce::String keyAfter;
    double bpmAfter = -1.0;
    REQUIRE (readTrackColumn (db, trackId, "tagged_key", keyAfter));
    REQUIRE (readTrackBpm (db, trackId, bpmAfter));
    REQUIRE (bpmAfter == Approx (0.0));
    REQUIRE (keyAfter.isEmpty ());

    AnalysisResult loaded;
    REQUIRE (db.loadAnalysisResult (trackId, loaded));
    REQUIRE (loaded.bpm == Approx (128.0));

    db.close ();
    file.deleteFile ();
}
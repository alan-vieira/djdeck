#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_core/juce_core.h>

#include <cmath>
#include <cstdio>

#include "CorpusSignals.h"
#include "BeatThisDetector.h"
#include "TrackAnalysisPipeline.h"

//==============================================================================
// T1 — Corpus de regressão de áudio FIM-A-FIM (plano de testes
// .hermes/plans/2026-12-28_202113-test-strategy-djdeck.md).
//
// Lacuna que preenche: os testes existentes cobrem cada elo isoladamente
// (TempoEstimator a partir de timestamps; BpmDetector/DSP a partir de áudio;
// BeatThisDetector a partir de frames golden). O que faltava era o caminho
// COMPLETO de produção: ficheiro de áudio -> TrackAnalysisPipeline::analyse
// -> (frontend Beat This -> detector ML -> TempoEstimator -> grade) ou
// fallback DSP -> BPM. Este corpus percorre esse caminho exacto com sinais
// determinísticos de BPM conhecido e afirma a saída.
//
// CALIBRAÇÃO (medido 2026-12-28; cliques 16 s @ 44,1 kHz; modelo small0):
//   target   bpm       source        conf   grid  beats
//   90.0     90.0078   fallback_dsp  0.000  não   0
//   120.0    120.4517  beat_this_ml  0.992  sim   33
//   128.0    128.1407  beat_this_ml  0.965  sim   35
//   140.0    139.9748  beat_this_ml  0.960  sim   38
//   174.0    173.8852  fallback_dsp  0.000  não   0
//
// Descobertas: o Beat This (ML) trava nos cliques no intervalo médio
// (120-140) com confiança alta e grade válida; nos extremos (90, 174) não
// trava e o pipeline cai correctamente no fallback DSP, que é exacto.
// Desvio máximo medido: +0,45 BPM (alvo 120). A tolerância ±1,0 BPM tem
// 2x de margem — e é muito mais apertada do que uma regressão de oitava
// (a classe de bug da v0.7.15: erro de 2x/0,5x), que é exactamente o que
// este corpus tem de apanhar.
//
// O CAMINHO (ML vs DSP) NÃO é afirmado por BPM concreto — depende do modelo
// e do ORT e pode mudar legitimamente. O que se afirma é:
//   (1) o pipeline devolve SEMPRE o BPM certo (por ML ou por DSP);
//   (2) invariantes por caminho: ML -> grade válida com bpm igual;
//       DSP -> nunca inventa grade de batidas;
//   (3) o caminho ML é exercitado pelo menos uma vez (prova que o corpus
//       cobre a deteção ML fim-a-fim, não só o fallback).
//
// Dentes (por que o teste não é permissivo à toa): a calibração acima já o
// prova — para o alvo 120 o ML devolve 120.4517, logo uma asserção == 120.0
// exacta falharia; e uma regressão de oitava daria ~60 ou ~240, longe do
// ±1.0. O ±1.0 é apertado o suficiente para apanhar regressões reais.
namespace
{
juce::File findBeatThisModel ()
{
    const auto exeDir = juce::File::getSpecialLocation (juce::File::invokedExecutableFile)
                            .getParentDirectory ();
    return exeDir.getChildFile ("beat_this_small0.onnx");
}

// Escreve o sinal como WAV temporário, corre o pipeline completo e apaga o
// ficheiro. O caller garante que o sinal é válido.
AnalysisResult runCorpus (TrackAnalysisPipeline& pipeline,
                          BeatThisDetector& detector,
                          const juce::AudioBuffer<float>& samples,
                          double sampleRate,
                          const juce::String& tag)
{
    auto wav = juce::File::getSpecialLocation (juce::File::tempDirectory)
                   .getChildFile ("corpus_" + tag + ".wav");
    (void) corpus::writeWav (wav, samples, sampleRate);
    auto result = pipeline.analyse (wav, /*trackId=*/ 1, &detector, nullptr);
    wav.deleteFile ();
    return result;
}

void printResult (const char* label, double target, const AnalysisResult& r)
{
    std::fprintf (stderr,
                  "[CORPUS] %-8s target=%7.2f  bpm=%9.4f  source=%-13s  conf=%.3f  "
                  "grid=%d  beats=%3d  err=%s\n",
                  label, target, r.bpm,
                  r.bpmSource.isEmpty () ? "(vazio)" : r.bpmSource.toRawUTF8 (),
                  r.bpmConfidence, (int) r.beatGrid.isValid (),
                  r.beatGrid.beatTimesMs.size (),
                  r.error.isEmpty () ? "-" : r.error.toRawUTF8 ());
}
} // namespace

//==============================================================================
TEST_CASE ("Corpus T1: o pipeline devolve o BPM exacto de cliques conhecidos (fim-a-fim)",
           "[corpus][bpm]")
{
    const auto model = findBeatThisModel ();
    if (! model.existsAsFile ())
    {
        SKIP ("beat_this_small0.onnx nao foi copiado ao lado do executavel de testes");
        return;
    }

    juce::AudioFormatManager formatManager;
    formatManager.registerBasicFormats ();
    TrackAnalysisPipeline pipeline (formatManager);
    BeatThisDetector detector (model);
    REQUIRE (detector.isReady ());

    const double sampleRate = 44100.0;
    int mlCount = 0;

    for (const double target : { 90.0, 120.0, 128.0, 140.0, 174.0 })
    {
        CAPTURE (target);

        const auto samples = corpus::clicksAtBpm (target, 16.0, sampleRate);
        const auto result = runCorpus (pipeline, detector, samples, sampleRate,
                                       "bpm_" + juce::String (target));

        printResult ("cliques", target, result);

        // (1) O pipeline nunca falha e devolve o BPM certo — por ML ou DSP.
        REQUIRE (result.error.isEmpty ());
        REQUIRE (std::abs (result.bpm - target) <= 1.0);   // +/-1.0 BPM (medido: máx +0.45)

        // (2) Invariantes por caminho.
        if (result.bpmSource == "beat_this_ml")
        {
            ++mlCount;
            REQUIRE (result.beatGrid.isValid ());
            REQUIRE (result.beatGrid.bpm == Catch::Approx (result.bpm).margin (0.001));
            REQUIRE (result.bpmConfidence > 0.0);
            REQUIRE (result.beatGrid.beatTimesMs.size () >= 2);
        }
        else if (result.bpmSource == "fallback_dsp")
        {
            // O fallback DSP só dá BPM: nunca inventa grade de batidas.
            REQUIRE_FALSE (result.beatGrid.isValid ());
            REQUIRE (result.beatGrid.beatTimesMs.isEmpty ());
        }
        else
        {
            FAIL ("bpmSource desconhecido: " << result.bpmSource);
        }
    }

    // (3) O caminho ML é exercitado pelo menos uma vez — é o que a v0.7.15
    //     corrigiu; o corpus tem de o provar fim-a-fim, não só elo a elo.
    REQUIRE (mlCount >= 1);
}

//==============================================================================
TEST_CASE ("Corpus T1: casos-limite falham com graça, sem rebentar",
           "[corpus][edge]")
{
    const auto model = findBeatThisModel ();
    if (! model.existsAsFile ())
    {
        SKIP ("beat_this_small0.onnx nao foi copiado ao lado do executavel de testes");
        return;
    }

    juce::AudioFormatManager formatManager;
    formatManager.registerBasicFormats ();
    TrackAnalysisPipeline pipeline (formatManager);
    BeatThisDetector detector (model);
    REQUIRE (detector.isReady ());

    const double sampleRate = 44100.0;

    // Silêncio: o DSP não consegue estimar (devolve 0) e o pipeline falha
    // com graça — nunca inventa um BPM. Medido: error "fallback DSP nao
    // conseguiu estimar o BPM", bpm 0.
    {
        const auto samples = corpus::silence (10.0, sampleRate);
        const auto result = runCorpus (pipeline, detector, samples, sampleRate, "edge_silence");
        printResult ("silencio", 0.0, result);
        REQUIRE (result.error.isNotEmpty ());
        REQUIRE (result.bpm == 0.0);
    }

    // Muito curto (0.5 s) e ruído branco (16 s): sem ground truth exacto /
    // degenerados. Afasta-se apenas o que é sempre verdade: não rebenta e
    // devolve ou um erro limpo ou um BPM finito não-negativo (nunca NaN /
    // negativo / absurdo). Os valores medidos ficam no log para referência.
    {
        const auto samples = corpus::clicksAtBpm (128.0, 0.5, sampleRate);
        const auto result = runCorpus (pipeline, detector, samples, sampleRate, "edge_short");
        printResult ("curto0.5s", 128.0, result);
        REQUIRE ((result.error.isNotEmpty ()
                  || (std::isfinite (result.bpm) && result.bpm >= 0.0)));
    }
    {
        const auto samples = corpus::whiteNoise (16.0, sampleRate);
        const auto result = runCorpus (pipeline, detector, samples, sampleRate, "edge_noise");
        printResult ("ruido16s", 0.0, result);
        REQUIRE ((result.error.isNotEmpty ()
                  || (std::isfinite (result.bpm) && result.bpm >= 0.0)));
    }
}
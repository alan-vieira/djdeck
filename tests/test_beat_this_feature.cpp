#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include <juce_core/juce_core.h>

#include <cmath>
#include <cstdio>
#include <vector>

#include "BeatThisFeatureExtractor.h"
#include "BeatThisDetector.h"
#include "FileHash.h"
#include "ort_bridge.h"
#include "TempoEstimator.h"

//==============================================================================
// Testes do frontend Log-Mel igual ao Beat This! (Task 4).
//
// O fixture e o JSON em tests/data/beat_this_frontend_golden.json sao
// gerados por tools/verify_beat_this_onnx.py com o ambiente Python fixo
// (torch 2.8.0 + torchaudio 2.8.0 + numpy 2.1.3). O teste C++ consome
// exatamente esses samples, de modo nao ha dois geradores de fixture
// mantidos separadamente.
//==============================================================================
namespace
{

constexpr float tolerance = 1e-3f;

juce::String goldenPath()
{
#if defined(DJDECK_GOLDEN_JSON)
    return juce::String (DJDECK_GOLDEN_JSON);
#else
    return {};
#endif
}

struct Golden
{
    juce::Array<float> samples;
    int numFrames = 0;
    int firstIndex = 0;
    int middleIndex = 0;
    int finalIndex = 0;
    juce::Array<float> firstFrame;   // 128 floats
    juce::Array<float> middleFrame;  // 128 floats
    juce::Array<float> finalFrame;   // 128 floats
};

bool loadGolden (Golden& g)
{
    auto path = goldenPath();
    if (path.isEmpty())
        return false;

    juce::var root = juce::JSON::parse (juce::File (path));
    if (! root.isObject() || root.getDynamicObject() == nullptr)
        return false;

    auto* obj = root.getDynamicObject();

    auto samplesVar = obj->getProperty ("samples");
    if (! samplesVar.isArray())
        return false;
    g.samples.clear();
    for (const auto& v : samplesVar.getArrayElements())
        g.samples.add ((float) static_cast<double> (v));

    auto numFramesVar = obj->getProperty ("num_frames");
    g.numFrames = -1;
    if (! numFramesVar.isVoid() && ! numFramesVar.isUndefined())
        g.numFrames = (int) numFramesVar;

    auto indicesVar = obj->getProperty ("frameIndices");
    if (indicesVar.isObject() && indicesVar.getDynamicObject() != nullptr)
    {
        auto* indices = indicesVar.getDynamicObject();
        auto firstVar  = indices->getProperty ("first");
        auto midVar    = indices->getProperty ("middle");
        auto finalVar  = indices->getProperty ("final");
        g.firstIndex  = (firstVar.isVoid() || firstVar.isUndefined())  ? 0 : (int) firstVar;
        g.middleIndex = (midVar.isVoid() || midVar.isUndefined())    ? g.numFrames / 2 : (int) midVar;
        g.finalIndex  = (finalVar.isVoid() || finalVar.isUndefined())  ? g.numFrames - 1 : (int) finalVar;
    }
    else
    {
        g.firstIndex  = 0;
        g.middleIndex = g.numFrames / 2;
        g.finalIndex  = g.numFrames - 1;
    }

    auto readFrame = [&] (const char* name, juce::Array<float>& out)
    {
        auto* frames = obj->getProperty ("frames").getDynamicObject();
        if (frames == nullptr)
            return false;
        auto frameVar = frames->getProperty (name);
        if (! frameVar.isArray())
            return false;
        out.clear();
        for (const auto& v : frameVar.getArrayElements())
            out.add ((float) static_cast<double> (v));
        return true;
    };

    return readFrame ("first", g.firstFrame)
        && readFrame ("middle", g.middleFrame)
        && readFrame ("final", g.finalFrame);
}

float maxAbsError (const BeatThisFeatureExtractor::Frame& a,
                   const juce::Array<float>& b)
{
    float err = 0.0f;
    for (int i = 0; i < BeatThisFeatureExtractor::melBands; ++i)
        err = juce::jmax (err, std::fabs (a[i] - b[(size_t) i]));
    return err;
}

// Alimenta o extrator em blocos (exercita o caminho de bufferamento) e
// finaliza, preenchendo frames. Retorna falso em qualquer falha.
bool runExtractor (BeatThisFeatureExtractor& extractor,
                   const juce::Array<float>& samples,
                   double inputSampleRate)
{
    if (! extractor.initialise (inputSampleRate))
        return false;

    constexpr int chunk = 37;
    int i = 0;
    for (; i + chunk <= samples.size(); i += chunk)
        if (! extractor.pushSamples (samples.getRawDataPointer() + i, chunk))
            return false;
    const int remainder = samples.size() - i;
    if (remainder > 0)
        if (! extractor.pushSamples (samples.getRawDataPointer() + i, remainder))
            return false;

    return extractor.finish();
}

} // namespace

//==============================================================================
TEST_CASE ("BeatThisFeatureExtractor expoe o contrato dimensional do Beat This",
           "[BeatThisFeatureExtractor]")
{
    REQUIRE (BeatThisFeatureExtractor::fftSize == 1024);
    REQUIRE (BeatThisFeatureExtractor::hopSize == 441);
    REQUIRE (BeatThisFeatureExtractor::melBands == 128);
    REQUIRE (BeatThisFeatureExtractor::sampleRate == 22050.0);
    REQUIRE (BeatThisFeatureExtractor::framesPerSecond == 50);
}

TEST_CASE ("BeatThisFeatureExtractor reproduz os vetores golden (primeiro, meio e ultimo frame)",
           "[BeatThisFeatureExtractor]")
{
    Golden g;
    REQUIRE (loadGolden (g));
    REQUIRE (g.samples.size() > 1024);
    REQUIRE (g.numFrames == 1 + (int) std::floor (double (g.samples.size()) / 441.0));

    BeatThisFeatureExtractor extractor;
    REQUIRE (runExtractor (extractor, g.samples, 22050.0));

    const auto& frames = extractor.getFrames();
    REQUIRE (frames.size() == (size_t) g.numFrames);

    const float errFirst  = maxAbsError (frames[(size_t) g.firstIndex],  g.firstFrame);
    const float errMiddle = maxAbsError (frames[(size_t) g.middleIndex], g.middleFrame);
    const float errFinal  = maxAbsError (frames[(size_t) g.finalIndex],  g.finalFrame);
    const float maxErr = juce::jmax (errFirst, juce::jmax (errMiddle, errFinal));

    std::fprintf (stderr, "[beat-this] frames=%d firstErr=%g middleErr=%g finalErr=%g maxErr=%g (tolerance=1e-3)\n",
                  g.numFrames, (double) errFirst, (double) errMiddle, (double) errFinal, (double) maxErr);
    std::fflush (stderr);

    REQUIRE (maxErr < tolerance);
}

TEST_CASE ("BeatThisFeatureExtractor porta negativa: mutar um valor golden deve fazer a comparacao falhar",
           "[BeatThisFeatureExtractor]")
{
    Golden g;
    REQUIRE (loadGolden (g));
    REQUIRE (g.samples.size() > 1024);
    REQUIRE (g.middleFrame.size() == (size_t) BeatThisFeatureExtractor::melBands);

    // Mutacao de um unico valor do fixture (banda 3 do frame do meio). Se o
    // teste de comparacao nao detetar mudancas no frontend, este caso falha
    // (prova que a porta nao e ineficaz).
    g.middleFrame.set (3, g.middleFrame [3] + 0.25f);

    BeatThisFeatureExtractor extractor;
    REQUIRE (runExtractor (extractor, g.samples, 22050.0));

    const auto& frames = extractor.getFrames();
    REQUIRE (frames.size() == (size_t) g.numFrames);

    const float err = maxAbsError (frames[(size_t) g.middleIndex], g.middleFrame);

    std::fprintf (stderr, "[beat-this negative gate] mutated middle-frame error = %g (must be >= 1e-3 to prove the gate works)\n",
                  (double) err);
    std::fflush (stderr);

    REQUIRE (err >= tolerance);
}

TEST_CASE ("BeatThisFeatureExtractor resamplador Lagrange: determinismo e comprimento (44.1 kHz -> 22.05 kHz)",
           "[BeatThisFeatureExtractor]")
{
    juce::Array<float> input;
    input.ensureStorageAllocated (44100);
    for (int i = 0; i < 44100; ++i) // 1 segundo de tom a 440 Hz a 44.1 kHz
        input.add (0.3f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 440.0 * i / 44100.0));

    auto run = [&] () {
        BeatThisFeatureExtractor e;
        REQUIRE (e.initialise (44100.0));
        REQUIRE (e.pushSamples (input.getRawDataPointer(), (int) input.size()));
        REQUIRE (e.finish());
        return e.getFrames();
    };

    const auto framesA = run();
    const auto framesB = run();

    REQUIRE (framesA.size() == framesB.size());
    REQUIRE (framesA.size() == (size_t) (1 + 22050 / 441)); // 22050 amostras a 22.05 kHz

    for (size_t i = 0; i < framesA.size(); ++i)
        for (int b = 0; b < BeatThisFeatureExtractor::melBands; ++b)
            REQUIRE (framesA[i][b] == framesB[i][b]); // bit-estavel entre execucoes

    // Tom abaixo de Nyquist (440 Hz << 11025 Hz): energia concentrada nas
    // bandas graves dos frames, valores finitos em toda parte.
    for (size_t i = 0; i < framesA.size(); ++i)
    {
        int maxBand = 0;
        float maxEnergy = 0.0f;
        for (int b = 0; b < BeatThisFeatureExtractor::melBands; ++b)
        {
            REQUIRE (std::isfinite (framesA[i][b]));
            if (framesA[i][b] > maxEnergy)
            {
                maxEnergy = framesA[i][b];
                maxBand = b;
            }
        }
        REQUIRE (maxEnergy > 0.0f);
        REQUIRE (maxBand < 40); // 440 Hz cai nas bandas baixas da escala Slaney
    }
}

TEST_CASE ("BeatThisFeatureExtractor resamplador Lagrange: 48 kHz -> 22.05 kHz e reset entre faixas",
           "[BeatThisFeatureExtractor]")
{
    juce::Array<float> input48k;
    input48k.ensureStorageAllocated (48000);
    for (int i = 0; i < 48000; ++i)
        input48k.add (0.3f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 440.0 * i / 48000.0));

    auto run48k = [&] () {
        BeatThisFeatureExtractor e;
        REQUIRE (e.initialise (48000.0));
        REQUIRE (e.pushSamples (input48k.getRawDataPointer(), (int) input48k.size()));
        REQUIRE (e.finish());
        return e.getFrames();
    };

    const auto framesA = run48k();
    const auto framesB = run48k();

    REQUIRE (framesA.size() == framesB.size());
    REQUIRE (framesA.size() > 0);
    for (const auto& f : framesA)
        for (int b = 0; b < BeatThisFeatureExtractor::melBands; ++b)
            REQUIRE (std::isfinite (f[b]));

    // reset() limpa o estado: silencio apos reset deve produzir frames nulos,
    // sem vazamento da faixa anterior.
    BeatThisFeatureExtractor e;
    REQUIRE (e.initialise (48000.0));
    REQUIRE (e.pushSamples (input48k.getRawDataPointer(), (int) input48k.size()));
    REQUIRE (e.finish());
    REQUIRE (e.getFrames().size() > 0);

    e.reset();
    juce::AudioBuffer<float> silence (1, 22050);
    silence.clear();
    REQUIRE (e.pushSamples (silence.getReadPointer (0), silence.getNumSamples()));
    REQUIRE (e.finish());

    const auto& silentFrames = e.getFrames();
    for (const auto& f : silentFrames)
        for (int b = 0; b < BeatThisFeatureExtractor::melBands; ++b)
            REQUIRE (f[b] == 0.0f);
}

TEST_CASE ("BeatThisFeatureExtractor falha explicitamente em entrada curta (nao pode reflect-pad 512)",
           "[BeatThisFeatureExtractor]")
{
    // torchaudio exige pad (512) < numSamples; N <= 512 lancam
    // RuntimeError. O C++ deve falhar finish() explicitamente em vez de
    // sucesso silencioso com zero frames.
    constexpr int half = BeatThisFeatureExtractor::fftSize / 2;

    for (int n : { half - 1, half, half + 1 })
    {
        BeatThisFeatureExtractor e;
        REQUIRE (e.initialise (22050.0));

        juce::AudioBuffer<float> tone (1, n);
        float* const data = tone.getWritePointer (0);
        for (int i = 0; i < n; ++i)
            data[i] = 0.1f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 440.0 * i / 22050.0);

        REQUIRE (e.pushSamples (data, n));

        if (n <= half)
            REQUIRE (e.finish() == false);
        else
        {
            REQUIRE (e.finish() == true);
            REQUIRE (e.getFrames().size() == 1 + n / BeatThisFeatureExtractor::hopSize);
        }
    }
}

TEST_CASE ("BeatThisFeatureExtractor nao deixa frames estaleiros apos finish() falhar",
           "[BeatThisFeatureExtractor]")
{
    // 1. Extracao bem-sucedida popula frames.
    BeatThisFeatureExtractor e;
    REQUIRE (e.initialise (22050.0));

    juce::AudioBuffer<float> tone (1, 22050);
    float* const data = tone.getWritePointer (0);
    for (int i = 0; i < 22050; ++i)
        data[i] = 0.1f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 440.0 * i / 22050.0);

    REQUIRE (e.pushSamples (data, 22050));
    REQUIRE (e.finish() == true);
    REQUIRE (e.getFrames().size() > 0);

    // 2. Entrada curta (N = 512 <= fftSize/2) num extrator limpo: finish()
    //    deve falhar e nao deve deixar frames estaleiros. pushSamples
    //    acrescentam ao buffer, entao usamos um extrator novo para isolar a
    //    entrada curta (nao ha API publica para esvaziar o buffer sem limpar
    //    frames, pelo caminho de falha de finish() e que deve zerar frames).
    BeatThisFeatureExtractor e2;
    REQUIRE (e2.initialise (22050.0));

    juce::AudioBuffer<float> shortTone (1, BeatThisFeatureExtractor::fftSize / 2);
    float* const sdata = shortTone.getWritePointer (0);
    for (int i = 0; i < BeatThisFeatureExtractor::fftSize / 2; ++i)
        sdata[i] = 0.1f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 440.0 * i / 22050.0);

    REQUIRE (e2.pushSamples (sdata, BeatThisFeatureExtractor::fftSize / 2));
    REQUIRE (e2.finish() == false);
    // Contrato: apos finish() == false, getFrames() esta vazio (sem dados
    // estaleiros de uma execucao anterior bem-sucedida).
    REQUIRE (e2.getFrames().size() == 0);
}

TEST_CASE ("BeatThisFeatureExtractor: invariancia ao tamanho do bloco (1/17/441/8192)",
           "[BeatThisFeatureExtractor]")
{
    // Mesmo audio processado em blocos de tamanhos diferentes deve produzir
    // frames identicos (dentro de 1e-6) e o mesmo numero de frames.
    juce::Array<float> input;
    input.ensureStorageAllocated (44100);
    for (int i = 0; i < 44100; ++i) // 1 segundo de tom a 440 Hz a 44.1 kHz
        input.add (0.3f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 440.0 * i / 44100.0));

    auto runWithChunk = [&] (int chunk) -> juce::Array<BeatThisFeatureExtractor::Frame>
    {
        BeatThisFeatureExtractor e;
        REQUIRE (e.initialise (22050.0));
        int i = 0;
        for (; i + chunk <= input.size(); i += chunk)
            REQUIRE (e.pushSamples (input.getRawDataPointer() + i, chunk));
        const int remainder = input.size() - i;
        if (remainder > 0)
            REQUIRE (e.pushSamples (input.getRawDataPointer() + i, remainder));
        REQUIRE (e.finish());
        return e.getFrames();
    };

    const auto frames1   = runWithChunk (1);
    const auto frames17  = runWithChunk (17);
    const auto frames441 = runWithChunk (441);
    const auto frames8192 = runWithChunk (8192);

    REQUIRE (frames1.size() == frames17.size());
    REQUIRE (frames1.size() == frames441.size());
    REQUIRE (frames1.size() == frames8192.size());
    REQUIRE (frames1.size() > 0);

    constexpr float tolerance = 1e-6f;
    auto maxDiff = [&] (const juce::Array<BeatThisFeatureExtractor::Frame>& a,
                        const juce::Array<BeatThisFeatureExtractor::Frame>& b) -> float
    {
        float err = 0.0f;
        for (size_t i = 0; i < a.size(); ++i)
            for (int band = 0; band < BeatThisFeatureExtractor::melBands; ++band)
                err = juce::jmax (err, std::fabs (a[i][band] - b[i][band]));
        return err;
    };

    std::fprintf (stderr, "[chunk-invariance] frames=%d diff1-17=%g diff1-441=%g diff1-8192=%g\\n",
                  (int) frames1.size(),
                  (double) maxDiff (frames1, frames17),
                  (double) maxDiff (frames1, frames441),
                  (double) maxDiff (frames1, frames8192));
    std::fflush (stderr);

    REQUIRE (maxDiff (frames1, frames17) <= tolerance);
    REQUIRE (maxDiff (frames1, frames441) <= tolerance);
    REQUIRE (maxDiff (frames1, frames8192) <= tolerance);
}

TEST_CASE ("BeatThisFeatureExtractor: memoria limitada (resampled compactado)", "[BeatThisFeatureExtractor]")
{
    // Sinal longo o suficiente para forcar varias compactacoes do buffer de saida.
    // Sem compactacao, o buffer retem todos os samples (memoria linear no comprimento da faixa).
    constexpr int totalSamples = 200000;
    juce::Array<float> input;
    input.ensureStorageAllocated (totalSamples);
    for (int i = 0; i < totalSamples; ++i)
        input.add (0.1f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 440.0 * i / 22050.0));

    // Execucao em bloco unico (referencia).
    BeatThisFeatureExtractor single;
    REQUIRE (single.initialise (22050.0));
    REQUIRE (single.pushSamples (input.getRawDataPointer(), totalSamples));
    REQUIRE (single.finish());
    const auto& framesSingle = single.getFrames();

    // Blocos: frames devem ser identicos (compactacao nao pode deslocar dados absolutos).
    BeatThisFeatureExtractor e;
    REQUIRE (e.initialise (22050.0));
    constexpr int chunk = 441;
    int i = 0;
    for (; i + chunk <= totalSamples; i += chunk)
        REQUIRE (e.pushSamples (input.getRawDataPointer() + i, chunk));
    const int rem = totalSamples - i;
    if (rem > 0)
        REQUIRE (e.pushSamples (input.getRawDataPointer() + i, rem));
    REQUIRE (e.finish());
    const auto& frames = e.getFrames();
    REQUIRE (frames.size() == framesSingle.size());
    for (size_t i = 0; i < frames.size(); ++i)
        for (int b = 0; b < BeatThisFeatureExtractor::melBands; ++b)
            REQUIRE (frames[i][b] == framesSingle[i][b]);

    // Memoria residente limitada (nao proporcional ao comprimento da faixa).
    const int resident = e.residentResampledSamples();
    std::fprintf (stderr, "[beat-this memory] resident=%d totalSamples=%d frames=%d\n",
                  resident, totalSamples, (int) frames.size());
    std::fflush (stderr);
    REQUIRE (resident > 0);
    REQUIRE (resident < totalSamples / 4);
}

//==============================================================================
// Testes do BeatThisDetector (Task 5).
//
// O detetor localiza o modelo e o manifesto ao lado do seu proprio
// executavel (o CMake copia ambos apos a build). Os casos negativos usam
// ficheiros temporarios para nao depender de artefactos de build.
namespace
{

juce::File modelGoldenPath()
{
    auto frontend = goldenPath();
    if (frontend.isEmpty())
        return {};
    return juce::File (frontend).getSiblingFile ("beat_this_model_golden.json");
}

struct ModelGolden
{
    juce::Array<BeatThisFeatureExtractor::Frame> frames;
    juce::Array<double> expectedBeats;
    juce::Array<double> expectedDownbeats;
    double expectedBpm = 0.0;
    double expectedConfidence = 0.0;
};

bool loadModelGolden (ModelGolden& g)
{
    auto path = modelGoldenPath();
    if (! path.existsAsFile())
        return false;

    juce::var root = juce::JSON::parse (juce::File (path));
    if (! root.isObject() || root.getDynamicObject() == nullptr)
        return false;
    auto* obj = root.getDynamicObject();

    auto framesVar = obj->getProperty ("frames");
    if (! framesVar.isArray())
        return false;
    g.frames.clear();
    for (const auto& fv : framesVar.getArrayElements())
    {
        if (! fv.isArray())
            return false;
        BeatThisFeatureExtractor::Frame frame;
        int i = 0;
        for (const auto& v : fv.getArrayElements())
        {
            if (i >= BeatThisFeatureExtractor::melBands)
                break;
            frame[(size_t) i] = (float) static_cast<double> (v);
            ++i;
        }
        g.frames.add (frame);
    }

    auto readDoubleArray = [&] (const char* name, juce::Array<double>& out)
    {
        auto var = obj->getProperty (name);
        if (! var.isArray())
            return false;
        out.clear();
        for (const auto& v : var.getArrayElements())
            out.add (static_cast<double> (v));
        return true;
    };

    if (! readDoubleArray ("expected_beats", g.expectedBeats))
        return false;
    if (! readDoubleArray ("expected_downbeats", g.expectedDownbeats))
        return false;

    auto bpmVar = obj->getProperty ("expected_bpm");
    auto confVar = obj->getProperty ("expected_confidence");
    g.expectedBpm = bpmVar.isVoid() ? 0.0 : static_cast<double> (bpmVar);
    g.expectedConfidence = confVar.isVoid() ? 0.0 : static_cast<double> (confVar);
    return true;
}

} // namespace

//==============================================================================
TEST_CASE ("BeatThisDetector: falha claramente quando o modelo ou o manifesto esta ausente",
           "[BeatThisDetector]")
{
    // 1. ficheiro nao existe
    {
        BeatThisDetector d (juce::File ("nao_existe_qualquer_coisa.onnx"));
        REQUIRE (! d.isReady());
    }

    // 2. manifesto ausente ao lado do ficheiro do modelo
    {
        juce::File tmp = juce::File::getSpecialLocation (juce::File::tempDirectory);
        juce::File dummy = tmp.getChildFile ("beat_this_detector_dummy.onnx");
        dummy.replaceWithText ("dummy");
        BeatThisDetector d (dummy);
        REQUIRE (! d.isReady());
        dummy.deleteFile();
    }
}

TEST_CASE ("BeatThisDetector: rejeita hash ou tamanho invalidos no manifesto",
           "[BeatThisDetector]")
{
    juce::File tmp = juce::File::getSpecialLocation (juce::File::tempDirectory);
    juce::File dummy = tmp.getChildFile ("beat_this_detector_hash.onnx");
    dummy.replaceWithText ("hello"); // 5 bytes; sha256 = 2cf24dba...

    // hash errado, tamanho correto
    {
        juce::File manifest = tmp.getChildFile ("manifest.json");
        manifest.replaceWithText (
            "{\"sha256\":\"0000000000000000000000000000000000000000000000000000000000000000\","
            "\"size_bytes\":5}");
        BeatThisDetector d (dummy);
        REQUIRE (! d.isReady());
        manifest.deleteFile();
    }

    // tamanho errado, hash correto ("hello")
    {
        juce::File manifest = tmp.getChildFile ("manifest.json");
        manifest.replaceWithText (
            "{\"sha256\":\"2cf24dba5fb0a30e26e83b2ac5b9e29e1b161e5c1fa7425e73043362938b9824\","
            "\"size_bytes\":999}");
        BeatThisDetector d (dummy);
        REQUIRE (! d.isReady());
        manifest.deleteFile();
    }

    dummy.deleteFile();
}

TEST_CASE ("BeatThisDetector: rejeita ficheiro de modelo mal formado",
           "[BeatThisDetector]")
{
    // Ficheiro vazio nao e um modelo ONNX valido, mas o seu sha256/tamanho
    // batem com o manifesto, pelo que a falha deve ocorrer na criacao da
    // sessao ORT (assinatura de tensor invalida), e nao na validacao do
    // ficheiro/manifesto.
    juce::File tmp = juce::File::getSpecialLocation (juce::File::tempDirectory);
    juce::File empty = tmp.getChildFile ("beat_this_detector_empty.onnx");
    empty.replaceWithText ("");

    juce::File manifest = tmp.getChildFile ("manifest.json");
    manifest.replaceWithText (
        "{\"sha256\":\"e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855\","
        "\"size_bytes\":0}");

    BeatThisDetector d (empty);
    REQUIRE (! d.isReady());

    empty.deleteFile();
    manifest.deleteFile();
}

TEST_CASE ("BeatThisDetector: rejeita modelo valido com assinatura tensor errada (finding 2 / validate_session_signature)",
           "[BeatThisDetector]")
{
    // Ficheiro ONNX VALIDO (carrega numa sessao ORT) mas com um nome de
    // entrada diferente do canonico do manifesto. O manifesto temporario
    // declara a assinatura CANONICA (input_spectrogram [1,-1,128]) com o
    // sha256/tamanho corretos do ficheiro, pelo que hash+tamanho passam e a
    // falha deve ocorrer na validacao de assinatura AO VIVO
    // (validate_session_signature / ort_bridge_validate_signature), e nao na
    // validacao do ficheiro/manifesto. Isto cobre especificamente o caminho
    // que o teste de modelo mal formado (ficheiro vazio) nunca alcança.
    juce::File testDataDir;
#if defined(DJDECK_TEST_DATA_DIR)
    testDataDir = juce::File (DJDECK_TEST_DATA_DIR);
#else
    testDataDir = {};
#endif
    REQUIRE (testDataDir.exists ());

    juce::File fixture = testDataDir.getChildFile ("beat_this_wrong_signature_canonical.onnx");
    REQUIRE (fixture.existsAsFile());

    // sha256/tamanho fixados para o asset comprometido (gerado de forma
    // deterministica com a toolchain Python fixa).
    const char* fixtureSha = "6975dbe05eaef8606e612b769bec323e85d854e37339d6f3ed95a0419dd9089f";
    juce::int64 fixtureSize = 231;

    juce::File tmp = juce::File::getSpecialLocation (juce::File::tempDirectory);
    juce::File workOnnx = tmp.getChildFile ("beat_this_detector_wrongsig.onnx");
    juce::File workManifest = tmp.getChildFile ("manifest.json");
    if (workOnnx.existsAsFile())
        workOnnx.deleteFile();

    // Copia o asset para um local temporario (nao altera o ficheiro comprometido).
    REQUIRE (fixture.copyFileTo (workOnnx));

    // Manifesto com assinatura CANONICA (passa manifestIsCanonical) mas o
    // modelo ao vivo tem entrada com nome errado -> falha na validacao ao vivo.
    juce::String manifestText;
    manifestText = "{";
    manifestText += "\"sha256\":\"" + juce::String (fixtureSha) + "\",";
    manifestText += "\"size_bytes\":" + juce::String (fixtureSize) + ",";
    manifestText += "\"inputs\":[{\"name\":\"input_spectrogram\",\"shape\":[1,-1,128]}],";
    manifestText += "\"outputs\":[{\"name\":\"beat\",\"shape\":[-1,-1]},{\"name\":\"downbeat\",\"shape\":[-1,-1]}]";
    manifestText += "}";
    workManifest.replaceWithText (manifestText);

    BeatThisDetector d (workOnnx);
    REQUIRE (! d.isReady());

    workOnnx.deleteFile();
    workManifest.deleteFile();
}

TEST_CASE ("BeatThisDetector: deteccao end-to-end no modelo embalado (golden)",
           "[BeatThisDetector]")
{
    // O modelo e o manifesto sao copiados ao lado do executavel de testes
    // pelo CMake. Se nao estarem la, o teste e pulado (nao falha) para nao
    // quebrar executoes fora do pipeline de build.
    juce::File exeDir =
        juce::File::getSpecialLocation (juce::File::invokedExecutableFile).getParentDirectory();
    juce::File modelFile = exeDir.getChildFile ("beat_this_small0.onnx");
    if (! modelFile.existsAsFile())
    {
        SKIP ("beat_this_small0.onnx nao foi copiado ao lado do executavel de testes");
        return;
    }

    BeatThisDetector d (modelFile);
    REQUIRE (d.isReady());

    ModelGolden g;
    REQUIRE (loadModelGolden (g));
    REQUIRE (g.frames.size() > 0);
    REQUIRE (g.expectedBeats.size() > 0);

    BeatDetection result = d.detect (g.frames);
    REQUIRE (result.valid);

    // 20 ms = 1 frame a 50 fps: tolerancia para diferencas de ponto flutuante
    // entre PyTorch e ONNX Runtime na escolha de picos.
    constexpr double toleranceSeconds = 0.020;

    REQUIRE (result.beatTimes.size() == g.expectedBeats.size());
    for (size_t i = 0; i < result.beatTimes.size(); ++i)
        REQUIRE (std::fabs (result.beatTimes[(size_t) i] - g.expectedBeats[(size_t) i])
                 <= toleranceSeconds);

    REQUIRE (result.downbeatTimes.size() == g.expectedDownbeats.size());
    for (size_t i = 0; i < result.downbeatTimes.size(); ++i)
        REQUIRE (std::fabs (result.downbeatTimes[(size_t) i]
                            - g.expectedDownbeats[(size_t) i]) <= toleranceSeconds);

    // O BPM nao pode sair de um bloco/nivel escolhido dentro do proprio
    // detector. Aqui o oraculo e o estimador puro aplicado aos beats
    // upstream do fixture: o detector tem de reportar o mesmo periodo.
    const auto tempoEstimate = estimateTempo (g.expectedBeats);
    REQUIRE (tempoEstimate.valid);
    REQUIRE (std::fabs (result.bpm - tempoEstimate.bpm) <= 0.001);
    REQUIRE (result.confidence >= 0.0);
    REQUIRE (result.confidence <= 1.0);

    juce::Logger::writeToLog (
        juce::String ("[beat-this-detector] beats=") + juce::String (result.beatTimes.size())
        + " downbeats=" + juce::String (result.downbeatTimes.size())
        + " bpm=" + juce::String (result.bpm, 3)
        + " conf=" + juce::String (result.confidence, 3)
        + " (timestamp bpm=" + juce::String (tempoEstimate.bpm, 3) + ")");
}

//==============================================================================
// A COMPACTACAO do buffer de entrada do reamostrador.
//
// O padrao do frontend realoca o buffer de entrada para descartar o prefixo
// ja consumido. Com `AudioBuffer::setSize` e keepExistingContent=false, a
// realocacao NAO copia o conteudo: o `memmove` anterior fica destruido e o
// reamostrador passa a ler lixo.
//
// O sintoma so aparece muito depois de comecar (o offset so passa de 8192 ao
// fim de varios blocos), e um teste de determinismo nao o apanha: o mesmo
// bloco grande da' duas vezes o mesmo resultado.
//
// Este teste alimenta o MESMO sinal de uma vez e aos pedacos. Se a
// compactacao destruir dados, os frames dos dois caminhos divergem.
//==============================================================================
TEST_CASE ("BeatThisFeatureExtractor: a compactacao do buffer de entrada preserva os dados",
           "[BeatThisFeatureExtractor]")
{
    // 6 s a 48 kHz: o offset de consumo passa de 8192 varias vezes.
    constexpr int   seconds = 6;
    constexpr double rate = 48000.0;
    const int total = (int) (rate * seconds);

    juce::Array<float> entrada;
    entrada.ensureStorageAllocated (total);
    for (int i = 0; i < total; ++i)
        entrada.add (0.3f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 440.0 * i / rate));

    auto correr = [&] (int tamanhoDoBloco) {
        BeatThisFeatureExtractor e;
        REQUIRE (e.initialise (rate));

        for (int offset = 0; offset < total; offset += tamanhoDoBloco)
        {
            const int n = juce::jmin (tamanhoDoBloco, total - offset);
            REQUIRE (e.pushSamples (entrada.getRawDataPointer() + offset, n));
        }

        REQUIRE (e.finish());
        return e.getFrames();
    };

    const auto umBloco   = correr (total);
    const auto porBlocos = correr (4096);

    REQUIRE (umBloco.size() > 0);
    REQUIRE (umBloco.size() == porBlocos.size());

    double maiorDiferenca = 0.0;
    for (size_t f = 0; f < umBloco.size(); ++f)
        for (int b = 0; b < BeatThisFeatureExtractor::melBands; ++b)
            maiorDiferenca = std::fmax (maiorDiferenca,
                (double) std::fabs (porBlocos[f][b] - umBloco[f][b]));

    INFO ("frames=" << umBloco.size() << " maior diferenca=" << maiorDiferenca);

    for (size_t f = 0; f < umBloco.size(); ++f)
        for (int b = 0; b < BeatThisFeatureExtractor::melBands; ++b)
            REQUIRE (porBlocos[f][b] == Catch::Approx (umBloco[f][b]).margin (1.0e-4));
}

//==============================================================================
// D7 (plano de correcoes 2026-12-28, Onda 3): o tensor REAL da saida tem
// de ser validado antes do memcpy.
//
// ort_bridge_run_chunk copiava totalChunk floats de cada saida sem
// verificar tipo nem forma do tensor devolvido pelo Run: um modelo
// substituido com saida [1,1] fazia a copia ler totalChunk floats de um
// tensor de 1 elemento (leitura fora do limite) e devolve-los como se
// fossem a inferencia. A correcao valida FLOAT + rank + dims (ou contagem
// de elementos, no KeyNet) depois do Run e recusa a inferencia em caso de
// divergencia — o detector trata o erro com o fallback DSP.
//==============================================================================
TEST_CASE ("D7: run_chunk recusa modelo com saida [1,1] em vez de [1,T]",
           "[BeatThisDetector][D7]")
{
    juce::File testDataDir;
#if defined(DJDECK_TEST_DATA_DIR)
    testDataDir = juce::File (DJDECK_TEST_DATA_DIR);
#else
    testDataDir = {};
#endif
    REQUIRE (testDataDir.exists ());

    juce::File fixture = testDataDir.getChildFile ("beat_this_wrong_output_shape.onnx");
    REQUIRE (fixture.existsAsFile ());

    // sha256/tamanho pinados para o asset gerado por
    // tools/make_wrong_output_shape_fixture.py (onnx 1.23.2). O modelo e
    // VALIDO (carrega e o Run sucesso) — o que diverge e a forma da saida
    // ([1,1] em vez de [1,T]), exatamente o caso que o validate_signature
    // (so ve nome/rank) nao apanha.
    const char* fixtureSha = "07521835fde8e9c2a074f299a08c97dc917afacc4d2ae49a05b7a01c13398e26";
    REQUIRE (fixture.getSize () == 348);
    juce::String actualSha;
    REQUIRE (FileHash::sha256File (fixture, actualSha));
    REQUIRE (actualSha == juce::String (fixtureSha));

    const std::wstring widePath = fixture.getFullPathName().toWideCharPointer();
    OrtBridgeSessionH session = ort_bridge_create_session ((const void*) widePath.c_str());
    REQUIRE (session != nullptr);   // o modelo e valido: a sessao carrega

    // Entrada valida [1, 4, 128]; saidas esperadas [1, 4]. O modelo
    // malformado devolve [1, 1]: a copia sem validacao leria 4 floats de
    // um tensor de 1 elemento.
    constexpr int totalChunk = 4;
    std::vector<float> input ((size_t) totalChunk * 128, 0.25f);
    std::vector<float> beatOut ((size_t) totalChunk, -1.0f);
    std::vector<float> downbeatOut ((size_t) totalChunk, -1.0f);

    const int rc = ort_bridge_run_chunk (session, input.data(), totalChunk,
                                         beatOut.data(), downbeatOut.data());

    ort_bridge_release_session (session);

    // <- RED antes da correção: rc == 0 (copia OOB devolvida como sucesso).
    REQUIRE (rc == -1);

    // As saidas nao podem ter sido tocadas (a inferencia foi recusada).
    REQUIRE (beatOut[0] == -1.0f);
    REQUIRE (downbeatOut[0] == -1.0f);
}

TEST_CASE ("D7: run_chunk/run_key continuam a aceitar os modelos reais (sem falsos positivos)",
           "[BeatThisDetector][D7]")
{
    // GUARDA (sem RED): antes da correção nao ha validacao nenhuma, logo
    // os modelos reais passam trivialmente; depois dela, a validacao nao
    // pode REJEITAR um modelo legitimo. O RED do D7 vive no caso acima.
    juce::File exeDir =
        juce::File::getSpecialLocation (juce::File::invokedExecutableFile).getParentDirectory();

    // Beat This: entrada [1, T, 128], saidas [1, T].
    {
        juce::File modelFile = exeDir.getChildFile ("beat_this_small0.onnx");
        if (! modelFile.existsAsFile ())
        {
            SKIP ("beat_this_small0.onnx nao foi copiado ao lado do executavel de testes");
            return;
        }

        const std::wstring widePath = modelFile.getFullPathName().toWideCharPointer();
        OrtBridgeSessionH session = ort_bridge_create_session ((const void*) widePath.c_str());
        REQUIRE (session != nullptr);

        constexpr int totalChunk = 8;
        std::vector<float> input ((size_t) totalChunk * 128, 0.0f);
        std::vector<float> beatOut ((size_t) totalChunk, 0.0f);
        std::vector<float> downbeatOut ((size_t) totalChunk, 0.0f);

        const int rc = ort_bridge_run_chunk (session, input.data(), totalChunk,
                                             beatOut.data(), downbeatOut.data());
        ort_bridge_release_session (session);

        REQUIRE (rc == 0);   // modelo legitimo: a validacao nao o rejeita
    }

    // KeyNet: entrada [1, 1, 105, nFrames], saida [1, 24] logits
    // (nBins/numClasses conforme o contrato de KeyModelSession).
    {
        juce::File modelFile = exeDir.getChildFile ("openkeyscan3.onnx");
        if (! modelFile.existsAsFile ())
        {
            SKIP ("openkeyscan3.onnx nao foi copiado ao lado do executavel de testes");
            return;
        }

        const std::wstring widePath = modelFile.getFullPathName().toWideCharPointer();
        OrtBridgeSessionH session = ort_bridge_create_session ((const void*) widePath.c_str());
        REQUIRE (session != nullptr);

        constexpr int nBins = 105;
        constexpr int nFrames = 8;
        constexpr int numClasses = 24;
        std::vector<float> input ((size_t) nBins * nFrames, 0.0f);
        std::vector<float> logits ((size_t) numClasses, 0.0f);

        const int rc = ort_bridge_run_key (session, input.data(), nBins, nFrames,
                                           logits.data(), numClasses);
        ort_bridge_release_session (session);

        REQUIRE (rc == 0);
    }
}

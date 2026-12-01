//==============================================================================
// Testes do BpmDetector (D2).
//
// D2: `BpmDetector::detectAsync()` CORRE A FFT NA MESSAGE THREAD — o
// `MessageManager::callAsync` envolvia a estimativa, ou seja, a deteccao
// bloqueava a interface exatamente como o nome "async" promete que nao
// acontece. Pior: nao tinha CHAMADORES no produto, o que significa que o
// defeito nunca chegou a um utilizador.
//
// A correcao: a estimativa corre numa thread de fundo (juce::Thread) e o
// callback volta para a message thread.
//
// O teste usa um AudioFormatReader de teste que REGISTA EM QUE THREAD foi
// lido — e assim deterministico, sem depender de tempos.
//
// Escritos ANTES do codigo de producao (RED -> GREEN).
//==============================================================================
#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include "BpmDetector.h"

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_core/juce_core.h>
#include <juce_events/juce_events.h>

#include <atomic>
#include <cmath>

using Catch::Approx;

namespace
{
// Estado partilhado com o leitor de teste: em que thread a estimativa leu.
std::atomic<bool> gLeuNaMessageThread { true };
std::atomic<bool> gLeuAlgumaVez { false };

//==============================================================================
// Leitor de teste: devolve uma onda de cliques a um BPM conhecido e guarda
// se a leitura aconteceu na message thread.
//
// A API de leitura do JUCE 9 e' `readSamples()` (inteiros, interleaved).
class ProbeReader : public juce::AudioFormatReader
{
public:
    ProbeReader (double bpmToUse, double seconds = 4.0, double rate = 44100.0)
        : juce::AudioFormatReader (nullptr, "Probe"),
          bpm (bpmToUse),
          sampleRateToUse (rate)
    {
        sampleRate = sampleRateToUse;
        bitsPerSample = 16;
        numChannels = 1;
        lengthInSamples = (juce::int64) (sampleRateToUse * seconds);

        samplesPerBeat = (int) (sampleRateToUse * 60.0 / bpm);
        clickSamples = (int) (sampleRateToUse * 0.01);
    }

    bool readSamples (int* const* destChannels,
                      int numDestChannels,
                      int startOffsetInDestBuffer,
                      juce::int64 startSampleInFile,
                      int numSamples) override
    {
        // A thread que le e a thread que faz a estimativa.
        const bool naMessageThread =
            juce::MessageManager::getInstance()->isThisTheMessageThread();

        gLeuNaMessageThread.store (naMessageThread);
        gLeuAlgumaVez.store (true);

        for (int ch = 0; ch < numDestChannels; ++ch)
        {
            if (destChannels[ch] == nullptr)
                continue;

            for (int i = 0; i < numSamples; ++i)
            {
                const auto pos = (int) startSampleInFile + i;
                const bool isClick = (pos % samplesPerBeat) < clickSamples;
                destChannels[ch][startOffsetInDestBuffer + i] = isClick ? 3600 : 0;
            }
        }

        return true;
    }

private:
    double bpm;
    double sampleRateToUse;
    int samplesPerBeat = 0;
    int clickSamples = 0;
};

//==============================================================================
// Formato de teste: serve o ProbeReader acima.
class ProbeFormat : public juce::AudioFormat
{
public:
    ProbeFormat() : juce::AudioFormat (juce::String ("Probe"), juce::StringArray ("probe")) {}

    juce::StringArray getFileExtensions() const override { return { "probe" }; }
    juce::Array<int> getPossibleSampleRates() override { return { 44100 }; }
    juce::Array<int> getPossibleBitDepths() override { return { 16 }; }
    bool canDoStereo() override { return false; }
    bool canDoMono() override { return true; }
    bool isCompressed() override { return false; }

    juce::AudioFormatReader* createReaderFor (juce::InputStream*, bool) override
    {
        return new ProbeReader (120.0);
    }

    std::unique_ptr<juce::AudioFormatWriter> createWriterFor (
        std::unique_ptr<juce::OutputStream>&, const juce::AudioFormatWriterOptions&) override
    {
        return {};
    }
};

//==============================================================================
// Cria o ficheiro "real" que o formatManager vai abrir. O conteudo nao
// importa: o ProbeFormat e' registado antes e intercepta a abertura.
juce::File makeProbeFile()
{
    auto file = juce::File::getSpecialLocation (juce::File::tempDirectory)
                    .getChildFile ("djdeck_d2_probe.probe");

    if (! file.existsAsFile())
        file.createOutputStream();

    return file;
}

void resetProbeState()
{
    gLeuNaMessageThread.store (true);
    gLeuAlgumaVez.store (false);
}
}

//==============================================================================
TEST_CASE ("D2: a estimativa de BPM NAO corre na message thread", "[debt][D2]")
{
    juce::AudioFormatManager fm;
    fm.registerFormat (new ProbeFormat(), false);

    const auto file = makeProbeFile();
    REQUIRE (file.existsAsFile());

    resetProbeState();

    std::atomic<bool> chamada { false };
    std::atomic<double> bpmRecebido { 0.0 };

    BpmDetector::detectAsync (file, fm,
                               [&] (double bpm)
                               {
                                   bpmRecebido.store (bpm);
                                   chamada.store (true);
                               });

    // RED: hoje a estimativa corre dentro do `MessageManager::callAsync`, na
    // message thread — a interface fica bloqueada durante a deteccao.
    for (int i = 0; i < 100 && ! chamada.load(); ++i)
        juce::MessageManager::getInstance()->runDispatchLoopUntil (20);

    REQUIRE (gLeuAlgumaVez.load());
    REQUIRE_FALSE (gLeuNaMessageThread.load());

    // O callback tem de chegar, e na message thread (unico sitio seguro para
    // tocar na UI).
    REQUIRE (chamada.load());
    REQUIRE (bpmRecebido.load() == Approx (120.0).margin (8.0));

    file.deleteFile();
}

//==============================================================================
TEST_CASE ("D2: o callback de detectAsync corre na message thread", "[debt][D2]")
{
    juce::AudioFormatManager fm;
    fm.registerFormat (new ProbeFormat(), false);

    const auto file = makeProbeFile();
    REQUIRE (file.existsAsFile());

    resetProbeState();

    std::atomic<bool> chamada { false };
    std::atomic<bool> naMessageThread { false };

    BpmDetector::detectAsync (file, fm,
                               [&] (double)
                               {
                                   naMessageThread.store (
                                       juce::MessageManager::getInstance()->isThisTheMessageThread());
                                   chamada.store (true);
                               });

    for (int i = 0; i < 100 && ! chamada.load(); ++i)
        juce::MessageManager::getInstance()->runDispatchLoopUntil (20);

    REQUIRE (chamada.load());
    REQUIRE (naMessageThread.load());

    file.deleteFile();
}

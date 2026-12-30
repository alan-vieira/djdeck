#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include "DeckPlayer.h"
#include "CorpusSignals.h"

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_core/juce_core.h>

#include <cmath>

using Catch::Approx;

//==============================================================================
// T5 (plano de testes 2026-12-28) — resposta em frequência do EQ/filtro do
// DeckPlayer, medida com senos (o passo "seno step" da tríade do plano).
//
// Método: gera-se um seno puro a uma frequência F (corpus::sine), escreve-se
// em WAV, carrega-se no DeckPlayer (modo vinyl, velocidade 1.0 — caminho de
// resampling a razão ~1, transparente; ganho=1.0 é irrelevante porque a razão
// med/flat cancela qualquer ganho fixo). Mede-se o RMS em regime estacionário
// (saltam os primeiros 0.4 s: transitório dos biquads + rampa one-pole do WIP
// + eventual fade-in) e compara-se com a referência FLAT (EQ a 0 dB, filtro em
// bypass) pelo MESMO caminho — a razão isola a ganância do EQ/filtro (o
// resampler cancela porque entra igual nas duas medições).
//
// O que se afirma (margens calibradas contra o esperado, estilo M13):
//   - EQ mid (peak @ 1000 Hz, Q 1.0): NO CENTRO o ganho é o FATOR LINEAR
//     exacto -> +6 dB mede +6 (margem apertada ±0.3 dB).
//   - EQ low/high (shelves @ 250 / 4000 Hz): na banda passante da shelf o
//     ganho tende ao valor da shelf (margem moderada ±1.5 dB — a resposta da
//     shelf não é perfeitamente plana longe do corner).
//   - Filtro LP/HP bipolar (Q 0.7, cutoff = filterCutoffHz): a ±0.5 o cutoff é
//     ≈ 632 Hz (valor verificado no teste do WIP); o seno no cutoff mede
//     ≈ -3 dB (Butterworth Q~0.7); na paragem (>2 oitavas) a atenuação é
//     forte (< -18 dB).
//   - Rosa semeado (corpus::pinkNoise, Kellet): smoke de banda larga — o rosa
//     (PSD ~1/f) pondera os graves muito mais que o branco (PSD plana). Afirma-se
//     a razão graves/agudos do rosa >> do branco: robusto, sem valor absoluto
//     frágil (a escala do Kellet cancela na razão).
//
// Crossfader/gain: já cobertos por M12/M13 (test_channel_strip / test_hotfix);
// o plano pede só "confirmar não-regressão", que os suites existentes dão — aqui
// não se repetem.
//==============================================================================

namespace
{
// O AudioFormatManager NAO e copiavel: cada suite cria o seu (padrao dos
// testes de DeckPlayer existentes).
juce::AudioFormatManager& sharedFormatManager()
{
    static juce::AudioFormatManager fm;
    static bool registered = false;
    if (! registered)
    {
        fm.registerBasicFormats();
        registered = true;
    }
    return fm;
}

// Mede o RMS estacionario (max dos 2 canais — robusto a como o DeckPlayer
// atribui o mono aos canais) da saida para um seno a freqHz com o EQ/filtro
// dados. Vinyl @ 1.0. Salta 0.4 s (transitorio/rampa) e mede 1.2 s.
double measureRms (double freqHz, float lowDb, float midDb, float highDb, float filterAmt)
{
    auto wav = juce::File::getSpecialLocation (juce::File::tempDirectory)
                   .getChildFile ("djdeck_t5_sine.wav");

    const auto sineBuf = corpus::sine (freqHz, 2.0, 44100.0, 0.5f);
    REQUIRE (corpus::writeWav (wav, sineBuf, 44100.0));

    DeckPlayer player { sharedFormatManager() };
    player.prepareToPlay (512, 44100.0);
    player.setSpeedMode (DeckPlayer::SpeedMode::vinyl);
    player.loadURL (juce::URL (wav));
    player.setSpeed (1.0);
    player.setGain (1.0);
    player.setEqLowDb (lowDb);
    player.setEqMidDb (midDb);
    player.setEqHighDb (highDb);
    player.setFilterAmount (filterAmt);
    player.start();

    juce::AudioBuffer<float> buffer (2, 512);
    juce::AudioSourceChannelInfo info (&buffer, 0, 512);

    const int skipBlocks    = (int) std::llround (0.4 * 44100.0 / 512.0);   // ~34
    const int measureBlocks = (int) std::llround (1.2 * 44100.0 / 512.0);   // ~103

    double sumSq0 = 0.0, sumSq1 = 0.0;
    long count = 0;
    for (int b = 0; b < skipBlocks + measureBlocks; ++b)
    {
        player.getNextAudioBlock (info);
        if (b >= skipBlocks)
        {
            const auto* d0 = buffer.getReadPointer (0);
            const auto* d1 = buffer.getReadPointer (1);
            for (int s = 0; s < 512; ++s)
            {
                sumSq0 += (double) d0[s] * (double) d0[s];
                sumSq1 += (double) d1[s] * (double) d1[s];
            }
            count += 512;
        }
    }

    player.stop();
    player.releaseResources();
    wav.deleteFile();

    const double rms0 = std::sqrt (sumSq0 / (double) count);
    const double rms1 = std::sqrt (sumSq1 / (double) count);
    return std::max (rms0, rms1);
}

// Ganho (dB) da cadeia EQ/filtro a freqHz, relativo a referencia flat (EQ 0 dB,
// filtro bypass) medida pelo MESMO caminho. A razao med/flat cancela o
// resampler e qualquer ganho fixo -> isola o EQ/filtro.
double gainDb (double freqHz, float lowDb, float midDb, float highDb, float filterAmt)
{
    const double flat = measureRms (freqHz, 0.0f, 0.0f, 0.0f, 0.0f);
    const double meas = measureRms (freqHz, lowDb,  midDb, highDb, filterAmt);
    REQUIRE (flat > 1e-9);
    INFO ("freq=" << freqHz << " Hz  flat=" << flat << "  meas=" << meas);
    return 20.0 * std::log10 (meas / flat);
}
} // namespace

//==============================================================================
TEST_CASE ("T5: EQ mid (peak @ 1000 Hz, Q 1.0) da o ganho linear exacto — +6/-6/0 dB",
           "[Mixer][freq][EQ]")
{
    const double gPlus  = gainDb (1000.0, 0.0f, +6.0f, 0.0f, 0.0f);
    const double gMinus = gainDb (1000.0, 0.0f, -6.0f, 0.0f, 0.0f);
    const double gFlat  = gainDb (1000.0, 0.0f,  0.0f, 0.0f, 0.0f);
    INFO ("mid+6=" << gPlus << " dB  mid-6=" << gMinus << " dB  flat=" << gFlat << " dB");
    REQUIRE (gPlus  == Approx (+6.0).margin (0.3));
    REQUIRE (gMinus == Approx (-6.0).margin (0.3));
    REQUIRE (gFlat  == Approx ( 0.0).margin (0.1));   // sanidade: EQ flat = transparencia
}

//==============================================================================
TEST_CASE ("T5: EQ low shelf (@ 250 Hz) na banda passante (~80 Hz) da ~+6 dB",
           "[Mixer][freq][EQ]")
{
    const double g = gainDb (80.0, +6.0f, 0.0f, 0.0f, 0.0f);
    INFO ("low shelf +6 dB @ 80 Hz -> " << g << " dB");
    REQUIRE (g == Approx (+6.0).margin (1.5));
}

//==============================================================================
TEST_CASE ("T5: EQ high shelf (@ 4000 Hz) na banda passante (~8000 Hz) da ~+6 dB",
           "[Mixer][freq][EQ]")
{
    const double g = gainDb (8000.0, 0.0f, 0.0f, +6.0f, 0.0f);
    INFO ("high shelf +6 dB @ 8000 Hz -> " << g << " dB");
    REQUIRE (g == Approx (+6.0).margin (1.5));
}

//==============================================================================
TEST_CASE ("T5: filtro passa-baixa (filter=+0.5, cutoff~632 Hz): -3 dB no cutoff, paragem forte",
           "[Mixer][freq][filtro]")
{
    const double atCutoff   = gainDb (632.0, 0.0f, 0.0f, 0.0f, +0.5f);
    const double inStopband = gainDb (5000.0, 0.0f, 0.0f, 0.0f, +0.5f);
    INFO ("LP @632 Hz=" << atCutoff << " dB   @5000 Hz=" << inStopband << " dB");
    REQUIRE (atCutoff   == Approx (-3.0).margin (1.0));
    REQUIRE (inStopband < -18.0);   // ~3 oitavas acima do cutoff -> decaimento forte
}

//==============================================================================
TEST_CASE ("T5: filtro passa-alta (filter=-0.5, cutoff~632 Hz): -3 dB no cutoff, paragem forte",
           "[Mixer][freq][filtro]")
{
    const double atCutoff   = gainDb (632.0, 0.0f, 0.0f, 0.0f, -0.5f);
    const double inStopband = gainDb (100.0, 0.0f, 0.0f, 0.0f, -0.5f);
    INFO ("HP @632 Hz=" << atCutoff << " dB   @100 Hz=" << inStopband << " dB");
    REQUIRE (atCutoff   == Approx (-3.0).margin (1.0));
    REQUIRE (inStopband < -18.0);   // ~2.7 oitavas abaixo do cutoff -> decaimento forte
}

//==============================================================================
TEST_CASE ("T5: rosa semeado pondera os graves muito mais que o branco (smoke banda-larga)",
           "[Mixer][freq][rosa]")
{
    // Razao energia(abaixo de 1 kHz) / energia(acima de 1 kHz), medida com
    // biquads LP/HP sobre o buffer. Rosa (PSD ~1/f): energia graves e agudos da
    // mesma ordem. Branco (PSD plana): energia por banda ∝ largura de banda ->
    // os agudos (banda muito mais larga em Hz) dominam -> razao muito < 1.
    // Comparar rosa vs branco e robusto (nao depende da escala absoluta).
    const auto bandRatio = [] (const juce::AudioBuffer<float>& buf)
    {
        // Padrao do proprio DeckPlayer.cpp (eq.low.setCoefficients): IIRFilter
        // por valor + coeficientes. NAO ha fabrica estatica IIRFilter::create.
        juce::IIRFilter lp;
        lp.setCoefficients (juce::IIRCoefficients::makeLowPass  (44100.0, 1000.0, 0.7f));
        juce::IIRFilter hp;
        hp.setCoefficients (juce::IIRCoefficients::makeHighPass (44100.0, 1000.0, 0.7f));

        auto low  = buf;   // copias para processar in-place
        auto high = buf;
        lp.processSamples (low.getWritePointer (0),  low.getNumSamples());
        hp.processSamples (high.getWritePointer (0), high.getNumSamples());

        double eLow = 0.0, eHigh = 0.0;
        for (int i = 0; i < buf.getNumSamples(); ++i)
        {
            const double l = low.getSample  (0, i);
            const double h = high.getSample (0, i);
            eLow  += l * l;
            eHigh += h * h;
        }
        return eLow / juce::jmax (eHigh, 1e-12);
    };

    const auto pink  = corpus::pinkNoise  (2.0, 44100.0, 42u);
    const auto white = corpus::whiteNoise (2.0, 44100.0, 42u);

    const double pinkRatio  = bandRatio (pink);
    const double whiteRatio = bandRatio (white);
    INFO ("rosa  low/high=" << pinkRatio << "   branco low/high=" << whiteRatio);

    // Nao degenerado.
    REQUIRE (pink.getNumSamples() > 0);
    REQUIRE (std::isfinite (pinkRatio));
    // Discriminador: o rosa pondera os graves muito mais que o branco.
    REQUIRE (pinkRatio > whiteRatio * 3.0);
}
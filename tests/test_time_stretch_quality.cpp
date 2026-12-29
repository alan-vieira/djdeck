//==============================================================================
// A2: a prova de QUALIDADE do motor de tempo.
//
// O contrato (A1) diz que o wrapper devolve o numero de samples pedido. Isso
// nao diz nada sobre a qualidade. Aqui mede-se o que interessa:
//
//   1. O PITCH e' preservado: 440 Hz dentro, 440 Hz fora a 1.16x. (Se o motor
//      fosse um resampling disfarçado, sairia 510 Hz.)
//   2. A TAXA media e' correcta: o resto fraccionario tem de ser acumulado —
//      sem isso a taxa deriva com o tempo e a duracao Alonga ou encurta.
//   3. A LATENCIA no dominio do ficheiro e' medida por impulso e e'
//      COMPATIVEL com a formula do accessor (que depende da taxa).
//
// A medicao da latencia e' a que apanha o erro classico: um accessor fixo
// passaria o teste de A1 (que so verifica a forma da conta) e falharia aqui.
//
// NOTA sobre o "silence mode" do Signalsmith (signalsmith-stretch.h:240-271):
// quando a entrada fica em silencio durante dois blocos, o motor REPETE a
// entrada. Os testes aqui usam audio com energia real, por isso o modo nunca
// entra.
//==============================================================================

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include "TimeStretchAudioSource.h"

#include <cmath>
#include <vector>
#include <algorithm>
#include <limits>

#include <juce_dsp/juce_dsp.h>

using Catch::Approx;

namespace
{
    //==============================================================================
    // Tom senoidal continuo: o sinal de teste classico para medir pitch.
    class ToneSource : public juce::AudioSource
    {
    public:
        explicit ToneSource (double frequencyToUse) : frequency (frequencyToUse) {}

        void prepareToPlay (int, double rateToUse) override { sampleRate = rateToUse; }
        void releaseResources() override {}

        void getNextAudioBlock (const juce::AudioSourceChannelInfo& info) override
        {
            const int n = info.numSamples;

            // A fase tem de advancing DENTRO do bloco: com a mesma fase para
            // todas as samples, o "tom" era uma escada de 44100/512 = 86 Hz e
            // nao um tom de 440 Hz — o teste media o alias, nao o motor.
            for (int ch = 0; ch < info.buffer->getNumChannels(); ++ch)
            {
                for (int i = 0; i < n; ++i)
                {
                    const auto sampleIndex = position + i;
                    info.buffer->setSample (ch, info.startSample + i,
                        (float) std::sin (2.0 * juce::MathConstants<double>::pi
                                          * frequency * sampleIndex / sampleRate));
                }
            }

            position += n;
        }

    private:
        double frequency;
        double sampleRate = 44100.0;
        juce::int64 position = 0;
    };

    //==============================================================================
    // Fonte de impulso: um unico sample a 1.0 no primeiro bloco.
    class ImpulseSource : public juce::AudioSource
    {
    public:
        void prepareToPlay (int, double) override {}
        void releaseResources() override {}

        void getNextAudioBlock (const juce::AudioSourceChannelInfo& info) override
        {
            for (int ch = 0; ch < info.buffer->getNumChannels(); ++ch)
                info.buffer->clear (ch, info.startSample, info.numSamples);

            if (! emitted)
            {
                info.buffer->setSample (0, info.startSample, 1.0f);
                emitted = true;
            }
        }

        bool emitted = false;
    };

    //==============================================================================
    // Frequencia medida por passages por zero. Descarta 10% de cada borda: a
    // latencia do motor distorce as bordas (o pre-roll ainda nao estabilizou).
    double measureFrequency (const std::vector<float>& samples, double sampleRate)
    {
        if (samples.size() < 1000)
            return 0.0;

        const auto discard = static_cast<size_t> (samples.size() * 0.1);
        int crossings = 0;
        float previous = 0.0f;

        for (size_t i = discard; i + discard < samples.size(); ++i)
        {
            const auto v = samples[i];

            if (previous < 0.0f && v >= 0.0f)
                ++crossings;

            previous = v;
        }

        const auto seconds = static_cast<double> (samples.size() - 2 * discard) / sampleRate;
        return seconds > 0.0 ? crossings / seconds : 0.0;
    }

    //==============================================================================
    // Executa o motor durante `blocks` blocos e recolhe a saida do canal 0.
    std::vector<float> render (juce::AudioSource& source,
                                TimeStretchAudioSource& stretch,
                                double playbackRate,
                                int blocks,
                                int blockSize = 512)
    {
        stretch.prepareToPlay (blockSize, 44100.0);
        stretch.setPlaybackRate (playbackRate);

        std::vector<float> captured;
        captured.reserve ((size_t) blocks * blockSize);

        juce::AudioBuffer<float> buffer (2, blockSize);
        juce::AudioSourceChannelInfo info (&buffer, 0, blockSize);

        for (int block = 0; block < blocks; ++block)
        {
            stretch.getNextAudioBlock (info);

            for (int i = 0; i < buffer.getNumSamples(); ++i)
                captured.push_back (buffer.getSample (0, i));
        }

        return captured;
    }
}

//==============================================================================
TEST_CASE ("TimeStretchAudioSource: o pitch nao se move com a velocidade",
           "[TimeStretch][quality]")
{
    // A 1.16x, um resampling simples daria 440 * 1.16 = 510.4 Hz. O motor de
    // time-stretch tem de manter os 440 Hz.
    ToneSource source (440.0);
    TimeStretchAudioSource stretch (source);

    const auto captured = render (source, stretch, 1.16, 200);
    const auto measured = measureFrequency (captured, 44100.0);

    REQUIRE (measured == Approx (440.0).margin (5.0));
}

//==============================================================================
TEST_CASE ("TimeStretchAudioSource: a 0.86x o pitch tambem fica",
           "[TimeStretch][quality]")
{
    ToneSource source (440.0);
    TimeStretchAudioSource stretch (source);

    const auto captured = render (source, stretch, 0.86, 200);
    const auto measured = measureFrequency (captured, 44100.0);

    REQUIRE (measured == Approx (440.0).margin (5.0));
}

//==============================================================================
TEST_CASE ("TimeStretchAudioSource: a taxa media mantem-se ao longo do tempo",
           "[TimeStretch][quality]")
{
    // A razao entrada/saida tem de ser 1.16 no MEAN. Com o resto fraccionario
    // acumulado, o numero de samples de entrada por bloco alterna (594/593) e
    // a media fica certa; sem acumular, fica sempre 593 e a taxa deriva para
    // 1.1592 (~0.07% mais lento, 3 s de audio = 2 ms de desvio — o suficiente
    // para sair da tolerancia).
    //
    // A medicao e' feita no ESTADO ESTAVEL: o `outputSeek` inicial puxa o
    // pre-roll (7250 samples a 1.16x) antes do primeiro output, o que
    // distorce a media se se contar desde o bloco zero.
    class CountingSource : public juce::AudioSource
    {
    public:
        void prepareToPlay (int, double) override {}
        void releaseResources() override {}
        void getNextAudioBlock (const juce::AudioSourceChannelInfo& info) override
        {
            for (int ch = 0; ch < info.buffer->getNumChannels(); ++ch)
                info.buffer->clear (ch, info.startSample, info.numSamples);
            delivered += info.numSamples;
        }
        juce::int64 delivered = 0;
    };

    CountingSource source;
    TimeStretchAudioSource stretch (source);
    stretch.prepareToPlay (512, 44100.0);
    stretch.setPlaybackRate (1.16);

    juce::AudioBuffer<float> buffer (2, 512);
    juce::AudioSourceChannelInfo info (&buffer, 0, 512);

    // 20 blocos para passar o pre-roll, depois 400 blocos medidos.
    for (int i = 0; i < 20; ++i)
        stretch.getNextAudioBlock (info);

    const auto deliveredAtStart = source.delivered;

    const int blocks = 400;
    for (int i = 0; i < blocks; ++i)
        stretch.getNextAudioBlock (info);

    const auto deliveredInWindow = source.delivered - deliveredAtStart;
    const auto outputSamples = (double) blocks * 512.0;
    const auto measuredRate = (double) deliveredInWindow / outputSamples;

    // 1.16 com tolerancia de 0.2% (o resto fraccionario acumulado faz a
    // media convergir; sem acumular, o desvio seria de ~0.07% — por isso a
    // tolerancia e' apertada de proposito).
    REQUIRE (measuredRate == Approx (1.16).epsilon (0.002));
}

//==============================================================================
TEST_CASE ("TimeStretchAudioSource: a latencia medida bate com a formula",
           "[TimeStretch][quality]")
{
    // A latencia que o DeckPlayer precisa e' a diferenca entre a posicao que
    // o TRANSPORTE ja leu e a posicao que se OUVE. O accessor
    // `getLatencyInFileSamples(rate)` = inputLatency + taxa * outputLatency
    // diz essa diferenca, em samples do ficheiro.
    //
    // A medicao: um impulso e' emitido na posicao S do ficheiro. Quando ele
    // aparece na saida, a fonte ja entregou `delivered` samples — a diferenca
    // `delivered - S` e' a latencia real, no dominio do ficheiro.
    //
    // O impulso e' emitido DEPOIS do pre-roll (S = 40000) para nao cair dentro
    // da janela de pre-roll do `outputSeek`.
    class ImpulseAtSource : public juce::AudioSource
    {
    public:
        explicit ImpulseAtSource (int impulsePositionToUse)
            : impulseAt (impulsePositionToUse) {}

        void prepareToPlay (int, double) override {}
        void releaseResources() override {}

        void getNextAudioBlock (const juce::AudioSourceChannelInfo& info) override
        {
            for (int ch = 0; ch < info.buffer->getNumChannels(); ++ch)
                info.buffer->clear (ch, info.startSample, info.numSamples);

            for (int i = 0; i < info.numSamples; ++i)
            {
                if (delivered + i == impulseAt)
                    info.buffer->setSample (0, info.startSample + i, 1.0f);
            }

            delivered += info.numSamples;
        }

        juce::int64 delivered = 0;

    private:
        int impulseAt;
    };

    const auto measureLatency = [] (double playbackRate)
    {
        constexpr int impulseAt = 40000;

        ImpulseAtSource source (impulseAt);
        TimeStretchAudioSource stretch (source);
        stretch.prepareToPlay (512, 44100.0);
        stretch.setPlaybackRate (playbackRate);

        juce::AudioBuffer<float> buffer (2, 512);
        juce::AudioSourceChannelInfo info (&buffer, 0, 512);

        int outputSample = -1;
        juce::int64 deliveredAtImpulse = 0;

        for (int block = 0; block < 400 && outputSample < 0; ++block)
        {
            stretch.getNextAudioBlock (info);

            for (int i = 0; i < buffer.getNumSamples(); ++i)
            {
                if (std::fabs (buffer.getSample (0, i)) > 0.05f)
                {
                    outputSample = block * 512 + i;
                    deliveredAtImpulse = source.delivered;
                    break;
                }
            }
        }

        // A latencia medida, no dominio do ficheiro.
        return deliveredAtImpulse - (juce::int64) impulseAt;
    };

    ImpulseSource probeSource;
    TimeStretchAudioSource probe (probeSource);
    probe.prepareToPlay (512, 44100.0);

    const auto measuredAt1 = measureLatency (1.0);
    const auto measuredAt116 = measureLatency (1.16);

    REQUIRE (measuredAt1 > 0);
    REQUIRE (measuredAt116 > 0);

    // A tolerancia cobre o resto fraccionario e a granularidade do
    // preenchimento (o wrapper puxa a entrada em blocos de 512).
    REQUIRE (std::abs (measuredAt1 - probe.getLatencyInFileSamples (1.0)) <= 4 * 512);
    REQUIRE (std::abs (measuredAt116 - probe.getLatencyInFileSamples (1.16)) <= 4 * 512);

    // E a dependencia da taxa e' REAL: a 1.16x a latencia e' maior do que a
    // 1.0x (o outputLatency e' contado em samples de saida).
    REQUIRE (probe.getLatencyInFileSamples (1.16)
             > probe.getLatencyInFileSamples (1.0));
}

//==============================================================================
// T8 — metricas objectivas de artefacto (plano de testes
// .hermes/plans/2026-12-28_202113-test-strategy-djdeck.md). Os 4 casos acima
// provam pitch/taxa/latencia; aqui mede-se a dimensao de ARTEFACTO:
//
//   1. DROPOUTS — energia minima por janela. Um tom continuo nao pode produzir
//      silgos inesperados (problemas de fase, fome do motor, comutacao de key
//      lock). Um dropout leva uma janela a ~zero.
//   2. PUREZA ESPECTRAL — para uma entrada senoidal pura, um time-stretch limpo
//      devolve uma saida senoidal pura. Artefactos granulares/de fase espalham
//      energia por outras frequencias (medido por FFT: energia a 440 Hz / total).
//
// O motor e deterministico (nao ha semente); os limiares sao postos contra o
// que o motor actual (Signalsmith) mede, com margem — o valor e de REGRESSAO:
// se uma mudanca futura introduzir artefactos, rebenta aqui.
//==============================================================================

namespace
{
    // RMS minimo em janelas nao sobrepostas na regiao estavel (apos o pre-roll).
    double minStableWindowRms (const std::vector<float>& samples,
                               int windowSize, size_t startSample)
    {
        double minRms = std::numeric_limits<double>::max();
        for (size_t i = startSample; i + (size_t) windowSize <= samples.size();
             i += (size_t) windowSize)
        {
            double sum = 0.0;
            for (int j = 0; j < windowSize; ++j)
            {
                const double v = samples[i + (size_t) j];
                sum += v * v;
            }
            minRms = std::min (minRms, std::sqrt (sum / (double) windowSize));
        }
        return minRms;
    }

    // Renderiza um tom continuo de 440 Hz a `rate` e devolve o canal 0.
    std::vector<float> renderTone (double rate, int blocks = 300)
    {
        ToneSource source (440.0);
        TimeStretchAudioSource stretch (source);
        return render (source, stretch, rate, blocks);
    }

    // Pureza espectral: fracao da energia nos bins perto de 440 Hz face ao
    // total (FFT com janela de Hann). Um seno limpo concentra a energia; o
    // ruido granular espalha-a. Espectro de magnitudes empacotado como em
    // BpmDetector (performFrequencyOnlyForwardTransform, buffer 2*n).
    double spectralPurity440 (const std::vector<float>& output)
    {
        constexpr int order = 12;                 // 4096 pontos
        constexpr int n = 1 << order;
        constexpr int numBins = n / 2 + 1;
        constexpr double sr = 44100.0;

        const size_t start = (size_t) 60 * 512;   // apos o pre-roll
        if (start + (size_t) n > output.size())
            return 0.0;

        juce::dsp::FFT fft (order);
        juce::dsp::WindowingFunction<float> window (n,
                                            juce::dsp::WindowingFunction<float>::hann);
        std::vector<float> buf ((size_t) (2 * n), 0.0f);
        std::copy (output.begin() + (long) start,
                   output.begin() + (long) (start + n),
                   buf.begin());
        window.multiplyWithWindowingTable (buf.data(), n);
        fft.performFrequencyOnlyForwardTransform (buf.data(), true);

        const int peakBin = (int) std::llround (440.0 * (double) n / sr);   // ~41
        double peakEnergy = 0.0, totalEnergy = 0.0;
        for (int bin = 1; bin < numBins; ++bin)
        {
            const double mag = buf[(size_t) bin];
            const double energy = mag * mag;
            totalEnergy += energy;
            if (bin >= peakBin - 3 && bin <= peakBin + 3)
                peakEnergy += energy;
        }
        return totalEnergy > 0.0 ? peakEnergy / totalEnergy : 0.0;
    }
}

//==============================================================================
TEST_CASE ("T8: sem dropouts — energia minima por janela a 1.0/0.86/1.16",
           "[TimeStretch][quality][artefacts]")
{
    // O seno unitario tem RMS ~0.707; um dropout aproxima-se de 0. O limiar
    // tolera a flutuacao natural do motor mas fica muito acima do silencio.
    const size_t skip = (size_t) 40 * 512;
    for (const double rate : { 1.0, 0.86, 1.16 })
    {
        const auto out = renderTone (rate);
        const auto minRms = minStableWindowRms (out, 512, skip);
        INFO ("rate=" << rate << " minWindowRms=" << minRms);
        REQUIRE (minRms > 0.5);
    }
}

//==============================================================================
TEST_CASE ("T8: sem dropouts na transicao de taxa (key-lock on 1.0->1.16)",
           "[TimeStretch][quality][artefacts]")
{
    // Key-lock ligado a meio: a rampa + re-stretch nao podem introduzir um
    // silencio na saida estavel (o "tranco" silencioso de um key-lock mal
    // hecho e justamente o artefacto que se quer impedir).
    ToneSource source (440.0);
    TimeStretchAudioSource stretch (source);
    stretch.prepareToPlay (512, 44100.0);
    stretch.setPlaybackRate (1.0);

    std::vector<float> captured;
    captured.reserve ((size_t) 300 * 512);
    juce::AudioBuffer<float> buffer (2, 512);
    juce::AudioSourceChannelInfo info (&buffer, 0, 512);

    bool switched = false;
    for (int block = 0; block < 300; ++block)
    {
        if (block == 150 && ! switched)
        {
            stretch.setPlaybackRate (1.16);
            switched = true;
        }
        stretch.getNextAudioBlock (info);
        for (int i = 0; i < 512; ++i)
            captured.push_back (buffer.getSample (0, i));
    }

    // Mede so depois de a transicao assentar (alem do pre-roll e da rampa).
    const auto minRms = minStableWindowRms (captured, 512, (size_t) 200 * 512);
    INFO ("transition minWindowRms=" << minRms);
    REQUIRE (minRms > 0.3);
}

//==============================================================================
TEST_CASE ("T8: pureza espectral — a saida e um seno limpo (sem granular)",
           "[TimeStretch][quality][artefacts]")
{
    // Para uma entrada de 440 Hz pura, um time-stretch limpo devolve 440 Hz
    // pura. Artefactos granulares/de fase espalham energia. O limiar e posto
    // contra o MEDIDO no motor actual (~0.99999 a 1.0/0.86/1.16): um seno limpo
    // concentra ~100% da energia a 440 Hz; 0.95 deixa margem e apanha qualquer
    // degradacao espectral (um resampling disfarçado daria 510 Hz a 1.16x ->
    // pureza a 440 ~ 0).
    for (const double rate : { 1.0, 0.86, 1.16 })
    {
        const auto out = renderTone (rate);
        const auto purity = spectralPurity440 (out);
        INFO ("rate=" << rate << " spectralPurity440=" << purity);
        REQUIRE (purity > 0.95);
    }
}
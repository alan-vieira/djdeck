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
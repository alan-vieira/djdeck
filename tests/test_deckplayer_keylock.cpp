//==============================================================================
// A3: o modo Key Lock no DeckPlayer.
//
// O que se fixa aqui:
//
//   1. O modo e' `vinyl` por omissao (hoje e' a unica realidade) e troca para
//      `keyLock` sem precisar de audio tocando.
//   2. A RAZAO LOGICA (getSpeed()) e' a mesma nos dois modos — o valor que o
//      sync comanda nao muda com o motor. (Um sinal invertido aqui e' a classe
//      de bug mais comum nesta integracao.)
//   3. O BPM EFETIVO vem do PLAYER (getEffectiveBpm()), nao do slider. E' a
//      fonte de verdade unica: se o jog calcular a partir do slider, passa a
//      mentir quando um comando externo (o sync) comanda fora da faixa.
//   4. O SLIDER e' um TRIM RELATIVO: com um comando externo a definir a base,
//      um toque no slider nao cancela o comando — ajusta-o.
//   5. A latencia do motor e' compensada na posicao audivel (o que o deck
//      mostra tem de ser o que se OUVE).
//==============================================================================

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include "DeckPlayer.h"
#include "TimeStretchAudioSource.h"

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_audio_formats/juce_audio_formats.h>

using Catch::Approx;

namespace
{
    // WAV de impulso no directorio temporario — o mesmo padrao dos outros
    // testes de deck. O ficheiro e' APAGADO antes de escrever (o
    // `juce::File::createOutputStream()` nao trunca).
    juce::File impulseWav (double lengthSeconds)
    {
        auto file = juce::File::getSpecialLocation (juce::File::tempDirectory)
                        .getChildFile ("djdeck_keylock_impulse.wav");

        const double rate = 44100.0;
        const int n = static_cast<int> (rate * lengthSeconds);

        juce::AudioBuffer<float> buffer (1, n);
        buffer.clear();
        buffer.setSample (0, n / 2, 1.0f);

        juce::WavAudioFormat wav;
        juce::AudioFormatWriterOptions options;
        options = options.withSampleRate (rate).withNumChannels (1).withBitsPerSample (16);

        if (file.existsAsFile())
            file.deleteFile();

        std::unique_ptr<juce::OutputStream> stream { file.createOutputStream().release() };
        auto writer = wav.createWriterFor (stream, options);

        if (writer != nullptr)
        {
            writer->writeFromAudioSampleBuffer (buffer, 0, n);
            writer.reset();
        }

        return file;
    }

    DeckPlayer makePlayer (juce::AudioFormatManager& formatManager)
    {
        formatManager.registerBasicFormats();
        return DeckPlayer (formatManager);
    }

    // Puxa `blocks` blocos de audio: e' o que faz a thread de audio correr e
    // a rampa da taxa do motor chegar ao alvo.
    void pullBlocks (DeckPlayer& player, int blocks)
    {
        juce::AudioBuffer<float> buffer (2, 512);
        juce::AudioSourceChannelInfo info (&buffer, 0, 512);

        for (int b = 0; b < blocks; ++b)
            player.getNextAudioBlock (info);
    }
}

//==============================================================================
TEST_CASE ("DeckPlayer: o modo por omissao e' vinyl", "[KeyLock]")
{
    juce::AudioFormatManager formatManager;
    DeckPlayer player = makePlayer (formatManager);

    REQUIRE (player.getSpeedMode() == DeckPlayer::SpeedMode::vinyl);
}

//==============================================================================
TEST_CASE ("DeckPlayer: o modo Key Lock troca-se sem audio", "[KeyLock]")
{
    juce::AudioFormatManager formatManager;
    DeckPlayer player = makePlayer (formatManager);

    player.setSpeedMode (DeckPlayer::SpeedMode::keyLock);
    REQUIRE (player.getSpeedMode() == DeckPlayer::SpeedMode::keyLock);

    player.setSpeedMode (DeckPlayer::SpeedMode::vinyl);
    REQUIRE (player.getSpeedMode() == DeckPlayer::SpeedMode::vinyl);
}

//==============================================================================
TEST_CASE ("DeckPlayer: a razao logica e' a mesma nos dois modos",
           "[KeyLock]")
{
    // O valor que o sync comanda e' o MESMO nos dois motores: 1.16x e' 16%
    // mais rapido no vinyl (com o pitch a subir) e no key lock (com o pitch
    // intacto). Se os dois modos invertessem o sinal, a musica mudaria de
    // velocidade para o lado errado.
    juce::AudioFormatManager formatManager;
    DeckPlayer player = makePlayer (formatManager);

    player.setSpeed (1.16);
    REQUIRE (player.getSpeed() == Approx (1.16));

    player.setSpeedMode (DeckPlayer::SpeedMode::keyLock);
    REQUIRE (player.getSpeed() == Approx (1.16));

    player.setSpeed (0.84);
    REQUIRE (player.getSpeed() == Approx (0.84));

    player.setSpeedMode (DeckPlayer::SpeedMode::vinyl);
    REQUIRE (player.getSpeed() == Approx (0.84));
}

//==============================================================================
TEST_CASE ("DeckPlayer: o BPM efectivo vem do player, nao do slider",
           "[KeyLock]")
{
    juce::AudioFormatManager formatManager;
    DeckPlayer player = makePlayer (formatManager);

    player.setBpm (128.0);
    player.setSpeed (1.16);

    // 128 × 1.16 — e nao o calculo do jog a partir do valor do slider.
    REQUIRE (player.getEffectiveBpm() == Approx (128.0 * 1.16));

    // E com o trim a zero, o BPM efectivo acompanha a razao base.
    player.setSpeedTrim (0.0);
    REQUIRE (player.getEffectiveBpm() == Approx (128.0 * 1.16));
}

//==============================================================================
TEST_CASE ("DeckPlayer: o slider e' um trim relativo a base", "[KeyLock]")
{
    juce::AudioFormatManager formatManager;
    DeckPlayer player = makePlayer (formatManager);

    // Um comando externo (o sync) define a base.
    player.setSpeed (1.20);

    // O utilizador mexe no slider: o trim e' POR CIMA da base, nao absoluto.
    player.setSpeedTrim (0.0);
    REQUIRE (player.getSpeed() == Approx (1.20));

    player.setSpeedTrim (5.0);
    REQUIRE (player.getSpeed() == Approx (1.20 * 1.05));

    // E a base nao foi destruida pelo trim.
    player.setSpeedTrim (-3.0);
    REQUIRE (player.getSpeed() == Approx (1.20 * 0.97));
}

//==============================================================================
TEST_CASE ("DeckPlayer: sem comando externo, o trim e' a razao absoluta",
           "[KeyLock]")
{
    // Sem sync, a base e' 1.0 e o trim comporta-se como o slider de pitch de
    // sempre: 5% a mais = 1.05x.
    juce::AudioFormatManager formatManager;
    DeckPlayer player = makePlayer (formatManager);

    player.setSpeedTrim (5.0);
    REQUIRE (player.getSpeed() == Approx (1.05));

    player.setSpeedTrim (-16.0);
    REQUIRE (player.getSpeed() == Approx (0.84));
}

//==============================================================================
TEST_CASE ("DeckPlayer: o trim fica limitado a faixa do slider", "[KeyLock]")
{
    juce::AudioFormatManager formatManager;
    DeckPlayer player = makePlayer (formatManager);

    // O slider de pitch tem faixa fixa (+-16%); o trim nao pode sair dela.
    player.setSpeedTrim (80.0);
    REQUIRE (player.getSpeed() == Approx (1.16));

    player.setSpeedTrim (-80.0);
    REQUIRE (player.getSpeed() == Approx (0.84));
}

//==============================================================================
TEST_CASE ("DeckPlayer: a latencia do motor e' zero no modo vinyl",
           "[KeyLock]")
{
    // Sem motor de tempo, nao ha latencia dele — apenas o lead do transporte,
    // que ja e' compensado hoje.
    juce::AudioFormatManager formatManager;
    DeckPlayer player = makePlayer (formatManager);

    player.setSpeedMode (DeckPlayer::SpeedMode::vinyl);
    REQUIRE (player.getEngineLatencySeconds() == Approx (0.0).margin (1.0e-9));
}

//==============================================================================
TEST_CASE ("DeckPlayer: em key lock a latencia do motor depende da taxa",
           "[KeyLock]")
{
    juce::AudioFormatManager formatManager;
    DeckPlayer player = makePlayer (formatManager);

    // O motor so conhece a sua latencia DEPOIS de preparado (o Signalsmith
    // calcula-a na configuracao do STFT). Sem prepareToPlay, inputLatency() e
    // outputLatency() sao zero e a latencia do motor e indistinguivel de zero.
    player.prepareToPlay (512, 44100.0);

    player.setSpeedMode (DeckPlayer::SpeedMode::keyLock);
    player.setBpm (128.0);

    const auto wav = impulseWav (3.0);
    REQUIRE (wav.existsAsFile());
    player.loadURL (juce::URL (wav));

    // A carga poe sourceSampleRate; sem ele a latencia e' convertida com a
    // taxa por omissao (44100), que coincide neste teste.
    REQUIRE (player.getLengthInSeconds() > 0.0);

    player.setSpeed (1.0);
    const auto latencyAt1 = player.getEngineLatencySeconds();

    player.setSpeed (1.16);

    // A latencia que o motor VAI ter (a taxa alvo) salta logo.
    //
    // A latencia que o motor TEM (a taxa ACTUAL) so muda quando a rampa
    // chega ao alvo — e' essa a que se desconta para saber o que se ouve.
    // As duas sao a MESMA coisa depois que a rampa acaba.
    REQUIRE (player.getTargetEngineLatencySeconds() > latencyAt1);

    // Deixa a rampa chegar ao alvo: o primeiro bloco faz o `outputSeek` do
    // motor, que salta a rampa e fica na taxa pedida.
    pullBlocks (player, 8);

    const auto latencyAt116 = player.getEngineLatencySeconds();

    // A latencia CRESCE com a taxa — e' o que a formula
    // inputLatency + taxa × outputLatency diz. Um accessor fixo passaria a
    // primeira assercao e falharia esta.
    REQUIRE (latencyAt1 > 0.0);
    REQUIRE (latencyAt116 > latencyAt1);

    // E a diferenca e' a do MOTOR (outputLatency × 0.16), nao do transporte:
    // a 44.1 kHz, 3969 samples de outputLatency × 0.16 = ~635 samples.
    REQUIRE ((latencyAt116 - latencyAt1) * 44100.0 == Approx (635.0).margin (60.0));

    // E agora a latencia ACTUAL e' a mesma que a ALVO: a rampa terminou.
    REQUIRE (player.getEngineLatencySeconds()
             == Approx (player.getTargetEngineLatencySeconds()).margin (1.0e-6));

    wav.deleteFile();
}


//==============================================================================
// B3: o syncmando no tempo — e ao desligar, o deck NAO pode dar um tranco.
//
// Enquanto o SYNC manda, a base e' escrita por ele e o trim multiplica-a (o
// trim fica cosmético — decisão do utilizador, como no Serato). Ao desligar,
// o tempo audível passa a ser base x (1 + trim): se a base continuasse a do
// sync, o tempo SALTARIA pelo factor do trim. Congela-se o tempo audível na
// base eo trim continua onde o utilizador o deixou.
//==============================================================================
TEST_CASE ("DeckPlayer: desligar o sync congela o tempo audivel na base",
           "[KeyLock][Sync]")
{
    juce::AudioFormatManager formatManager;
    DeckPlayer player = makePlayer (formatManager);

    // O escravo estava sincronizado: base do sync + trim do utilizador.
    player.setSpeed (1.20);          // a base escrita pelo sync
    player.setSpeedTrim (10.0);      // +10% de trim cosmético

    const auto audivelAntes = player.getSpeed();

    player.freezeAudibleSpeedIntoBase();

    // O tempo AUDIVEL não muda: não há tranco ao desligar o sync.
    REQUIRE (player.getSpeed() == Approx (audivelAntes).margin (1.0e-9));

    // E o trim continua onde estava — não é apagado, só deixa de valer.
    REQUIRE (player.getSpeedTrim() == Approx (10.0).margin (1.0e-9));

    // Sem trim, congelar é um não-evento (a base já é o tempo audível).
    player.setSpeedTrim (0.0);
    player.setSpeed (1.20);
    player.freezeAudibleSpeedIntoBase();
    REQUIRE (player.getSpeed() == Approx (1.20).margin (1.0e-9));
}

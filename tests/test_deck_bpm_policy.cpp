//==============================================================================
// D5 / M15: a politica de BPM do deck.
//
// PORQUE ESTE TESTE EXISTE
//
// A v0.7.7 removeu `DeckPlayer::detectBpm()` e `BpmDetector::detectAsync()`:
// eram dois caminhos de "detetar o BPM ao carregar uma faixa" que NINGUEM
// chamava. O plano de 2026-11-21 ja tinha decidido que o deck nao inicia
// analise — o BPM vem do banco (Task 9) ou da tag, e a analise pesada so
// corre quando o utilizador escolhe "Verificar / Verificar novamente" na
// playlist. Remover o codigo morto sozinho nao impede que alguem o reintroduza
// daqui a seis meses, com o comentario contraditorio que existia no codigo
// ("para que loadFileURL veja getBpm() > 0 e nao dispare detectBpm") como
// unica documentacao.
//
// Este teste fixa a decisao como comportamento observavel, em DOIS casos
// separados. Nada de SECTIONs: um `static ThreadPool` reintroduzido vaza de
// uma section para a outra e a falha que aparece primeiro e' a da fuga, nao
// a da assercao — foi medido durante a validacao deste teste (a primeira
// versao usava sections e so falhou na segunda, por esse motivo).
//
//   1. carregar uma faixa com BPM DESCONHECIDO nao produz BPM — nao ha
//      analise no caminho de carga;
//   2. carregar uma faixa COM BPM conhecido usa esse valor — a guarda nao
//      esta a passar porque o caminho de carga deixou de funcionar.
//
// M15: o `DeckComponent` so pode ser testado porque entrou no target de testes
// nesta versao. Antes ficava de fora com o argumento "depende de toda a arvore
// GUI" — falso: tudo o que ele precisa ja estava ligado ao target.
//==============================================================================

#include <catch2/catch_test_macros.hpp>
#include "DeckComponent.h"
#include "DeckPlayer.h"
#include "LayoutConfig.hpp"

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_events/juce_events.h>
#include <chrono>
#include <thread>

namespace
{
    // WAV deterministico no diretorio temporario: 3 s de clicks a 128 BPM.
    // Se a analise for reintroduzida no caminho de carga, o valor encontrado
    // e' detectavel — o detetor devolve ~127,99 BPM nestes clicks, medido.
    //
    // O ficheiro e' APAGADO antes de escrever (ver a nota de idempotencia em
    // test_analysis_pipeline.cpp: `juce::File::createOutputStream()` nao
    // trunca, abre no fim).
    juce::File syntheticAudioFile()
    {
        static juce::File cached;

        if (cached.existsAsFile() && cached.getSize() > 0)
            return cached;

        cached = juce::File::getSpecialLocation (juce::File::tempDirectory)
                     .getChildFile ("djdeck_deck_bpm_policy.wav");

        const double rate = 44100.0;
        const int n = static_cast<int> (rate * 3.0);

        juce::AudioBuffer<float> buffer (1, n);
        buffer.clear();

        const double samplesPerBeat = rate * 60.0 / 128.0;

        for (double pos = 0.0; pos < static_cast<double> (n); pos += samplesPerBeat)
        {
            const int start = static_cast<int> (pos);
            const int length = juce::jmin (2000, n - start);

            if (length <= 0)
                break;

            for (int i = 0; i < length; ++i)
            {
                // Envelope exponencial: um "onset" utilizavel pelo detetor.
                const float env = std::exp (-static_cast<float> (i) / 150.0f);
                buffer.setSample (0, start + i, 0.85f * env);
            }
        }

        juce::WavAudioFormat wav;
        juce::AudioFormatWriterOptions options;
        options = options.withSampleRate (rate).withNumChannels (1).withBitsPerSample (16);

        if (cached.existsAsFile())
            cached.deleteFile();

        std::unique_ptr<juce::OutputStream> stream { cached.createOutputStream().release() };
        auto writer = wav.createWriterFor (stream, options);

        if (writer != nullptr)
        {
            writer->writeFromAudioSampleBuffer (buffer, 0, n);
            writer.reset();
        }

        return cached;
    }

    //==========================================================================
    // Anda pela message thread durante `ms`, dando oportunidade a qualquer
    // trabalho assincrono (callAsync, ThreadPool) de correr e de publicar o
    // resultado.
    //
    // 2 s e' uma janela deliberadamente generosa: descodificar 3 s de WAV e
    // correr a autocorrelacao leva dezenas de milissegundos. Se um dia a
    // analise voltar a entrar no caminho de carga, ela cai dentro desta
    // janela — e a assercao falha com o valor errado a mostra, nao com um
    // timeout.
    void pumpMessageThread (int ms)
    {
        const auto deadline = juce::Time::currentTimeMillis() + ms;

        while (juce::Time::currentTimeMillis() < deadline)
        {
            juce::MessageManager::getInstance()->runDispatchLoopUntil (10);
            std::this_thread::sleep_for (std::chrono::milliseconds (2));
        }
    }

    // Instancia pronta a carregar: cada caso de teste cria a sua (nada de
    // partilhar pools ou caches entre casos — ver a nota das sections).
    struct DeckFixture
    {
        juce::AudioFormatManager formatManager;
        juce::AudioThumbnailCache cache;
        DeckPlayer player;
        DeckComponent deck;

        DeckFixture()
            : cache (2), player (formatManager),
              deck (1, false, false, &player, formatManager, cache)
        {
            formatManager.registerBasicFormats();
            deck.setSize (600, 700);
        }
    };
}

//==============================================================================
TEST_CASE ("D5: carregar faixa com BPM desconhecido nao dispara analise",
           "[deck][bpm][debt]")
{
    DeckFixture fixture;

    // Um deck novinho nao sabe o BPM de faixa nenhuma.
    REQUIRE (fixture.player.getBpm() == 0.0);

    // O caminho real de um drop externo de arquivo sem metadados: a playlist
    // ja meteu o ficheiro na biblioteca, mas nao analisou.
    fixture.deck.loadFile (juce::URL (syntheticAudioFile()), 0.0);

    pumpMessageThread (2000);

    // O BPM continua desconhecido — ninguem analisou o audio no load.
    REQUIRE (fixture.player.getBpm() == 0.0);
}

//==============================================================================
TEST_CASE ("D5: carregar faixa com BPM conhecido usa esse valor",
           "[deck][bpm][debt]")
{
    // Este caso separado existe para o anterior nao passar por acidente: se o
    // caminho de carga deixasse de funcionar, o BPM nunca seria aplicado e a
    // primeira assercao passaria sem nada ter corrido.
    DeckFixture fixture;

    fixture.deck.loadFile (juce::URL (syntheticAudioFile()), 128.0);

    pumpMessageThread (2000);

    // Copia exacta via setBpm() — e nao o resultado de uma analise (~127,99).
    REQUIRE (fixture.player.getBpm() == 128.0);
}
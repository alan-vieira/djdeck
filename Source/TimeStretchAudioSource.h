//==============================================================================
// Fonte JUCE que aplica time-stretching preservando o pitch (Key Lock).
//
// Contrato do Signalsmith Stretch 1.4.0 (lido no header oficial e verificado
// empiricamente em 2026-11-21):
//
//     playbackRate = inputSamples / outputSamples
//
// Para 1.16x (16% mais rapido, com o pitch intacto) consomem-se 116 samples de
// entrada para produzir 100 de saida. O pitch NAO se move com a velocidade.
//
// Duas consequencias que o codigo tem de respeitar:
//
//  1. O arredondamento de `inputSamples` tem de ACUMULAR o resto fraccionario
//     entre blocos. Sem isso a taxa media deriva com o tempo (com 512 de saida
//     e taxa 1.16, o ideal e' 593.92 samples de entrada: alterna 594/593).
//
//  2. A latencia DEPENDE da taxa. Medido a 44100 Hz com splitComputation=true:
//     inputLatency = 2646 (60 ms), outputLatency = 3969 (90 ms). No dominio
//     do ARQUIVO (onde a posicao do deck e' medida):
//
//         latencia(R) = inputLatency + R * outputLatency
//
//     porque `outputLatency` e' contado em samples de SAIDA e a conversao para
//     o ficheiro multiplica pela taxa.
//
// Sem alocacao no callback de audio: os buffers nascem em prepareToPlay().
//==============================================================================

#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_core/juce_core.h>

#include <atomic>
#include <memory>

class TimeStretchAudioSource : public juce::AudioSource
{
public:
    explicit TimeStretchAudioSource (juce::AudioSource& inputToUse);
    ~TimeStretchAudioSource() override;

    void prepareToPlay (int samplesPerBlockExpected, double sampleRate) override;
    void releaseResources() override;
    void getNextAudioBlock (const juce::AudioSourceChannelInfo& bufferToFill) override;

    // Razao de reproducao: 1.0 = normal; 1.16 = 16% mais rapido, pitch intacto.
    void setPlaybackRate (double rate);
    double getPlaybackRate() const noexcept { return targetRate.load(); }

    // A taxa que o motor esta' REALMENTE a correr agora.
    //
    // A taxa que o motor corre e' a que a RAMPA vai buscando (20 ms), e nao a
    // taxa ALVO: durante a rampa, e' a taxa real que determina a latencia do
    // motor — `latencia(R) = inputLatency + R * outputLatency`.
    //
    // E' esta a taxa que o DeckPlayer usa para saber o que se ouve AGORA.
    // Usar a taxa alvo saltava a posicao audivel 14,4 ms no instante em que
    // o pitch mudava — ver tests/test_deckplayer_pitch_grid.cpp.
    double getCurrentRate() const noexcept { return publishedCurrentRate.load(); }

    // Realinha o motor apos um seek do transporte. O reset e' pedido para o
    // proximo bloco (nao pode ser feito de dentro da thread de audio sem
    // sincronizacao com o estado do motor).
    //
    // O realinhamento e' um `outputSeek`: e' ele que alinha o motor com a
    // posicao actual da fonte E que infere a taxa de reproducao (o motor
    // deduce-a do comprimento da entrada). Sem ele, o primeiro bloco de
    // analise usa um intervalo de entrada absurdo e o motor nao recupera —
    // MEDIDO: o pitch saia a 23 Hz em vez de 440 Hz.
    void resetForSeek();

    // O PRE-ROLL que o motor consome no `outputSeek` (o mesmo valor que a
    // latencia: inputLatency + taxa * outputLatency).
    //
    // E' o que o transporte avanca quando o motor arranca — sem que o
    // conteudo avance. Por isso o pre-roll CANCELA a latencia: e' o que faz
    // a comutacao para key lock nao dar um tranco (ver
    // `DeckPlayer::setSpeedMode`).
    int getOutputSeekLengthSamples (double rate);

    // O pre-roll que o motor AINDA NAO consumiu. Entre o pedido de arranque
    // e o momento em que a thread de audio arranca o motor, a posicao
    // audivel NAO tem a latencia do motor: sem isto, o playhead recua
    // ~150 ms durante um frame e depois volta.
    void setPendingPreRollSamples (int samples) { pendingPreRollSamples.store (samples); }
    int getPendingPreRollSamples() const { return pendingPreRollSamples.load(); }

    // Latencia do motor, em samples do dispositivo.
    int getInputLatencySamples() const;
    int getOutputLatencySamples() const;

    // Atraso total entre a entrada e a saida audivel, NO DOMINIO DO ARQUIVO
    // (em samples de entrada) para a taxa de reproducao `rate`.
    //
    // MEDIDO: latencia = inputLatency + rate * outputLatency
    //   (44100 Hz, split=true:  R=1.00 -> 6615 | R=1.16 -> 7250
    //                            R=0.86 -> 6059 | R=1.50 -> 8600)
    // A dependencia da taxa e' real: `inputLatency + outputLatency` (6615) so
    // vale a R = 1.0.
    int getLatencyInFileSamples (double rate) const;

private:
    class Impl;
    std::unique_ptr<Impl> impl;

    std::atomic<double> targetRate { 1.0 };
    std::atomic<bool> resetRequested { false };
    std::atomic<int> pendingPreRollSamples { 0 };

    // A taxa que o motor esta' a correr AGORA (a que a rampa vai buscando).
    // Publicada pela thread de audio para a thread de GUI: e' a taxa que
    // determina a latencia do motor neste instante.
    std::atomic<double> publishedCurrentRate { 1.0 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TimeStretchAudioSource)
};
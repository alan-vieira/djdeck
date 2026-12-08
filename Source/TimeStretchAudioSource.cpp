//==============================================================================
// Implementacao do wrapper de time-stretch (Key Lock).
//
// Ver `TimeStretchAudioSource.h` para o contrato e para as armadilhas
// (resto fraccionario, latencia dependente da taxa, sem alocacao no callback).
//==============================================================================

#include "TimeStretchAudioSource.h"

//==============================================================================
// AVISOS DO TERCEIRO (nao nossos): o Signalsmith Stretch e o Linear sao
// header-only, por isso o codigo deles e compilado DENTRO desta unidade, com
// os nossos flags de aviso. O projeto exige zero avisos, e a correccao nao
// pode ser editar o FetchContent. A supressao e' LOCAL a este .cpp — o unico
// sitio onde o terceiro e instanciado.
//
// Codigos suprimidos (todos vindos dos headers, medido no Release):
//   C4244 / C4305 — double->float nas constantes do STFT;
//   C4456 / C4458 — shadowing e declaracao de locals no template;
//   C4127         — condicao dependente de parametro de template.
//==============================================================================

#if defined(_MSC_VER)
    #pragma warning(push)
    #pragma warning(disable: 4244 4305 4456 4458 4127)
#endif

#include "signalsmith-stretch/signalsmith-stretch.h"

#if defined(_MSC_VER)
    #pragma warning(pop)
#endif

#include <algorithm>
#include <cmath>
#include <cstring>

//==============================================================================
class TimeStretchAudioSource::Impl
{
public:
    signalsmith::stretch::SignalsmithStretch<float> stretcher;

    // A fonte a montante (o transporte). Guardada como ponteiro: e' propriedade
    // de quem criou o deck, e vive mais que este wrapper.
    juce::AudioSource* input = nullptr;

    // Buffers pre-alocados: nada e' alocado depois de prepareToPlay().
    juce::AudioBuffer<float> outputBuffer;   // o que o motor produz
    juce::AudioBuffer<float> fifo;           // entrada vinda da fonte a montante

    std::vector<float*> outputPtrs;
    std::vector<float*> inputPtrs;   // pre-alocado: nada e' alocado no callback

    int numChannels = 2;
    int blockSize = 512;
    double sampleRate = 44100.0;

    // FIFO LINEAR: a regiao por ler [readPos, writePos) e' sempre contigua,
    // que e' o que o motor exige (recebe UM ponteiro por canal e le
    // `inputSamples` samples a partir dele). Quando o topo e' alcancado, a
    // regiao nao lida e' movida para o inicio (memmove — sem alocacao).
    int fifoReadPos = 0;
    int fifoWritePos = 0;
    int fifoCount = 0;

    // Resto fraccionario acumulado: sem isto a taxa media deriva com o tempo.
    double fractionalRemainder = 0.0;

    // Taxa suavizada (rampa de bloco) — evita degraus na velocidade.
    double currentRate = 1.0;

    // O motor precisa de um `outputSeek` inicial: e' ele que o alinha com o
    // inicio do audio e que infere a taxa de reproducao. Sem ele, o primeiro
    // bloco de analise usa um intervalo de entrada absurdo e o motor nao
    // recupera — MEDIDO: o pitch saia a 23 Hz em vez de 440 Hz.
    bool needsOutputSeek = true;

    //==============================================================================
    void prepare (int samplesPerBlockExpected, double sampleRateToUse)
    {
        numChannels = 2;
        blockSize = juce::jmax (1, samplesPerBlockExpected);
        sampleRate = sampleRateToUse > 0.0 ? sampleRateToUse : 44100.0;

        // 2 canais = master estereo. splitComputation=true espalha o custo da
        // FFT ao longo do bloco (sem picos de CPU) e adiciona 1 intervalo de
        // latencia de saida — o valor entra na formula de latencia.
        stretcher.presetDefault (numChannels, (float) sampleRate, true);
        stretcher.reset();

        outputBuffer.setSize (numChannels, blockSize, false, true);

        // A FIFO tem de aguentar o PIOR pedido: o pre-roll do `outputSeek`
        // (inputLatency + taxa * outputLatency — medido: 7250 samples a
        // 1.16x, 10584 a 2.0x), que e' puxado de uma vez. Com uma FIFO
        // pequena, o preenchimento nunca progredia (laço infinito) — foi
        // exactamente o que travou a suite na primeira versao.
        const auto worstSeek = (int) stretcher.outputSeekLength (2.0f);
        const auto fifoCapacity = juce::jmax (blockSize * 4 + 256,
                                              worstSeek + blockSize * 2);
        fifo.setSize (numChannels, fifoCapacity, false, true);

        outputPtrs.assign ((size_t) numChannels, nullptr);
        inputPtrs.assign ((size_t) numChannels, nullptr);

        fifoReadPos = 0;
        fifoWritePos = 0;
        fifoCount = 0;
        fractionalRemainder = 0.0;
        currentRate = 1.0;

        // O motor arranca sem alinhamento: o primeiro bloco faz o outputSeek.
        needsOutputSeek = true;
    }

    //==============================================================================
    void clearFifo()
    {
        fifoReadPos = 0;
        fifoWritePos = 0;
        fifoCount = 0;
        fractionalRemainder = 0.0;
    }

    //==============================================================================
    int fifoAvailable() const { return fifoCount; }

    //==============================================================================
    // Puxa `numSamples` da fonte a montante para a FIFO, em CHUNKS FIXOS.
    //
    // O chunk e' sempre do tamanho do bloco nominal — nunca "o que falta". Se
    // o pedido excedesse o bloco preparado do transporte, o
    // `ResamplingAudioSource` interno do `AudioTransportSource` realocaria
    // DENTRO do callback de audio (juce_ResamplingAudioSource.cpp:111-118),
    // o que produz um clique.
    //
    // A FIFO e' LINEAR (nao circular): a regiao por ler [readPos, writePos) e'
    // sempre CONTIGUA, que e' o que o motor exige — `process()` recebe UM
    // ponteiro por canal e le `inputSamples` samples a partir dele. Uma FIFO
    // circular daria ao motor um bloco que salta do fim para o inicio, e o
    // phase-vocoder receberia uma descontinuidade (medido: o pitch saia a
    // 120 Hz em vez de 440 Hz).
    //
    // Quando o topo da FIFO e' alcancado, a regiao nao lida e' movida para o
    // inicio (memmove — sem alocacao no caminho de audio). A regiao nao lida
    // e' pequena (um chunk), porque se consome quase tanto quanto se puxa.
    void pullFromSource (juce::AudioSource& upstream, int numSamples)
    {
        const auto capacity = fifo.getNumSamples();

        while (fifoCount < numSamples)
        {
            if (fifoWritePos >= capacity)
            {
                const auto toMove = (size_t) fifoCount;

                for (int ch = 0; ch < fifo.getNumChannels(); ++ch)
                    std::memmove (fifo.getWritePointer (ch),
                                  fifo.getReadPointer (ch) + fifoReadPos,
                                  sizeof (float) * toMove);

                fifoReadPos = 0;
                fifoWritePos = fifoCount;
            }

            const auto chunk = juce::jmin (blockSize, numSamples - fifoCount);
            const auto toRead = juce::jmin (chunk, capacity - fifoWritePos);

            if (toRead <= 0)
            {
                // Sem espaco livre (FIFO cheia e nada consumido): nao ha nada
                // a fazer — spin aqui seria um laço infinito. A FIFO e'
                // dimensionada para o pior pedido, por isso isto nao deve
                // acontecer; se acontecer, o motor recebe o que ha.
                jassertfalse;
                break;
            }

            juce::AudioSourceChannelInfo info (&fifo, fifoWritePos, toRead);
            upstream.getNextAudioBlock (info);

            fifoWritePos += toRead;
            fifoCount += toRead;
        }
    }

    //==============================================================================
    // Enche `outputBuffer` com `outputSamples` samples a partir da entrada.
    void process (juce::AudioSource& upstream, int outputSamples)
    {
        if (outputSamples <= 0)
            return;

        // Rampa da taxa: 20 ms de rampa para nao haver degraus na velocidade.
        const auto rampSamples = std::max (1.0, sampleRate * 0.02);
        const auto maxStep = (double) blockSize / rampSamples;

        const auto target = currentTargetRate;
        if (std::abs (target - currentRate) > 1.0e-9)
        {
            const auto step = juce::jmin (maxStep, std::abs (target - currentRate));
            currentRate += (target > currentRate ? step : -step);
        }

        // Quantos samples de entrada sao precisos para `outputSamples` de saida.
        // A velocidade e' entrada/saida, por isso MULTIPLICA-se pela taxa.
        const auto exactInput = (double) outputSamples * currentRate + fractionalRemainder;
        const auto inputSamples = (int) std::floor (exactInput);
        fractionalRemainder = exactInput - (double) inputSamples;

        pullFromSource (upstream, inputSamples);

        // Vetores de ponteiros para o motor: entrada (da FIFO) e saida.
        // Sao pre-alocados em prepare() — o callback de audio nao aloca.
        for (int ch = 0; ch < numChannels; ++ch)
        {
            // `getWritePointer` (e' a mesma memoria que a de leitura): o motor
            // exige ponteiros nao-const e a FIFO e' nossa.
            inputPtrs[(size_t) ch] = fifo.getWritePointer (ch) + fifoReadPos;
            outputPtrs[(size_t) ch] = outputBuffer.getWritePointer (ch);
        }

        stretcher.process (inputPtrs, inputSamples, outputPtrs, outputSamples);

        // Consome da FIFO o que foi lido. Nao ha wrap: a regiao lida era
        // contigua (ver pullFromSource).
        fifoReadPos += inputSamples;
        fifoCount -= inputSamples;

        if (fifoCount <= 0)
        {
            fifoCount = 0;
            fifoReadPos = 0;
            fifoWritePos = 0;
        }
    }

    //==============================================================================
    // Alinha o motor com o inicio do audio (ou com a posicao actual apos um
    // seek) e infere a taxa de reproducao.
    //
    // O `outputSeekLength(rate)` = inputLatency + rate * outputLatency e'
    // exactamente o comprimento de entrada que produz a taxa desejada — o
    // motor infere-a do comprimento (surplusInput / outputLatency).
    void performOutputSeek (juce::AudioSource& upstream, double rate)
    {
        const auto seekLength = stretcher.outputSeekLength ((float) rate);

        if (seekLength <= 0)
            return;

        pullFromSource (upstream, seekLength);

        for (int ch = 0; ch < numChannels; ++ch)
            inputPtrs[(size_t) ch] = fifo.getWritePointer (ch) + fifoReadPos;

        stretcher.outputSeek (inputPtrs, seekLength);

        // O seek consome o pre-roll da FIFO.
        fifoReadPos += seekLength;
        fifoCount -= seekLength;

        if (fifoCount <= 0)
        {
            fifoCount = 0;
            fifoReadPos = 0;
            fifoWritePos = 0;
        }
    }

    //==============================================================================
    double currentTargetRate = 1.0;
};

//==============================================================================
TimeStretchAudioSource::TimeStretchAudioSource (juce::AudioSource& inputToUse)
    : impl (std::make_unique<Impl>())
{
    // A fonte e' propriedade de quem a criou (o transporte do deck) e vive
    // mais que este wrapper.
    impl->input = &inputToUse;
}

TimeStretchAudioSource::~TimeStretchAudioSource() = default;

//==============================================================================
void TimeStretchAudioSource::prepareToPlay (int samplesPerBlockExpected, double sampleRate)
{
    impl->prepare (samplesPerBlockExpected, sampleRate);
}

void TimeStretchAudioSource::releaseResources()
{
    impl->clearFifo();
}

//==============================================================================
void TimeStretchAudioSource::getNextAudioBlock (const juce::AudioSourceChannelInfo& bufferToFill)
{
    if (bufferToFill.buffer == nullptr || bufferToFill.numSamples <= 0)
        return;

    impl->currentTargetRate = juce::jlimit (0.01, 2.0, targetRate.load());

    // Um seek (do utilizador ou do inicio) realinha o motor. O `outputSeek`
    // e' o que o alinha com a posicao actual da fonte E o que infere a taxa.
    if (resetRequested.exchange (false) || impl->needsOutputSeek)
    {
        impl->needsOutputSeek = false;
        impl->clearFifo();

        // A taxa suavizada salta para o alvo: a rampa de uma velocidade
        // anterior nao faz sentido depois de um seek.
        impl->currentRate = impl->currentTargetRate;
        publishedCurrentRate.store (impl->currentRate);

        if (impl->input != nullptr)
            impl->performOutputSeek (*impl->input, impl->currentRate);

        // O pre-roll foi consumido: a latencia do motor entra em vigor.
        pendingPreRollSamples.store (0);
    }

    // O host pode pedir mais samples do que o bloco preparado (nunca devia
    // acontecer, mas escrever alem do buffer e' corrupcao de memoria). O
    // motor produz no maximo `blockSize` samples.
    const auto numSamples = juce::jmin (bufferToFill.numSamples, impl->blockSize);

    if (numSamples <= 0)
        return;

    if (impl->input != nullptr)
        impl->process (*impl->input, numSamples);

    // A taxa que o motor esta' a correr AGORA. E' a que determina a latencia
    // do motor neste instante — a que se desconta para saber o que se ouve.
    publishedCurrentRate.store (impl->currentRate);

    // Copia a saida para o destino. O motor trabalha com 2 canais (master
    // estereo); se o destino for mono, copia so' o canal esquerdo.
    const auto destChannels = bufferToFill.buffer->getNumChannels();

    for (int ch = 0; ch < juce::jmin (destChannels, impl->numChannels); ++ch)
        bufferToFill.buffer->copyFrom (ch, bufferToFill.startSample,
                                       impl->outputBuffer, ch, 0, numSamples);
}

//==============================================================================
void TimeStretchAudioSource::setPlaybackRate (double rate)
{
    targetRate.store (juce::jlimit (0.01, 2.0, rate));
}

void TimeStretchAudioSource::resetForSeek()
{
    resetRequested.store (true);
}

//==============================================================================
int TimeStretchAudioSource::getOutputSeekLengthSamples (double rate)
{
    // O MESMO pre-roll que `performOutputSeek` consome da fonte.
    return impl->stretcher.outputSeekLength ((float) juce::jlimit (0.01, 2.0, rate));
}

//==============================================================================
int TimeStretchAudioSource::getInputLatencySamples() const
{
    return impl->stretcher.inputLatency();
}

int TimeStretchAudioSource::getOutputLatencySamples() const
{
    return impl->stretcher.outputLatency();
}

int TimeStretchAudioSource::getLatencyInFileSamples (double rate) const
{
    // MEDIDO: latencia = inputLatency + rate * outputLatency.
    // O `outputLatency` e' contado em samples de SAIDA; para converter para o
    // dominio do ARQUIVO multiplica-se pela taxa.
    const auto clampedRate = juce::jlimit (0.01, 2.0, rate);
    return getInputLatencySamples()
         + (int) std::lround (clampedRate * (double) getOutputLatencySamples());
}
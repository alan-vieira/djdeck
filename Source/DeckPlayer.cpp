#include "DeckPlayer.h"

#include <juce_events/juce_events.h>
#include "BpmDetector.h"

//==============================================================================
DeckPlayer::DeckPlayer(juce::AudioFormatManager& formatManagerToUse)
    : formatManager(formatManagerToUse),
      resampleSource(&transportSource, false, 2)
{
}

DeckPlayer::~DeckPlayer()
{
    releaseResources();
}

//==============================================================================
void DeckPlayer::prepareToPlay(int samplesPerBlockExpected, double sampleRate)
{
    currentSampleRate = sampleRate;

    // Task 9b: o block size e a ancora do lead do transporte (o buffer do
    // resampler interno do AudioTransportSource e dimensionado por ele).
    blockSize = samplesPerBlockExpected > 0 ? samplesPerBlockExpected : 512;

    transportSource.prepareToPlay(samplesPerBlockExpected, sampleRate);
    resampleSource.prepareToPlay(samplesPerBlockExpected, sampleRate);

    // Prepara os filtros na taxa do dispositivo.
    filterCoefficientsValid = false;
    updateFilterCoefficientsIfNeeded();

    applyGain();
}

void DeckPlayer::getNextAudioBlock(const juce::AudioSourceChannelInfo& bufferToFill)
{
    // Os coeficientes dos filtros so podem ser trocados quando o audio nao
    // esta passando por eles. Fazemo-lo aqui, na fronteira do bloco, ANTES
    // de processar: trocar no meio do bloco produz um clique audivel.
    updateFilterCoefficientsIfNeeded();

    // M13: o ganho e aplicado aqui, na thread de audio. A thread de GUI
    // publica o valor pedido num atomico; o transporte e lido aqui, sem
    // corrida com a GUI.
    transportSource.setGain (pendingGain.get());

    resampleSource.getNextAudioBlock(bufferToFill);

    if (bufferToFill.buffer == nullptr || bufferToFill.numSamples <= 0)
        return;

    auto& buffer = *bufferToFill.buffer;
    const auto numSamples = bufferToFill.numSamples;
    const auto startSample = bufferToFill.startSample;

    // A2: cada canal usa o SEU proprio conjunto de filtros. O mixer e estereo;
    // canais extras (se algum dia houver) tomam emprestada a ultima instancia,
    // mas com o estado zerado para nao herdar o historico do canal direito.
    for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
    {
        auto& eq = eqFilters[juce::jmin(ch, maxEqChannels - 1)];
        if (ch >= maxEqChannels)
            eq.reset();

        auto* samples = buffer.getWritePointer(ch, startSample);

        eq.low.processSamples(samples, numSamples);
        eq.mid.processSamples(samples, numSamples);
        eq.high.processSamples(samples, numSamples);

        // O filtro e bipolar: em valores negativos roda passa-alta, em
        // positivos passa-baixa. Perto do zero os dois ficam em bypass.
        if (appliedFilterAmount > 0.001f)
            eq.lowPass.processSamples(samples, numSamples);
        else if (appliedFilterAmount < -0.001f)
            eq.highPass.processSamples(samples, numSamples);
    }

    // Task 9b: removido o log de diagnostico POR BLOCO que vivia aqui.
    // Ele rodava na thread de audio (~86 linhas/s a 44100 Hz com bloco de
    // 512) e era instrumentacao de bissecao, nao log de producao.

    // Nivel de PICO do bloco, por canal, publicado ja em dB.
    //
    // D1: isto e' PICO, nao RMS. `AudioBuffer::getMagnitude()` devolve o valor
    // absoluto MAXIMO do trecho (findMinMax), nao a raiz da media
    // quadratica — o comentario anterior dizia "RMS" e a documentacao do
    // layout repetia o erro. O medidor e' de pico por decisao: e' o que o DJ
    // precisa ver (o pico que clipa) e e' o que o LED de clip assume
    // (`incoming > -0.1f`).
    //
    // A conversao para dB e feita AQUI, na thread de audio, porque o
    // `juce::Atomic<float>` e' lido pela thread de GUI a 30 Hz.
    for (int ch = 0; ch < juce::jmin (2, buffer.getNumChannels()); ++ch)
    {
        const auto peak = buffer.getMagnitude (ch, startSample, numSamples);
        levelDb[ch].set (juce::Decibels::gainToDecibels (peak));
    }
}

void DeckPlayer::releaseResources()
{
    transportSource.releaseResources();
    resampleSource.releaseResources();
}

//==============================================================================
void DeckPlayer::updateFilterCoefficientsIfNeeded()
{
    // Le os valores pedidos pela thread de GUI.
    const auto lowDb  = pendingEqLowDb.get();
    const auto midDb  = pendingEqMidDb.get();
    const auto highDb = pendingEqHighDb.get();
    const auto filter = pendingFilterAmount.get();

    const auto unchanged = filterCoefficientsValid
                           && lowDb  == appliedEqLowDb
                           && midDb  == appliedEqMidDb
                           && highDb == appliedEqHighDb
                           && filter == appliedFilterAmount;

    if (unchanged)
        return;

    const auto rate = currentSampleRate;

    // A2: os mesmos coeficientes em TODAS as instancias de canal. As factories
    // de shelf e peak recebem o ganho como FATOR LINEAR, nao em dB.
    for (int ch = 0; ch < maxEqChannels; ++ch)
    {
        auto& eq = eqFilters[ch];

        eq.low.setCoefficients(juce::IIRCoefficients::makeLowShelf(
            rate, 250.0, 0.7f, juce::Decibels::decibelsToGain(lowDb)));

        eq.mid.setCoefficients(juce::IIRCoefficients::makePeakFilter(
            rate, 1000.0, 1.0f, juce::Decibels::decibelsToGain(midDb)));

        eq.high.setCoefficients(juce::IIRCoefficients::makeHighShelf(
            rate, 4000.0, 0.7f, juce::Decibels::decibelsToGain(highDb)));
    }

    // Filtro bipolar: passa-baixa quando o knob sobe, passa-alta quando desce.
    const bool useLowPass  = filter >  0.001f;
    const bool useHighPass = filter < -0.001f;

    for (int ch = 0; ch < maxEqChannels; ++ch)
    {
        auto& eq = eqFilters[ch];

        // Ao trocar de modo (ou entrar em bypass), zera o estado do filtro que
        // ficou inativo para nao soltar um pulo quando ele voltar a atuar.
        if (! useLowPass)
            eq.lowPass.reset();
        if (! useHighPass)
            eq.highPass.reset();

        if (useLowPass)
        {
            const auto cutoff = juce::jlimit(20.0f, 20000.0f,
                                juce::jmap(filter, 0.0f, 1.0f, 20000.0f, 20.0f));

            eq.lowPass.setCoefficients(juce::IIRCoefficients::makeLowPass(rate, cutoff, 0.7f));
        }
        else if (useHighPass)
        {
            const auto cutoff = juce::jlimit(20.0f, 20000.0f,
                                juce::jmap(filter, -1.0f, 0.0f, 20.0f, 20000.0f));

            eq.highPass.setCoefficients(juce::IIRCoefficients::makeHighPass(rate, cutoff, 0.7f));
        }
    }

    appliedEqLowDb  = lowDb;
    appliedEqMidDb  = midDb;
    appliedEqHighDb = highDb;
    appliedFilterAmount = filter;
    filterCoefficientsValid = true;
}

//==============================================================================
void DeckPlayer::applyGain()
{
    // Ganho linear total = trim x fader x crossfader.
    const auto linear = juce::Decibels::decibelsToGain(trimDb)
                      * juce::jlimit(0.0f, 1.0f, static_cast<float>(channelGain))
                      * juce::jlimit(0.0f, 1.0f, static_cast<float>(crossfadeGain));

    // Task 9b: removido o log de diagnostico por chamada. `applyGain()` e
    // chamado a cada movimento de fader/trim — em uso interativo isso e
    // centenas de linhas por segundo no log, e nao ajuda nada.
    //
    // M13: publica o ganho; a thread de audio aplica-o no inicio do bloco.
    // Escrever o float do transporte a partir da GUI era uma corrida de
    // dados — o JUCE le `gain` sem lock na thread de audio.
    pendingGain.set (static_cast<float> (linear));
}

//==============================================================================
void DeckPlayer::loadURL(juce::URL audioURL)
{
    juce::File file = audioURL.getLocalFile();
    if (!file.existsAsFile())
    {
        juce::Logger::writeToLog ("DeckPlayer::loadURL arquivo nao existe: " + audioURL.toString (false));
        return;
    }

    juce::Logger::writeToLog ("DeckPlayer::loadURL carregando: " + file.getFullPathName());

    // Parar o transporte antes de trocar a fonte para evitar race condition
    // com a thread de audio (getNextAudioBlock) e cliques audiveis.
    const bool wasPlaying = transportSource.isPlaying();
    if (wasPlaying)
        transportSource.stop();

    // createReaderFor() retorna um ponteiro cru: temos que devolvê-lo ao
    // AudioFormatReaderSource (que o deleta quando destruído).
    std::unique_ptr<juce::AudioFormatReader> reader (formatManager.createReaderFor(file));
    if (reader == nullptr)
    {
        juce::Logger::writeToLog ("DeckPlayer::loadURL createReaderFor retornou null");
        return;
    }

    // Task 9b: a taxa do ARQUIVO e necessaria para converter a latencia do
    // motor (quando o Key Lock entrar) em segundos de ARQUIVO. A taxa do
    // dispositivo nao serve: erraria ~6,7% num arquivo de 48 kHz com
    // dispositivo de 44,1 kHz.
    //
    // A local chama-se `fileSampleRate` (e nao `sourceSampleRate`) para nao
    // SOMBREAR o member `sourceSampleRate` — o aviso C4458 sinalizava
    // exatamente esse risco: uma escrita futura `sourceSampleRate = x` sem
    // `this->` gravaria a local e deixaria o member em 0.0, que e o valor
    // que quebraria a conversao de latencia do Key Lock.
    const double fileSampleRate = reader->sampleRate;
    this->sourceSampleRate = fileSampleRate;

    auto newSource = std::make_unique<juce::AudioFormatReaderSource>(reader.release(), true);

    transportSource.setSource(newSource.get(), 0, nullptr, fileSampleRate);
    readerSource = std::move(newSource);

    // Retomar a reproducao se estava tocando antes da troca.
    if (wasPlaying)
        transportSource.start();

    juce::Logger::writeToLog ("DeckPlayer::loadURL carregado com sucesso, sampleRate=" + juce::String (fileSampleRate));
}

void DeckPlayer::start()      { transportSource.start(); }
void DeckPlayer::stop()       { transportSource.stop(); }
bool  DeckPlayer::isPlaying() const { return transportSource.isPlaying(); }

void DeckPlayer::setGain(double gain)
{
    channelGain = juce::jlimit(0.0, 1.0, gain);
    applyGain();
}

double DeckPlayer::getGain() const { return channelGain; }

void DeckPlayer::setChannelGain(double gain)
{
    channelGain = juce::jlimit(0.0, 1.0, gain);
    applyGain();
}

void DeckPlayer::setCue(bool on)
{
    cueActive = on;
}

//==============================================================================
void DeckPlayer::setTrimDb(double db)
{
    trimDb = juce::jlimit(-12.0, 12.0, db);
    applyGain();
}

//==============================================================================
void DeckPlayer::setEqLowDb(double db)
{
    eqLowDb = juce::jlimit(-12.0, 12.0, db);
    pendingEqLowDb.set(static_cast<float>(eqLowDb));
}

void DeckPlayer::setEqMidDb(double db)
{
    eqMidDb = juce::jlimit(-12.0, 12.0, db);
    pendingEqMidDb.set(static_cast<float>(eqMidDb));
}

void DeckPlayer::setEqHighDb(double db)
{
    eqHighDb = juce::jlimit(-12.0, 12.0, db);
    pendingEqHighDb.set(static_cast<float>(eqHighDb));
}

//==============================================================================
void DeckPlayer::setFilterAmount(double amount)
{
    filterAmount = juce::jlimit(-1.0, 1.0, amount);
    pendingFilterAmount.set(static_cast<float>(filterAmount));
}

//==============================================================================
void DeckPlayer::setCrossfadeGain(double gain)
{
    crossfadeGain = juce::jlimit(0.0, 1.0, gain);
    applyGain();
}

void DeckPlayer::setSpeed(double ratio)
{
    // Faixa padrão da indústria para pitch de DJ: ±100% (0.01× a 2.0×).
    // 0.01 evita ratio zero no ResamplingAudioSource.
    resampleSource.setResamplingRatio(juce::jlimit(0.01, 2.0, ratio));
}
double DeckPlayer::getSpeed() const { return resampleSource.getResamplingRatio(); }

void DeckPlayer::setPosition(double posInSeconds)
{
    transportSource.setPosition(posInSeconds);
}

void DeckPlayer::setPositionRelative(double pos)
{
    pos = juce::jlimit(0.0, 1.0, pos);
    double posInSeconds = transportSource.getLengthInSeconds() * pos;
    setPosition(posInSeconds);
}

double DeckPlayer::getPositionRelative() const
{
    auto length = transportSource.getLengthInSeconds();
    if (length == 0) return 0.0;
    return transportSource.getCurrentPosition() / length;
}

double DeckPlayer::getPositionInSeconds() const
{
    return transportSource.getCurrentPosition();
}

//==============================================================================
// Task 9b: posicao AUDIVEL.
//
// O read head do transporte adianta em relacao ao audio audivel. Todo
// indicador que representa "o que se ouve AGORA" (waveform, VU, jog,
// header) tem de usar ESTA posicao, e nao a do transporte.
//
// MECANICA do lead (verificada no vendor tree do JUCE 9.0.5):
//
//   AudioTransportSource::getCurrentPosition() devolve o READ HEAD do
//   `positionableSource` (o AudioFormatReaderSource), em segundos de
//   ARQUIVO. Esse read head ja consumiu do arquivo tudo o que esta nos
//   buffers dos resamplers a frente do audio que ainda nao saiu.
//
//   O transporte cria um ResamplingAudioSource INTERNO (quando
//   sourceSampleRateToCorrectFor > 0) cujo buffer e dimensionado em
//   prepareToPlay() como:
//
//       scaledBlockSize + 32,  scaledBlockSize = roundToInt(samplesPerBlockExpected * ratio)
//
//   Acima do transporte, o djdeck tem OUTRO ResamplingAudioSource (o de
//   PITCH, `resampleSource`), que consome `ratio` amostras de entrada por
//   amostra de saida.
//
// A MECANICA do lead (verificada no vendor tree do JUCE 9.0.5 e confirmada
// por medicao — ver tests/test_deck_sync.cpp):
//
//   `juce::ResamplingAudioSource::getNextAudioBlock()` calcula
//
//       sampsNeeded = roundToInt (info.numSamples * localRatio) + 3
//
//   e so repoe o buffer ate esse ponto. A folga de "+3" e um numero
//   ABSOLUTO de amostras, nao proporcional ao block size: e a distancia
//   entre o audio ja emitido e o audio que o resampler ainda segura a
//   frente.
//
// A cadeia do djdeck tem DOIS estagios de resampling, cada um com a sua
// propria folga de 3 amostras:
//
//   1) o resampler INTERNO do `AudioTransportSource` (criado porque
//      `setSource()` recebeu `sourceSampleRateToCorrectFor = fileRate`),
//      que converte a taxa do ARQUIVO para a taxa do DISPOSITIVO. A folga
//      dele e de 3 amostras de ARQUIVO.
//
//   2) o resampler de PITCH (`resampleSource`, ratio = velocidade), acima
//      do transporte. A folga dele e de 3 amostras de DISPOSITIVO.
//
// Logo o lead total, em segundos de ARQUIVO, e:
//
//   lead = 3 / taxaDoDispositivo + 3 / taxaDoArquivo
//
// CONSEQUENCIA IMPORTANTE: o lead NAO depende da velocidade nem do block
// size. A velocidade muda o RATIO do resampler de pitch (quantas amostras
// ele consome por amostra de saida), mas nao a folga de "+3"; e o block
// size dimensiona a CAPACIDADE do buffer, nao o LOOKAHEAD.
//
// O MODELO ANTERIOR (`blockSize * (1 + taxa) / taxaDoDispositivo`, e antes
// disso a constante interpolada de 11,178 ms) estava errado por ORDENS DE
// GRANDEZA: a medicao da cadeia real dá ~0,136 ms, nao ~23 ms. A razao e
// que ele confundia a CAPACIDADE do buffer do resampler com o LOOKAHEAD
// efetivo.
//
// NOTA: o lead medido aqui e do MOTOR (ate a saida do `getNextAudioBlock`).
// A latencia do DISPOSITIVO de audio (o buffer da placa de som, que o JUCE
// nao expoe nesta versao) e um termo SEPARADO e NAO esta incluido.
double DeckPlayer::getTransportLeadSeconds() const
{
    if (currentSampleRate <= 0.0 || sourceSampleRate <= 0.0)
        return 0.0;

    // Folga do resampler de PITCH: 3 amostras de DISPOSITIVO.
    const auto deviceSeconds = 3.0 / currentSampleRate;

    // Folga do resampler interno do transporte: 3 amostras de ARQUIVO.
    const auto fileSeconds = 3.0 / sourceSampleRate;

    return deviceSeconds + fileSeconds;
}

//==============================================================================
// Task 9b: latencia total do deck, em SEGUNDOS DE ARQUIVO.
//
// Sem o Key Lock nao ha motor de tempo: a latencia dele e ZERO e so conta
// o lead do transporte. Quando o motor de tempo entrar, esta chamada passa
// a somar a latencia dele (convertida para segundos de ARQUIVO, usando a
// taxa do arquivo e nao a do dispositivo).
double DeckPlayer::getEngineLatencySeconds() const
{
    return getTransportLeadSeconds();
}

//==============================================================================
// Task 9b: a posicao que se ouve AGORA.
//
// Clampada em zero: antes do inicio do arquivo nao ha audio audivel, e um
// valor negativo faria a agulha recuar para fora da faixa.
double DeckPlayer::getAudiblePositionInSeconds() const
{
    const auto transportPos = transportSource.getCurrentPosition();
    const auto latency = getEngineLatencySeconds();   // em segundos de arquivo

    return juce::jmax (0.0, transportPos - latency);
}

//==============================================================================
// Task 9b: seek para uma posicao AUDIVEL.
//
// setPosition() posiciona o READ HEAD. Como o audio audivel fica ATRAS do
// read head, saltar com setPosition(alvo) faria o deck tocar um pouco
// ANTES do ponto pedido. Aqui a latencia e compensada: o read head e
// colocado `alvo + lead` para que o audio que sai seja o do alvo.
void DeckPlayer::setAudiblePosition (double secondsInFile)
{
    const auto latency = getEngineLatencySeconds();
    transportSource.setPosition (secondsInFile + latency);
}

//==============================================================================
// Task 9b: a mesma posicao audivel em proporcao do comprimento.
double DeckPlayer::getAudiblePositionRelative() const
{
    const auto length = getLengthInSeconds();

    if (length <= 0.0)
        return 0.0;

    return juce::jlimit (0.0, 1.0, getAudiblePositionInSeconds() / length);
}

//==============================================================================
// Task 9b: taxa de amostragem do ARQUIVO (nao a do dispositivo).
double DeckPlayer::getSourceSampleRate() const
{
    return sourceSampleRate;
}

double DeckPlayer::getLengthInSeconds() const
{
    return transportSource.getLengthInSeconds();
}

//==============================================================================
float DeckPlayer::getLevelDb(int channel) const
{
    if (channel < 0 || channel > 1)
        return -100.0f;

    return levelDb[channel].get();
}

//==============================================================================
juce::Atomic<float>& DeckPlayer::getLevelSource (int channel)
{
    // O canal e fixado em 0: cada DeckPlayer tem o seu proprio par de atomics.
    return levelDb[juce::jlimit (0, 1, channel)];
}

void DeckPlayer::setBpmDetectedHandler (std::function<void (double)> handler)
{
    onBpmDetected = std::move (handler);
}

//==============================================================================
// Job de deteccao de BPM do deck. Roda no ThreadPool do proprio DeckPlayer e
// entrega o resultado na message thread.
//
// O job guarda uma REFERENCIA ao AudioFormatManager. O manager e propriedade
// do MainComponent, que vive mais que os decks, entao a referencia permanece
// valida durante toda a deteccao.
namespace
{
    class DeckBpmDetectionJob : public juce::ThreadPoolJob
    {
    public:
        DeckBpmDetectionJob (juce::File fileToScan,
                             juce::AudioFormatManager& formatManagerToUse,
                             std::function<void (double)> resultCallback)
            : juce::ThreadPoolJob ("Deck BPM Detection"),
              file (std::move (fileToScan)),
              formatManager (formatManagerToUse),
              callback (std::move (resultCallback))
        {
        }

        // No JUCE 9 o retorno de runJob() e juce::ThreadPoolJob::JobStatus
        // (nao existe um tipo "JobResult"). Os enumeradores jobHasFinished /
        // jobNeedsRunningAgain ficam acessiveis sem qualifying por serem
        // membros da classe base.
        JobStatus runJob() override
        {
            std::unique_ptr<juce::AudioFormatReader> reader (formatManager.createReaderFor (file));
            double bpm = 0.0;

            if (reader != nullptr)
                bpm = BpmDetector::estimate (*reader, nullptr);

            // O callback roda na message thread: e o unico lugar seguro para
            // tocar na UI.
            juce::MessageManager::callAsync ([cb = std::move (callback), bpm] () mutable
            {
                if (cb)
                    cb (bpm);
            });

            return jobHasFinished;
        }

    private:
        juce::File file;
        juce::AudioFormatManager& formatManager;
        std::function<void (double)> callback;
    };
}

void DeckPlayer::detectBpm (const juce::File& file)
{
    auto handler = onBpmDetected;

    if (! handler)
        return;

    bpmPool.addJob (new DeckBpmDetectionJob (file, formatManager, std::move (handler)), true);
}

#include "DeckPlayer.h"

#include <juce_events/juce_events.h>

#include <cmath>

//==============================================================================
DeckPlayer::DeckPlayer(juce::AudioFormatManager& formatManagerToUse)
    : formatManager(formatManagerToUse),
      resampleSource(&transportSource, false, 2)
{
    // A3: o motor de key lock envolve o MESMO transporte (nunca o
    // `resampleSource`, para o sinal não passar por dois estágios de
    // velocidade). Fica como fonte paralela: só uma é chamada por bloco.
    timeStretchSource = std::make_unique<TimeStretchAudioSource>(transportSource);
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

    // A3: o motor de key lock. Tem de ser preparado DEPOIS do
    // `resampleSource` — o `prepareToPlay()` deste chama
    // `input->prepareToPlay(scaledBlockSize, sampleRate * ratio)` e, se for
    // chamado por último, reduz o bloco preparado de volta ao tamanho nominal.
    if (timeStretchSource != nullptr)
        timeStretchSource->prepareToPlay(samplesPerBlockExpected, sampleRate);

    // Rampa one-pole dos parametros de EQ/filtro: um passo por bloco com
    // tau ~20 ms — suave o suficiente para eliminar os degraus audiveis de
    // um arraste rapido, rapida o suficiente para acompanhar a manivela.
    {
        const auto blockTime = static_cast<double> (blockSize) / sampleRate;
        constexpr auto tauSeconds = 0.020;
        paramRampAlpha = static_cast<float> (1.0 - std::exp (-blockTime / tauSeconds));
    }

    // No (re)start os parametros comecam NO ALVO atual — a rampa so vale
    // para movimento posterior; arrancar o dispositivo nao faz sweep.
    smoothedEqLowDb  = pendingEqLowDb.get();
    smoothedEqMidDb  = pendingEqMidDb.get();
    smoothedEqHighDb = pendingEqHighDb.get();
    smoothedFilter   = pendingFilterAmount.get();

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

    // A3: apenas UM motor por bloco. Os dois são fontes paralelas do mesmo
    // transporte; encadear os dois faria o sinal passar por dois estágios de
    // alteração de velocidade (o dobro da velocidade pedida).
    if (speedMode.load() == SpeedMode::keyLock && timeStretchSource != nullptr)
    {
        timeStretchSource->setPlaybackRate (currentSpeed);
        timeStretchSource->getNextAudioBlock (bufferToFill);
    }
    else
    {
        resampleSource.getNextAudioBlock (bufferToFill);
    }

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
    // A3: o motor de tempo tem estado interno (FIFO, pré-roll) — larga-o.
    if (timeStretchSource != nullptr)
        timeStretchSource->releaseResources();

    transportSource.releaseResources();
    resampleSource.releaseResources();
}

//==============================================================================
float DeckPlayer::filterCutoffHz (float amount) noexcept
{
    // Varrimento exponencial sobre 20 Hz..20 kHz (tres decadas, razao 1000).
    // Audicao logaritmica: igual incremento do knob = igual incremento
    // percebido de frequencia. O mapeamento linear antigo concentrava toda
    // a acao audivel numa fracao do curso — o filtro "nao fazia nada" durante
    // a maior parte do percurso e colapsava no fim.
    const auto t       = std::fmin (std::fabs (amount), 1.0f);  // 0..1 (clamp defensivo)
    const auto decades = std::pow (1000.0f, t);        // 1..1000

    if (amount >= 0.0f)
        // Passa-baixa: o corte desce de 20 kHz (centro) para 20 Hz (+1).
        return 20000.0f / decades;

    // Passa-alta: o corte sobe de 20 Hz (centro) para 20 kHz (-1).
    // (Antes esta lado estava invertido: ~20 kHz colado ao centro e 20 Hz na
    // deflexao maxima — o som sumia e voltava, audível como tranco.)
    return 20.0f * decades;
}

//==============================================================================
void DeckPlayer::updateFilterCoefficientsIfNeeded()
{
    // Rampa one-pole dos alvos da GUI: um passo por bloco. Os membros
    // smoothed* so sao tocados nesta thread; a GUI escreve nos atomicos.
    // Sem a rampa, cada fronteira de bloco aplicava o ULTIMO valor da GUI —
    // num arraste rapido, degraus grandes de coeficiente = degraus audiveis.
    auto ramp = [this] (float current, float target) noexcept
    {
        const auto next = current + (target - current) * paramRampAlpha;
        // Encaixa quando esta perto: evita a aproximacao assintotica eterna
        // e faz a comparacao "unchanged" abaixo convergir.
        return (std::fabs (target - next) < 0.0005f) ? target : next;
    };

    smoothedEqLowDb  = ramp (smoothedEqLowDb,  pendingEqLowDb.get());
    smoothedEqMidDb  = ramp (smoothedEqMidDb,  pendingEqMidDb.get());
    smoothedEqHighDb = ramp (smoothedEqHighDb, pendingEqHighDb.get());
    smoothedFilter   = ramp (smoothedFilter,   pendingFilterAmount.get());

    // Os coeficientes saem dos valores SUAVIZADOS, nao do alvo cru.
    const auto lowDb  = smoothedEqLowDb;
    const auto midDb  = smoothedEqMidDb;
    const auto highDb = smoothedEqHighDb;
    const auto filter = smoothedFilter;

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
    // Perto do zero os dois ficam em bypass (a decada exponencial ja os deixa
    // quase transparentes no centro, entao a travessia do zero e suave).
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
            const auto cutoff = juce::jlimit(20.0f, 20000.0f, filterCutoffHz(filter));

            eq.lowPass.setCoefficients(juce::IIRCoefficients::makeLowPass(rate, cutoff, 0.7f));
        }
        else if (useHighPass)
        {
            const auto cutoff = juce::jlimit(20.0f, 20000.0f, filterCutoffHz(filter));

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

//==============================================================================
// A3: velocidade. A razão base vem de setSpeed() (1.0, ou a que um comando
// externo como o sync escreveu) e o slider acrescenta um TRIM relativo por
// cima. A razão actual — a fonte de verdade — é base × (1 + trim/100).
//==============================================================================
void DeckPlayer::applyCurrentSpeed()
{
    currentSpeed = juce::jlimit (0.01, 2.0, baseSpeed * (1.0 + trimPercent / 100.0));

    if (speedMode.load() == SpeedMode::keyLock)
    {
        if (timeStretchSource != nullptr)
            timeStretchSource->setPlaybackRate (currentSpeed);
    }
    else
    {
        resampleSource.setResamplingRatio (currentSpeed);
    }
}

void DeckPlayer::setSpeed(double ratio)
{
    // Faixa padrão da indústria para pitch de DJ: ±100% (0.01× a 2.0×).
    // 0.01 evita ratio zero no ResamplingAudioSource.
    baseSpeed = juce::jlimit (0.01, 2.0, ratio);
    applyCurrentSpeed();
}

double DeckPlayer::getSpeed() const { return currentSpeed; }

//==============================================================================
void DeckPlayer::freezeAudibleSpeedIntoBase()
{
    const auto factor = 1.0 + trimPercent / 100.0;

    // O tempo que se ouve agora passa a ser a base. O trim fica como está: o
    // utilizador deixou-o ali, e o valor continua visível no slider.
    const auto audivel = currentSpeed;
    baseSpeed = factor > 0.0 ? juce::jlimit (0.01, 2.0, audivel / factor)
                             : juce::jlimit (0.01, 2.0, audivel);

    applyCurrentSpeed();
}

void DeckPlayer::setSpeedTrim(double percent)
{
    // O slider de pitch tem faixa fixa (±16%): o trim não pode sair dela.
    // Fora disso seria o próprio slider a mentir sobre a razão real.
    trimPercent = juce::jlimit (-16.0, 16.0, percent);
    applyCurrentSpeed();
}

double DeckPlayer::getEffectiveBpm() const { return bpm * currentSpeed; }

void DeckPlayer::setSpeedMode(SpeedMode mode)
{
    if (speedMode.load() == mode)
        return;

    // MEDIDO: ao trocar de motor, o audio saltava ~13 ms PARA A FRENTE — um
    // tranco audivel. A causa: o motor de tempo tem uma latencia propria
    // (~13 ms); o que sai dele e' o audio que entrou ha esse tempo. Ao
    // descartar esse buffer (troca de motor), o outro motor le do transporte
    // na posicao actual — e o conteudo salta essa distancia.
    //
    // A correcao e' mover o transporte pelo que a latencia MUDOU: entrar no
    // key lock avanca-o (o motor passa a atrasar o audio), sair recua-o (o
    // buffer do motor deixa de contar). A posicao audivel fica a mesma e a
    // troca nao se ouve.
    const auto latencyBefore = engineLatencySecondsForMode (speedMode.load());
    const auto latencyAfter = engineLatencySecondsForMode (mode);

    speedMode.store (mode);
    applyCurrentSpeed();

    // O PRE-ROLL: ao arrancar, o motor consome da fonte o `outputSeek`
    // (inputLatency + taxa * outputLatency — a MESMA expressao da latencia).
    // Esse consumo AVANCA o transporte sem que o conteudo avance.
    //
    // Como o pre-roll e' a MESMA quantia que a latencia que o motor
    // acrescenta, os dois CANCELAM: o conteudo fica onde estava. Por isso o
    // shift tem de descontar o pre-roll — sem isso, a comutacao para key
    // lock saltava a latencia do motor (~150 ms) PARA A FRENTE: o tranco.
    auto preRollSeconds = 0.0;
    if (mode == SpeedMode::keyLock && timeStretchSource != nullptr)
    {
        // Mesma conversao da latencia: os samples do pre-roll sao do
        // dispositivo (ver `engineLatencySecondsForMode`).
        const auto deviceRate = currentSampleRate > 0.0 ? currentSampleRate : 44100.0;
        preRollSeconds = (double) timeStretchSource->getOutputSeekLengthSamples (currentSpeed) / deviceRate;
    }

    const auto shift = latencyAfter - latencyBefore - preRollSeconds;
    if (shift != 0.0)
    {
        // `setPosition()` do transporte e' atomico (ver
        // juce_AudioTransportSource.cpp: `setNextReadPosition`), por isso
        // pode ser chamado da message thread com o audio a correr.
        transportSource.setPosition (juce::jmax (0.0,
                                                 transportSource.getCurrentPosition() + shift));
    }

    if (mode == SpeedMode::keyLock)
    {
        if (timeStretchSource != nullptr)
        {
            // O pre-roll PENDENTE: ate a thread de audio arrancar o motor, a
            // latencia dele ainda nao esta em vigor. Sem isto, o playhead
            // recua a latencia durante um frame e depois volta.
            timeStretchSource->setPendingPreRollSamples (
                timeStretchSource->getOutputSeekLengthSamples (currentSpeed));
            timeStretchSource->resetForSeek();
        }
    }
    else
    {
        // O resampler ficou parado com a sua folga de 3 samples dentro —
        // de ANTES do key lock. Sao 0,07 ms de audio antigo: um clique.
        // `flushBuffers()` toma o `callbackLock` (ver
        // juce_ResamplingAudioSource.cpp), por isso e' seguro da thread de GUI.
        resampleSource.flushBuffers();
    }
}

DeckPlayer::SpeedMode DeckPlayer::getSpeedMode() const noexcept
{
    return speedMode.load();
}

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
double DeckPlayer::engineLatencySecondsAtRate (SpeedMode mode, double rate) const
{
    // A latencia do MOTOR DE TEMPO, em segundos, para uma TAXA dada.
    //
    // Em vinyl nao ha motor de tempo: a latencia dela e' ZERO. Em key lock
    // depende da taxa: latencia(R) = inputLatency + R * outputLatency.
    //
    // MEDIDO (impulso): 150,0 ms a 44100 E a 48000 — o STFT e' TEMPORAL, a
    // latencia e' a mesma nos dois. E 166,0 ms a 48000 com R = 1,16.
    //
    // Os samples sao do DISPOSITIVO (o motor e' configurado a taxa do
    // dispositivo: `presetDefault(..., sampleRate)`), por isso a conversao
    // divide pela taxa do DISPOSITIVO. Dividir pela taxa do FICHEIRO dava
    // um erro de ~14 ms sempre que as duas diferem (dispositivo a 48000,
    // faixa a 44100) — o playhead ficava 14 ms atrasado sem se dar por isso.
    if (mode != SpeedMode::keyLock || timeStretchSource == nullptr)
        return 0.0;

    const auto latencySamples = timeStretchSource->getLatencyInFileSamples (rate);
    const auto deviceRate = currentSampleRate > 0.0 ? currentSampleRate : 44100.0;

    return (double) latencySamples / deviceRate;
}

double DeckPlayer::engineLatencySecondsForMode (SpeedMode mode) const
{
    // A latencia na TAXA ALVO: a que o motor tera quando a rampa terminar.
    return engineLatencySecondsAtRate (mode, currentSpeed);
}

double DeckPlayer::getEngineLatencySeconds() const
{
    // (a) lead do transporte, em SEGUNDOS DE ARQUIVO.
    const auto transportLead = getTransportLeadSeconds();

    const auto mode = speedMode.load();

    // (b) enquanto o PRE-ROLL esta' PENDENTE, o motor ainda nao comecou: a
    // latencia dele ainda nao esta' em vigor. O que vale e' a da taxa ALVO —
    // a que o motor tera quando arrancar — porque e' essa que CANCELA o
    // pre-roll (o pre-roll e' a mesma quantia que a latencia: o motor consome
    // do transporte o que depois atrasa). E' por isso que o `setSpeedMode`
    // posiciona o transporte por `latenciaAlvo - preRoll`.
    if (mode == SpeedMode::keyLock && timeStretchSource != nullptr
        && timeStretchSource->getPendingPreRollSamples() > 0)
        return transportLead + engineLatencySecondsForMode (mode);

    // (c) A latencia do motor DE AGORA, em segundos DE ARQUIVO.
    //
    // A taxa que determina a latencia do motor e' a que o motor esta' a
    // CORRER, e nao a que lhe foi pedida: durante a rampa de pitch (20 ms)
    // as duas sao diferentes. Usar a taxa alvo fazia a posicao audivel
    // recuar 14,4 ms no instante em que o pitch mudava — sem que o
    // conteudo se mexesse. Ver tests/test_deckplayer_pitch_grid.cpp.
    const auto rate = timeStretchSource != nullptr ? timeStretchSource->getCurrentRate()
                                                   : currentSpeed;

    return transportLead + engineLatencySecondsAtRate (mode, rate);
}

//==============================================================================
// A taxa a DESENHAR — ver a declaracao no header: a rampada, nao a pedida.
double DeckPlayer::getPlaybackRateForDraw() const
{
    // Key lock (time-stretch): a taxa que o motor esta' a correr agora.
    if (timeStretchSource != nullptr)
    {
        const auto rate = timeStretchSource->getCurrentRate();
        return (std::isfinite (rate) && rate > 0.0) ? rate : 1.0;
    }

    // Resampling puro: a razao logica E' a taxa do motor.
    const auto rate = currentSpeed;
    return (std::isfinite (rate) && rate > 0.0) ? rate : 1.0;
}

double DeckPlayer::getTargetEngineLatencySeconds() const
{
    // A latencia no estado DEPOIS de um seek: o seek reposiciona o motor na
    // taxa alvo (o `outputSeek` do motor salta a rampa), e nao na taxa a que
    // a rampa vai. E' esta a que o seek usa para posicionar o transporte.
    return getTransportLeadSeconds() + engineLatencySecondsForMode (speedMode.load());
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

    // O pre-roll que o motor ainda nao consumiu: enquanto ele espera, a
    // latencia do motor ainda nao esta em vigor (o conteudo ainda nao
    // atrasou). Sem esta correccao, o playhead recua ~150 ms durante um
    // frame quando o key lock arranca e depois volta — um salto visivel.
    auto pendingPreRoll = 0.0;
    if (speedMode.load() == SpeedMode::keyLock && timeStretchSource != nullptr)
    {
        const auto deviceRate = currentSampleRate > 0.0 ? currentSampleRate : 44100.0;
        pendingPreRoll = (double) timeStretchSource->getPendingPreRollSamples() / deviceRate;
    }

    return juce::jmax (0.0, transportPos - latency + pendingPreRoll);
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
    // A latencia do motor no estado DEPOIS do seek: o `resetForSeek` faz o
    // motor saltar a rampa e ficar na TAXA ALVO, e nao na taxa a que a rampa
    // vai. E' essa a latencia que vale no instante seguinte.
    //
    // Usar a latencia de AGORA punha o audio do sitio quando o seek caesse
    // dentro de uma rampa de pitch — que e' o caso do sync, que muda a razao
    // e logo depois salta para alinhar a fase.
    const auto latency = getTargetEngineLatencySeconds();
    transportSource.setPosition (secondsInFile + latency);

    // A3: o motor de tempo tem estado interno (FIFO, pre-roll). Depois de um
    // seek do transporte, o bloco seguinte realinha-o com a posicao nova.
    if (timeStretchSource != nullptr)
        timeStretchSource->resetForSeek();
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

// D5: `DeckPlayer::detectBpm()`, o `DeckBpmDetectionJob` e o handler
// `setBpmDetectedHandler()` foram REMOVIDOS.
//
// O plano de 2026-11-21 ja decidia: "O deck nao deve iniciar
// `DeckPlayer::detectBpm`; ele apenas usa o resultado do banco." (secao de
// decisoes). Um ficheiro solto fora da biblioteca entra na biblioteca e fica
// `not_analyzed`; a analise pesada so e submetida quando o utilizador escolhe
// **Verificar / Verificar novamente** no menu de contexto da playlist.
//
// Contudo, nenhum sitio em `Source/` chamava `detectBpm` — o pool
// `bpmPool` e o handler nunca eram disparados. A atualizacao tardia do BPM
// (analise da biblioteca que termina com a faixa ja carregada no deck) faz-se
// por `DeckComponent::applyLateBpm()`, chamada pelo MainComponent.

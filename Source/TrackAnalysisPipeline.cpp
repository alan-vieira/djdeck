#include "TrackAnalysisPipeline.h"

#include <juce_dsp/juce_dsp.h>
#include <juce_core/juce_core.h>

#include "BeatTimesFilter.h"
#include "BpmDetector.h"
#include "FileHash.h"
#include "WaveformPeakBuilder.h"

#include <cmath>
#include <cstring>
#include <limits>
#include <cstdlib>

//==============================================================================
namespace
{

// Numero de frames lidos por iteracao do reader (uma unica travessia,
// sequencial, sem seek/reopen).
constexpr int blockSize = 8192;

// Quantos segundos de mono sao retidos para o fallback DSP (limite de
// memoria: nunca a faixa inteira).
constexpr double fallbackSeconds = 30.0;

// Downmix de um bloco multicanal para mono (media dos canais).
void downmixToMono (const juce::AudioBuffer<float>& block,
                    juce::AudioBuffer<float>& mono,
                    int numSamplesToUse = -1)
{
    const int numChannels = block.getNumChannels();
    const int numSamples = numSamplesToUse < 0
                         ? block.getNumSamples()
                         : juce::jmin (numSamplesToUse, block.getNumSamples());
    mono.setSize (1, numSamples);
    float* const m = mono.getWritePointer (0);

    if (numChannels == 1)
    {
        std::memcpy (m, block.getReadPointer (0), (size_t) numSamples * sizeof (float));
        return;
    }

    for (int i = 0; i < numSamples; ++i)
    {
        double sum = 0.0;
        for (int c = 0; c < numChannels; ++c)
            sum += block.getSample (c, i);
        m[i] = (float) (sum / (double) numChannels);
    }
}

//==============================================================================
// Fallback de descodificacao via ffmpeg (investigacao m4a, 2026-12-29).
//
// O JUCE (registerBasicFormats) nao tem decoder AAC/m4a: o WindowsMediaAudioFormat
// e o velho Windows Media Format SDK (wmvcore.dll), que so reivindica
// .mp3/.wmv/.asf/.wm/.wma — createReaderFor(.m4a) devolve, por isso, null.
// Este ajudante descodifica o ficheiro para um WAV temp via ffmpeg (se
// disponivel no PATH); o pipeline abre então o WAV. Devolve false se o ffmpeg
// nao existir ou a descodificacao falhar — o pipeline entao mantem o erro
// original, sem regressao para quem ja funcionava.
bool decodeToTempWavViaFfmpeg (const juce::File& source, juce::File& outTempWav)
{
    // Caminho unico com extensao .wav (o WavAudioFormat reivindica por extensao).
    juce::File tempWav = juce::File::getSpecialLocation (juce::File::tempDirectory)
                             .getChildFile ("djdeck_" + juce::Uuid().toString() + ".wav");

    // ffmpeg -v error -y -i "<source>" -f wav "<temp>"; taxa/canais nativos
    // (o pipeline faz o downmix a mono depois). std::system bloqueia ate acabar;
    // rc != 0 = ffmpeg ausente ou erro de descodificacao.
    const juce::String cmd = "ffmpeg -v error -y -i \""
                           + source.getFullPathName() + "\" -f wav \""
                           + tempWav.getFullPathName() + "\"";

    if (std::system (cmd.toRawUTF8()) != 0)
        return false;

    // Sucesso = WAV criado com conteudo (> cabecalho RIFF vazio de 44 bytes).
    if (! tempWav.existsAsFile() || tempWav.getSize() <= 44)
        return false;

    outTempWav = tempWav;
    return true;
}

// RAII: apaga o WAV temp ao sair de scope. Declarado ANTES do reader no
// analyse(), garante a ordem de destruição correcta: o reader (declarado
// depois) fecha primeiro o ficheiro e so entao o guard o apaga.
struct TempWavGuard
{
    juce::File file;
    ~TempWavGuard ()
    {
        if (file.existsAsFile())
            file.deleteFile();
    }
};

// Converte o resultado ML do BeatThisDetector numa BeatGrid Dynamic.
// Os tempos de beat/downbeat (segundos) tornam-se milissegundos inteiros;
// a flag de downbeat marca os batidas que coincidem com um downbeat detectado.
BeatGrid mlToBeatGrid (const BeatDetection& detection)
{
    BeatGrid grid;
    grid.mode = BeatGridMode::dynamic;
    grid.source = BeatGridSource::detected;
    grid.bpm = detection.bpm;
    grid.confidence = detection.confidence;

    // Os marcadores do peak-picking vêm com sub-batidas (a rede dispara duas
    // vezes na mesma batida a fps = 50). O BPM já é derivado do núcleo pelo
    // TempoEstimator; sem o mesmo critério nos MARCADORES, a grade media lixo
    // — medido em biblioteca real: 114 marcadores falsos numa faixa, 32,7 s
    // de desvio no fim. Descarta os que não assentam na grade e mantém os
    // múltiplos reais (silêncio não é erro). Sem período válido, nada é
    // afirmado e os marcadores passam tal qual.
    const auto filtered = filterBeatTimes (detection.beatTimes);

    grid.beatTimesMs.ensureStorageAllocated (filtered.size());
    for (double t : filtered)
        grid.beatTimesMs.add (juce::roundToInt (t * 1000.0));

    // Uma flag por marcador SOBREVIVENTE: alocar pelo tamanho cru deixava
    // downbeatFlags com outra contagem que beatTimesMs — uma grid invalida
    // por isValid().
    grid.downbeatFlags.ensureStorageAllocated (filtered.size());
    for (int i = 0; i < grid.beatTimesMs.size(); ++i)
    {
        const double beatSec = grid.beatTimesMs.getUnchecked (i) / 1000.0;
        bool isDown = false;
        for (double dt : detection.downbeatTimes)
        {
            if (std::fabs (dt - beatSec) < 0.005) // 5 ms de tolerancia
            {
                isDown = true;
                break;
            }
        }
        grid.downbeatFlags.add (isDown);
    }

    if (! detection.downbeatTimes.isEmpty())
        grid.firstDownbeatMs = juce::roundToInt (detection.downbeatTimes.getUnchecked (0) * 1000.0);
    else
        grid.firstDownbeatMs = 0;

    return grid;
}
} // namespace

//==============================================================================
TrackAnalysisPipeline::TrackAnalysisPipeline (juce::AudioFormatManager& formatManagerArg)
    : formatManager (formatManagerArg)
{
}

TrackAnalysisPipeline::~TrackAnalysisPipeline() = default;

void TrackAnalysisPipeline::addBlockObserver (BlockObserver observer)
{
    observers.add (observer);
}

void TrackAnalysisPipeline::setReaderFactory (ReaderFactory factory)
{
    readerFactory = std::move (factory);
}

AnalysisResult TrackAnalysisPipeline::analyse (const juce::File& file,
                                               juce::int64 trackId,
                                               BeatThisDetector* beatDetector,
                                               const std::atomic<bool>* shouldCancel)
{
    AnalysisResult result;
    result.trackId = trackId;
    result.filePath = file.getFullPathName();

    auto fail = [&] (const juce::String& message) -> AnalysisResult
    {
        result.cancelled = false;
        result.error = message;
        result.bpmSource.clear();
        result.beatGrid = BeatGrid{};
        result.waveformPeaks = juce::MemoryBlock{};
        return result;
    };

    auto cancelledResult = [&] () -> AnalysisResult
    {
        result.cancelled = true;
        result.error = "cancelado";
        result.bpmSource.clear();
        result.beatGrid = BeatGrid{};
        result.waveformPeaks = juce::MemoryBlock{};
        return result;
    };

    // 1. Valida arquivo.
    if (! file.existsAsFile())
        return fail ("arquivo nao encontrado");

    if (shouldCancel != nullptr && shouldCancel->load())
        return cancelledResult();

    // 2. Hash dos bytes brutos (nao e decodificacao).
    juce::String contentHash;
    if (! FileHash::sha256File (file, contentHash))
        return fail (juce::String::fromUTF8 (u8"nao foi possível calcular o hash do arquivo"));
    result.contentHash = contentHash;

    // 3. Abre UM reader e percorre sequencialmente.
    // Usa a fabrica injetada quando houver (seam para testes); caso contrario,
    // o formatManager como hoje — comportamento por default inalterado.
    //
    // tempGuard e' declarado ANTES do reader: em qualquer return, o reader
    // (declarado depois) e' destruido primeiro — fechando o WAV temp — e so
    // entao o guard o apaga (ordem de destruição inversa à declaração).
    TempWavGuard tempGuard;
    std::shared_ptr<juce::AudioFormatReader> reader;
    if (readerFactory)
        reader = readerFactory (file);
    else
        reader = std::shared_ptr<juce::AudioFormatReader> (formatManager.createReaderFor (file));

    // Fallback ffmpeg (investigacao m4a, 2026-12-29): formatos que o JUCE nao
    // abre — p.ex. m4a/aac, porque o WindowsMediaAudioFormat e o velho Windows
    // Media Format SDK (wmvcore.dll), que so reivindica .mp3/.wmv/.asf/.wm/.wma
    // e nao tem decoder AAC. Descodificamos para um WAV temp + abre esse.
    // Gracioso: sem ffmpeg (ou se a descodificacao falhar), o reader continua
    // null e mantem-se o erro original — sem regressao para quem ja funcionava.
    if (reader == nullptr)
    {
        juce::File decoded;
        if (decodeToTempWavViaFfmpeg (file, decoded))
        {
            tempGuard.file = decoded;
            reader = std::shared_ptr<juce::AudioFormatReader> (formatManager.createReaderFor (tempGuard.file));
        }
    }

    if (reader == nullptr)
        return fail ("nao foi possivel abrir o reader de audio");

    if (reader->lengthInSamples <= 0 || reader->sampleRate <= 0.0)
        return fail ("arquivo sem audio valido");

    const int numChannels = (int) reader->numChannels;
    const double sampleRate = reader->sampleRate;
    const juce::int64 totalSamples = reader->lengthInSamples;

    // Frontend (streaming) e construtor de picos da waveform.
    BeatThisFeatureExtractor extractor;
    if (! extractor.initialise (sampleRate))
        return fail ("nao foi possivel inicializar o frontend Beat This");

    WaveformPeakBuilder peakBuilder;
    peakBuilder.reset (1024, numChannels, (int) sampleRate, totalSamples);

    // Buffer do fallback DSP: apenas os primeiros 30 s de mono.
    std::vector<float> fallbackMono;
    const int fallbackLimit = (int) std::floor (fallbackSeconds * sampleRate);
    int fallbackFilled = 0;

    juce::AudioBuffer<float> block (numChannels, blockSize);
    juce::AudioBuffer<float> monoBlock (1, blockSize);

    juce::int64 currentOffset = 0;
    int mlFramesProduced = 0;
    // A5: verdadeiro se o reader falhou ANTES de o deslocamento alcancar o
    // comprimento declarado — distinguindo o fim natural do truncamento.
    bool readFailedBeforeDeclaredEnd = false;

    while (currentOffset < totalSamples)
    {
        if (shouldCancel != nullptr && shouldCancel->load())
            return cancelledResult();

        const int chunk = (int) juce::jmin ((juce::int64) blockSize,
                                            totalSamples - currentOffset);
        if (chunk <= 0)
            break;

        // Le um bloco sequencialmente (sem seek: currentOffset avanca).
        if (! reader->read (&block, 0, chunk, currentOffset, true, true))
        {
            // FIM DE STREAM, NAO ERRO DE MIDIA — MAS SO DENTRO DA TOLERANCIA.
            //
            // No JUCE 9, MP3Reader::readSamples() devolve false quando nao
            // consegue descodificar o proximo frame — inclusive no fim natural
            // do ficheiro. O `lengthInSamples` do MP3 e uma ESTIMATIVA (vbr /
            // bitrate) e pode ultrapassar o audio realmente descodificavel
            // (medido no arquivo de teste: 27.136 samples ≈ 0,62 s a mais).
            //
            // O leitor preenche o resto do bloco com zeros. Nao ha API para
            // saber quantos samples foram validos (AudioFormatReader nao tem
            // getCurrentPosition()), entao descartamos este ultimo bloco e
            // encerramos com o que ja foi descodificado. Perder < 1 bloco no
            // fim e inofensivo para BPM/tom/waveform; falhar a faixa inteira
            // e o bug que impedia analysis_status=done.
            if (currentOffset <= 0)
                return fail ("erro na leitura do audio");

            // A5 (plano de correcoes 2026-12-28): o EOF natural so e
            // aceite DENTRO da tolerancia validada abaixo. Fora dela o
            // ficheiro tem menos audio descodificavel do que o comprimento
            // que o reader declara (MP3 corrompido/truncado) — o prefixo
            // nao pode ser gravado como analise completa.
            readFailedBeforeDeclaredEnd = true;
            break;
        }

        // Preserva os canais originais para a waveform. Passar `chunk`
        // impedem que o ultimo bloco PARCIAL arraste samples velhos da
        // iteracao anterior (o AudioBuffer e reutilizado cheio de 8192).
        peakBuilder.addBlock (block, currentOffset, chunk);

        // Downmix para mono, tambem limitado aos samples validos.
        downmixToMono (block, monoBlock, chunk);
        const float* const monoData = monoBlock.getReadPointer (0);

        // Alimenta o frontend Beat This (mono, 22.05 kHz alvo).
        if (! extractor.pushSamples (monoData, chunk))
            return fail ("erro no frontend Beat This");

        // Retem apenas os primeiros 30 s de mono para o fallback DSP.
        if (fallbackFilled < fallbackLimit)
        {
            const int toCopy = juce::jmin (chunk, fallbackLimit - fallbackFilled);
            fallbackMono.insert (fallbackMono.end(), monoData, monoData + toCopy);
            fallbackFilled += toCopy;
        }

        // Notifica observadores (Task 7b consome esse mesmo mono).
        for (auto& obs : observers)
            obs (monoBlock, currentOffset, sampleRate);

        currentOffset += chunk;
    }

    // A5 (plano de correcoes 2026-12-28): truncamento para alem da
    // tolerancia e ERRO, nao fim de stream. O reader devolveu false antes
    // de o deslocamento alcancar o comprimento declarado: falta audio
    // descodificavel que o ficheiro diz ter. Gravar isso como analise
    // completa ('done') faria a cache reutilizar o prefixo como se fosse a
    // faixa inteira — e o erro nao seria detectado nunca mais.
    //
    // Tolerancia: o EOF natural do MP3Reader do JUCE 9 tambem falha antes
    // do comprimento declarado (lengthInSamples e estimativa; overshoot
    // medido ~0,62 s / 27.414 samples a 44,1 kHz). max(2 blocos, 1 s)
    // absorve o overshoot natural sem aceitar truncamentos reais.
    // Criterio do plano validado contra 431 MP3s reais (D:\Musicas,
    // 2026-12-27): overshoot natural maximo 0,685 s (zero falsos
    // positivos); os 4 ficheiros acima da tolerancia estao de facto
    // corrompidos — faltam 30 a 209 s de audio.
    if (readFailedBeforeDeclaredEnd)
    {
        const juce::int64 missing = totalSamples - currentOffset;
        const juce::int64 tolerance = juce::jmax ((juce::int64) 2 * blockSize,
                                                  (juce::int64) std::lround (sampleRate));

        if (missing > tolerance)
            return fail ("descodificacao truncada: faltam " + juce::String (missing)
                         + " de " + juce::String (totalSamples) + " amostras declaradas");
    }

    // Fecha a ultima janela parcial da waveform e constroi o blob jatm.
    peakBuilder.flush();
    result.waveformPeaks = peakBuilder.buildJatmBlock();
    result.waveformSamplesPerPoint = 1024;
    result.waveformNumChannels = numChannels;
    result.waveformSampleRate = (int) sampleRate;
    // Usa o total REALMENTE descodificado: o lengthInSamples do MP3 pode
    // exceder o audio disponivel e o ultimo bloco e descartado no EOF.
    result.waveformTotalSamples = currentOffset;

    // Finaliza o frontend e obtem os frames Log-Mel.
    if (! extractor.finish())
    {
        // Entrada curta para o frontend: sem frames, entao sem ML.
    }
    const auto& frames = extractor.getFrames();
    mlFramesProduced = (int) frames.size();

    // 5-6. Deteccao ML ou fallback DSP.
    const bool mlAvailable = beatDetector != nullptr && beatDetector->isReady();

    if (mlAvailable && mlFramesProduced >= 2)
    {
        const BeatDetection detection = beatDetector->detect (frames);
        if (detection.valid && detection.beatTimes.size() >= 2 && detection.bpm > 0.0)
        {
            result.bpm = detection.bpm;
            result.bpmConfidence = detection.confidence;
            result.bpmSource = "beat_this_ml";
            result.beatGrid = mlToBeatGrid (detection);
            if (! result.beatGrid.isValid())
            {
                // Grid invalida: descarta o resultado ML inteiro (BPM e confianca)
                // e executa o fallback DSP, que fornece apenas BPM (regra 6).
                result.bpm = 0.0;
                result.bpmConfidence = 0.0;
                result.bpmSource.clear();
                result.beatGrid = BeatGrid{};
            }
        }
        else
        {
            result.beatGrid = BeatGrid{};
        }
    }

    // Fallback DSP: BPM apenas, nunca inventa batidas/downbeats.
    if (result.bpmSource.isEmpty())
    {
        double fallbackBpm = BpmDetector::estimateFromMono (
            fallbackMono.empty() ? nullptr : fallbackMono.data(),
            (int) fallbackMono.size(),
            sampleRate,
            shouldCancel);

        if (shouldCancel != nullptr && shouldCancel->load())
            return cancelledResult();

        if (fallbackBpm > 0.0)
        {
            result.bpm = fallbackBpm;
            result.bpmConfidence = 0.0;
            result.bpmSource = "fallback_dsp";
            result.beatGrid = BeatGrid{}; // invalida: sem timestamps de batida
        }
        else
        {
            return fail ("fallback DSP nao conseguiu estimar o BPM");
        }
    }

    return result;
}

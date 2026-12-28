//==============================================================================
// Servico de analise offline da biblioteca (Task 8).
//
// Uma UNICA worker: o ONNX Runtime nao e oversubscribed e o comportamento e
// previsivel. Cada job:
//
//   1. corre o pipeline de analise (Task 7) numa decodificacao unica;
//   2. persiste o resultado numa TRANSACAO (LibraryDatabase);
//   3. avisa a GUI na message thread.
//
// A conexao SQLite (`workerDb`) e SEPARADA da conexao da GUI e vive na
// worker: uma transacao do worker so fica visivel para a GUI depois do
// COMMIT. Ver o plano da Task 8, Step 3 e Step 5.
#include "AnalysisService.h"

#include "AnalysisVersion.h"
#include "BeatThisDetector.h"
#include "FileHash.h"
#include "KeyAnalyzer.h"
#include "TrackAnalysisPipeline.h"

#include <juce_events/juce_events.h>

//==============================================================================
namespace
{
    // Versao do analisador: entra na chave de cache (Step 4). A fonte unica
    // e AnalysisVersion.h — incrementar la invalida os resultados antigos.
    constexpr int analyzerVersion = currentAnalysisVersion;

    // Identificacao do modelo usado na chave de cache. O manifesto do
    // Beat This declara "model_id": "beat_this_small0", "model_version": "1".
    constexpr const char* modelId = "beat_this_small0";
    constexpr const char* modelVersion = "1";

    // Localiza o modelo do Beat This ao lado do executavel (o CMake copia
    // o .onnx e o manifesto para la no POST_BUILD).
    //
    // D6 (plano de correcoes 2026-12-28, Onda 3): procurado APENAS ai. O
    // fallback para o diretorio de trabalho atual foi removido — o CWD e do
    // processo, nao uma raiz de instalacao fixa; uma instalacao incompleta
    // nao pode passar a carregar um modelo de um diretorio nao confiavel so
    // porque o processo foi lancado de la. Ausente, o detector reporta
    // isReady() == false e a analise de BPM usa o fallback DSP.
    juce::File locateBeatThisModel()
    {
        const auto exeDir = juce::File::getSpecialLocation (juce::File::currentApplicationFile)
                                .getParentDirectory();

        auto candidate = exeDir.getChildFile ("beat_this_small0.onnx");
        if (candidate.existsAsFile())
            return candidate;

        juce::Logger::writeToLog ("[djdeck] D6: modelo Beat This nao encontrado ao lado do "
                                  "executavel (" + candidate.getFullPathName()
                                  + "); a analise de BPM usara o fallback DSP");
        return candidate;   // pode nao existir; o detector reporta isReady() == false
    }

    // Monta a chave de cache a partir do snapshot do ficheiro.
    AnalysisCacheKey makeCacheKey (const juce::File& file)
    {
        AnalysisCacheKey key;
        key.fileSize = file.getSize();
        key.fileMtimeMs = file.getLastModificationTime().toMilliseconds();
        key.analyzerVersion = analyzerVersion;
        key.modelId = modelId;
        key.modelVersion = modelVersion;

        // A5: o conteudo e parte da chave. Se o SHA-256 falhar nao inventamos
        // um hash: hasReusableAnalysis() recusa reaproveitar sem hash valido.
        if (! FileHash::sha256File (file, key.contentHash))
            key.contentHash.clear();

        return key;
    }
}

//==============================================================================
AnalysisService::AnalysisService (const juce::File& databaseFileIn)
    : juce::ThreadPool (1),   // UMA worker (Step 2)
      databaseFile (databaseFileIn)
{
    // A conexao da worker e SEPARADA da conexao da GUI. Aberta aqui, mas so
    // e USADA na worker: uma transacao do worker fica invisivel para a GUI
    // ate ao COMMIT (Step 5).
    //
    // M3: a falha de abertura NAO pode ser ignorada. Sem banco, nenhum
    // resultado de analise pode ser gravado e cada job falharia em silencio.
    if (! workerDb.open (databaseFile))
        databaseUnavailable = true;
}

AnalysisService::~AnalysisService()
{
    // A1 (plano de correcoes 2026-12-28, Onda 2): encerramento drenado.
    //
    // 1. Postar a flag de cancelamento de TODAS as faixas ANTES de pedir a
    //    remoção. O signalJobShouldExit() do JUCE não chegava: o Job não
    //    consultava shouldExit() e o pipeline só olha para a flag deste
    //    serviço — o removeAllJobs(true, ...) esperava em vão um job que
    //    nunca interrompia. Com a flag posta, o pipeline aborta por bloco
    //    de decodificação e a drenagem é imediata.
    {
        const juce::ScopedLock scopeLock (jobLock);
        for (auto it = cancelFlags.begin(); it != cancelFlags.end(); ++it)
            if (it.getValue() != nullptr)
                it.getValue()->store (true);
    }

    // 2. Drenar. Se o primeiro timeout expirar, tentar outra vez com mais
    //    tempo — a flag do passo 1 torna a espera curta na prática; isto é
    //    a rede para um pipeline que não observe a flag.
    bool drained = juce::ThreadPool::removeAllJobs (true, 5000, nullptr);
    if (! drained)
        drained = juce::ThreadPool::removeAllJobs (true, 30000, nullptr);

    // 3. Falha segura: NUNCA fechar a conexão sob um job vivo. Se as duas
    //    esperas expiraram, o job ainda pode usar workerDb — fechar seria
    //    uso de conexão fechada. O job termina por conta própria (a flag
    //    posta no passo 1 garante abortos por bloco) e a conexão morre com
    //    o processo; fica registado para diagnóstico.
    if (drained)
        workerDb.close();
    else
        juce::Logger::writeToLog ("[djdeck] A1: jobs de analise nao drenaram no encerramento; "
                                  "conexao da worker nao fechada (falha segura)");
}

//==============================================================================
bool AnalysisService::submit (juce::int64 trackId,
                              const juce::File& audioFile,
                              const juce::String& absolutePath,
                              bool forceReanalysis)
{
    if (trackId < 0)
        return false;

    // M3: sem a conexao da worker nao ha onde persistir o resultado. Recusar
    // aqui e melhor do que aceitar um job que vai falhar em silencio.
    if (databaseUnavailable || ! workerDb.isOpen())
        return false;

    // Flag de cancelamento partilhada entre o Job e o chamador: o Job
    // consulta-a durante a analise (o pipeline aborta de imediato).
    auto cancelFlag = std::make_shared<std::atomic<bool>> (false);

    {
        const juce::ScopedLock scopeLock (jobLock);
        cancelFlags.set (trackId, cancelFlag);
    }

    addJob (new Job (*this, trackId, audioFile, absolutePath, cancelFlag, forceReanalysis), true);

    return true;
}

//==============================================================================
void AnalysisService::cancel (juce::int64 trackId)
{
    std::shared_ptr<std::atomic<bool>> flag;

    {
        const juce::ScopedLock scopeLock (jobLock);
        // operator[] devolve nullptr (sem inserir) para um trackId que
        // nunca foi submetido. getReference() criaria uma entrada vazia.
        flag = cancelFlags[trackId];
    }

    if (flag != nullptr)
        flag->store (true);
}

//==============================================================================
void AnalysisService::setCompletionCallback (std::function<void (const AnalysisResult&)> callback)
{
    const juce::ScopedLock scopeLock (callbackLock);
    completionCallback = std::move (callback);
}

//==============================================================================
int AnalysisService::getPendingJobCount() const
{
    return juce::ThreadPool::getNumJobs();
}

//==============================================================================
void AnalysisService::setPipelineForTest (PipelineFunction pipeline)
{
    const juce::ScopedLock scopeLock (pipelineLock);
    pipelineOverride = std::move (pipeline);
}

//==============================================================================
AnalysisService::Job::Job (AnalysisService& owner,
                           juce::int64 trackIdToAnalyse,
                           juce::File fileToAnalyse,
                           juce::String path,
                           std::shared_ptr<std::atomic<bool>> cancelFlagToUse,
                           bool forceReanalysisToUse)
    : juce::ThreadPoolJob ("djdeck analysis"),
      service (owner),
      trackId (trackIdToAnalyse),
      file (std::move (fileToAnalyse)),
      absolutePath (std::move (path)),
      cancelFlag (std::move (cancelFlagToUse)),
      forceReanalysis (forceReanalysisToUse)
{
}

juce::ThreadPoolJob::JobStatus AnalysisService::Job::runJob()
{
    // A1: observar o pedido de saída do JUCE. O removeAllJobs(true) do
    // encerramento sinaliza os jobs (signalJobShouldExit); um job sinalizado
    // antes de começar não corre. Os que estão a correr abortam pela flag
    // de cancelamento do serviço (posta no destrutor), que o pipeline
    // consulta por bloco.
    if (shouldExit())
        return jobHasFinished;

    service.runJobFor (trackId, file, absolutePath, cancelFlag, forceReanalysis);
    return jobHasFinished;
}

//==============================================================================
void AnalysisService::runJobFor (juce::int64 trackId,
                                 const juce::File& audioFile,
                                 const juce::String& absolutePath,
                                 const std::shared_ptr<std::atomic<bool>>& cancelFlag,
                                 bool forceReanalysis)
{
    // A4: a flag tem de ser lida AO VIVO. Copiá-la uma unica vez aqui fazia
    // `cancel()` escrever num atomic que o pipeline nunca mais consultava.
    // `runPipeline` recebe uma referencia; o pipeline chama `load()` em cada
    // bloco, logo passa a ver a cancelacao imediatamente.
    std::atomic<bool> uncancellableFallback (false);
    const std::atomic<bool>& shouldCancel = cancelFlag != nullptr
                                              ? static_cast<const std::atomic<bool>&> (*cancelFlag)
                                              : static_cast<const std::atomic<bool>&> (uncancellableFallback);

    // A5: consulta o cache ANTES de decodificar qualquer coisa. Uma analise
    // valida (mesmo analisador, modelo, tamanho, mtime E SHA-256) nao deve
    // repetir a decodificacao — basta devolver o que ja esta persistido.
    const auto cacheKey = makeCacheKey (audioFile);   // SHA-256 lido UMA vez

    // A re-analise forcada ("Verificar novamente") tem de CORRER o detector,
    // mesmo que exista um resultado reusavel. Sem esta excepcao, o comando
    // devolvia o resultado em cache e o utilizador nunca mais conseguia
    // reanalisar a faixa.
    if (! forceReanalysis && workerDb.hasReusableAnalysis (trackId, cacheKey))
    {
        AnalysisResult cached;
        if (workerDb.loadAnalysisResult (trackId, cached))
        {
            cached.trackId = trackId;
            (void) workerDb.updateAnalysisStatus (trackId, "done", "");
            deliverResult (cached);
            clearCancelFlag (trackId);
            return;
        }
    }

    // Estado observavel: a GUI ja gravou 'queued'; a worker marca
    // 'analyzing' ANTES de comecar, para a coluna de BPM poder animar a
    // verificacao em andamento e nao apenas o job enfileirado.
    (void) workerDb.updateAnalysisStatus (trackId, "analyzing", "");

    // 1. Analise (ML + fallback DSP + key). O pipeline aborta sozinho se a
    //    flag de cancelamento for posta a true durante a travessia.
    AnalysisResult result = runPipeline (trackId, audioFile, absolutePath, shouldCancel);

    if (result.cancelled)
    {
        // Cancelado: NAO persiste blobs parciais (Task 7, Step 6). O status
        // fica 'cancelled' para a faixa poder ser reverificada.
        (void) workerDb.updateAnalysisStatus (trackId, "cancelled", result.error);
        deliverResult (result);
        clearCancelFlag (trackId);
        return;
    }

    if (result.error.isNotEmpty())
    {
        // Falha: sem blobs parciais, status 'failed'.
        (void) workerDb.updateAnalysisStatus (trackId, "failed", result.error);
        deliverResult (result);
        clearCancelFlag (trackId);
        return;
    }

    // 2. Persistencia transacional (Step 3): analysis_results + beat_grids +
    //    waveform_levels + valores efetivos, tudo numa unica transacao.
    if (! persistResult (trackId, result, cacheKey))
    {
        result.error = workerDb.getLastError().isNotEmpty()
                           ? workerDb.getLastError()
                           : "falha ao persistir o resultado da analise";
        (void) workerDb.updateAnalysisStatus (trackId, "failed", result.error);
        deliverResult (result);
        clearCancelFlag (trackId);
        return;
    }

    deliverResult (result);
    clearCancelFlag (trackId);
}

//==============================================================================
void AnalysisService::clearCancelFlag (juce::int64 trackId)
{
    const juce::ScopedLock scopeLock (jobLock);
    cancelFlags.remove (trackId);
}

//==============================================================================
AnalysisResult AnalysisService::runPipeline (juce::int64 trackId,
                                             const juce::File& audioFile,
                                             const juce::String& absolutePath,
                                             const std::atomic<bool>& shouldCancel)
{
    // Seam de teste: substitui o trabalho pesado por um duble.
    {
        const juce::ScopedLock scopeLock (pipelineLock);

        if (pipelineOverride != nullptr)
            return pipelineOverride (trackId, audioFile, absolutePath, shouldCancel);
    }

    // Pipeline real (Task 7). O KeyAnalyzer (Task 7b) e ligado ao MESMO mono
    // decodificado, via o observador de blocos do pipeline.
    juce::AudioFormatManager formatManager;
    formatManager.registerBasicFormats();

    TrackAnalysisPipeline pipeline (formatManager);

    // O detetor ONNX e partilhado por todos os jobs: a sessao ORT e
    // thread-safe para inferencia e o modelo so e carregado uma vez.
    static BeatThisDetector beatDetector (locateBeatThisModel());

    // O KeyAnalyzer e por JOB: guarda o estado do streaming (buffer de
    // amostras e janelas ja processadas).
    KeyAnalyzer keyAnalyser;
    bool keyInitialised = false;

    pipeline.addBlockObserver ([&] (const juce::AudioBuffer<float>& mono, juce::int64, double nativeRate)
    {
        // O observador entrega o mono na taxa NATIVA do ficheiro. O
        // KeyAnalyzer reamostra para 44.100 Hz (a taxa do modelo).
        //
        // A taxa que lhe chega tem de ser a NATIVA: o reamostrador interno so
        // arranca quando a taxa declarada difere de 44.100, e com 44.100
        // fixo uma faixa a 48 kHz era analisada como se fosse a 44.100 —
        // o tom saia deslocado em +1,47 semitons.
        if (! keyInitialised)
            keyInitialised = keyAnalyser.initialise (nativeRate);

        if (keyInitialised && mono.getNumSamples() > 0)
            keyAnalyser.pushSamples (mono.getReadPointer (0), mono.getNumSamples());
    });

    AnalysisResult result = pipeline.analyse (audioFile, trackId,
                                               beatDetector.isReady() ? &beatDetector : nullptr,
                                               &shouldCancel);

    if (result.error.isEmpty() && ! result.cancelled && keyInitialised)
    {
        // Agrega as janelas do KeyNet e guarda o tom detectado.
        const auto key = keyAnalyser.finish();

        if (! key.classical.isEmpty())
        {
            result.keyClassical = key.classical;
            result.keyCamelot = key.camelot;
            result.keyConfidence = key.confidence;
        }
    }

    return result;
}

//==============================================================================
bool AnalysisService::persistResult (juce::int64 trackId,
                                     const AnalysisResult& result,
                                     const AnalysisCacheKey& cacheKey)
{
    if (! workerDb.isOpen())
        return false;

    return workerDb.persistAnalysisResult (trackId, result, cacheKey);
}

//==============================================================================
void AnalysisService::addCompletionListener (std::function<void (const AnalysisResult&)> listener)
{
    const juce::ScopedLock scopeLock (callbackLock);
    completionListeners.add (std::move (listener));
}

void AnalysisService::deliverResult (const AnalysisResult& result)
{
    std::function<void (const AnalysisResult&)> callback;
    juce::Array<std::function<void (const AnalysisResult&)>> listeners;

    {
        const juce::ScopedLock scopeLock (callbackLock);
        callback = completionCallback;
        listeners = completionListeners;
    }

    if (callback == nullptr && listeners.isEmpty())
        return;

    // Os callbacks correm na MESSAGE THREAD: e o unico lugar seguro para
    // tocar no modelo da tabela da playlist e na UI dos decks.
    juce::MessageManager::callAsync ([callback, listeners, result]
    {
        if (callback != nullptr)
            callback (result);

        for (const auto& listener : listeners)
            if (listener != nullptr)
                listener (result);
    });
}
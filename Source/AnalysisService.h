#pragma once

//==============================================================================
// Servico de analise offline da biblioteca (Task 8).
//
// Fila de jobs numa UNICA worker: o ONNX Runtime nao e oversubscribed e o
// comportamento e previsivel. Cada job:
//
//   1. corre o pipeline de analise (Task 7) numa decodificacao unica;
//   2. persiste o resultado numa TRANSACAO (LibraryDatabase);
//   3. avisa a GUI na message thread.
//
// A conexao SQLite e SEPARADA da GUI e vive na worker: uma transacao do
// worker so fica visivel para a GUI depois do COMMIT. Ver o plano da Task 8,
// Step 3 e Step 5.
//
// Backend-only: nao depende de nenhum cabeçalho de UI.
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_core/juce_core.h>

#include <atomic>
#include <functional>
#include <memory>

#include "AnalysisResult.h"
#include "LibraryDatabase.h"

//==============================================================================
class AnalysisService : private juce::ThreadPool
{
public:
    // Construtor de producao: abre a propria conexao SQLite para o mesmo
    // ficheiro da GUI e usa-a na worker.
    explicit AnalysisService (const juce::File& databaseFile);

    // NOTA: juce::ThreadPool nao tem destrutor virtual, por isso este
    // destrutor NAO pode ser `override`.
    ~AnalysisService();

    // Submete uma faixa para analise. O job entra na fila e corre na worker.
    // Retorna false se o trackId for invalido.
    //
    // `forceReanalysis` ignora o resultado em cache: e' o que "Verificar
    // novamente" tem de fazer. Sem isto, o comando devolvia o resultado ja
    // persistido sem correr o detector — e o utilizador nao conseguia
    // reanalisar uma faixa depois de o detector melhorar, sem mexer no
    // ficheiro ou na versao da analise.
    bool submit (juce::int64 trackId, const juce::File& audioFile,
                 const juce::String& absolutePath, bool forceReanalysis = false);

    // Cancela o job da faixa (se ainda estiver na fila ou a correr).
    void cancel (juce::int64 trackId);

    // Callback invocado na MESSAGE THREAD quando um job termina (com sucesso,
    // erro ou cancelamento).
    //
    // SUBSTITUI o callback anterior. Use addCompletionListener() para
    // acrescentar ouvintes sem perder o existente — o PlaylistComponent usa
    // setCompletionCallback e o MainComponent usa addCompletionListener.
    void setCompletionCallback (std::function<void (const AnalysisResult&)> callback);

    // Acrescenta um ouvinte de conclusao. Todos os ouvintes (o callback
    // principal e os adicionais) sao invocados na MESSAGE THREAD.
    void addCompletionListener (std::function<void (const AnalysisResult&)> listener);

    // Numero de jobs na fila (diagnostico/testes).
    [[nodiscard]] int getPendingJobCount() const;

    //===== testes: injecao de dependencias =====
    // Substitui o pipeline de analise por um duble. Permite testar a fila e
    // o callback sem o modelo ONNX nem ficheiros de audio.
    using PipelineFunction = std::function<AnalysisResult (juce::int64 trackId,
                                                           const juce::File& audioFile,
                                                           const juce::String& absolutePath,
                                                           const std::atomic<bool>& shouldCancel)>;

    void setPipelineForTest (PipelineFunction pipeline);

private:
    // Job da fila: corre o pipeline, persiste e avisa a GUI.
    class Job : public juce::ThreadPoolJob
    {
    public:
        Job (AnalysisService& owner, juce::int64 trackId, juce::File fileToAnalyse,
             juce::String path, std::shared_ptr<std::atomic<bool>> cancelFlag,
             bool forceReanalysisToUse);

        JobStatus runJob() override;

    private:
        AnalysisService& service;
        juce::int64 trackId;
        juce::File file;
        juce::String absolutePath;
        std::shared_ptr<std::atomic<bool>> cancelFlag;
        bool forceReanalysis = false;
    };

    // Executa o pipeline real (Task 7) e preenche o resultado.
    [[nodiscard]] AnalysisResult runPipeline (juce::int64 trackId,
                                              const juce::File& audioFile,
                                              const juce::String& absolutePath,
                                              const std::atomic<bool>& shouldCancel);

    // Corpo do job: analise -> persistencia -> entrega do resultado.
    void runJobFor (juce::int64 trackId,
                    const juce::File& audioFile,
                    const juce::String& absolutePath,
                    const std::shared_ptr<std::atomic<bool>>& cancelFlag,
                    bool forceReanalysis);

    // Remove a flag de cancelamento de uma faixa (fim do job).
    void clearCancelFlag (juce::int64 trackId);

    // Persiste o resultado e atualiza o estado da faixa. Retorna false se a
    // transacao falhou (rollback feito dentro de persistAnalysisResult).
    [[nodiscard]] bool persistResult (juce::int64 trackId,
                                      const AnalysisResult& result,
                                      const AnalysisCacheKey& cacheKey);

    // Entrega o resultado na message thread.
    void deliverResult (const AnalysisResult& result);

    juce::File databaseFile;

    // M3: true quando a conexao da worker nao pode ser aberta. Nesse caso
    // `submit()` recusa os jobs em vez de os deixar falhar em silencio.
    bool databaseUnavailable = false;

    // Conexao da worker: separada da GUI, mesmo ficheiro.
    LibraryDatabase workerDb;

    // Job em curso: necessario para o cancelamento.
    juce::CriticalSection jobLock;
    juce::HashMap<juce::int64, std::shared_ptr<std::atomic<bool>>> cancelFlags;

    juce::CriticalSection callbackLock;
    std::function<void (const AnalysisResult&)> completionCallback;

    // Ouvintes adicionais (Task 9, Step 5): o MainComponent precisa de
    // reagir ao resultado tardio sem roubar o callback da playlist.
    juce::Array<std::function<void (const AnalysisResult&)>> completionListeners;

    juce::CriticalSection pipelineLock;
    PipelineFunction pipelineOverride;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AnalysisService)
};
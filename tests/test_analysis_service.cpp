//==============================================================================
// Task 8, Step 1 e Step 3: fila de analise, callback na message thread e
// persistencia transacional.
//
// Os jobs correm na worker do AnalysisService, por isso o pipeline real
// (decodificacao + ONNX) e substituido por um duble via setPipelineForTest.
// O que se testa aqui e o que o servico e responsavel: enfileirar,_cancelar,
// entregar o resultado na message thread e persistir tudo numa transacao.
//
// O callback e entregue por juce::MessageManager::callAsync, que exige que o
// message loop corra. Nos testes nao ha message loop, por isso o teste
// processa a fila de mensagens com runDispatchLoopUntil.
#include <catch2/catch_test_macros.hpp>

#include "AnalysisService.h"
#include "FileHash.h"
#include "LibraryDatabase.h"

#include <juce_core/juce_core.h>
#include <juce_events/juce_events.h>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <thread>

namespace
{
//==============================================================================
// Cria (ou recria) um arquivo de banco vazio no diretorio temporario.
juce::File tempDbFile (const juce::String& name)
{
    auto file = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile (name);
    file.deleteFile();
    return file;
}

// Cria um ficheiro de audio ficticio (apenas precisa de existir e ter um
// tamanho/mtime estaveis para a chave de cache).
juce::File tempAudioFile (const juce::String& name)
{
    auto file = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile (name);
    file.deleteFile();

    juce::FileOutputStream stream (file);
    stream.write ("fake audio payload for the analysis service test", 45);
    stream.flush();

    return file;
}

// Insere uma faixa na biblioteca e devolve o trackId.
juce::int64 insertTrack (LibraryDatabase& db, const juce::File& audioFile)
{
    Song song { audioFile };
    song.title = "Faixa de teste";
    song.artist = "Artista de teste";
    song.bpm = 0.0;
    song.key.clear();
    return db.upsertTrack (song);
}

// Resultado de analise sintetico, valido para a persistencia: tem waveform
// (obrigatorio para a transacao), BPM e uma grade valida.
AnalysisResult syntheticResult (juce::int64 trackId, const juce::File& audioFile)
{
    AnalysisResult result;
    result.trackId = trackId;
    result.filePath = audioFile.getFullPathName();
    // O hash REAL do ficheiro: `hasReusableAnalysis` compara
    // `tracks.content_hash` (que `persistAnalysisResult` escreve a partir
    // deste campo) com o SHA-256 que `makeCacheKey` calcula. Um hash de
    // faz-de-conta nunca batia, e o cache nunca era exercitado — os testes
    // desta suite nao provavam o que diziam provar.
    if (! FileHash::sha256File (audioFile, result.contentHash))
        result.contentHash.clear();
    result.bpm = 128.0;
    result.bpmConfidence = 0.9;
    result.bpmSource = "beat_this_ml";
    result.keyClassical = "C major";
    result.keyCamelot = "8B";
    result.keyConfidence = 0.8;

    result.beatGrid.mode = BeatGridMode::dynamic;
    result.beatGrid.source = BeatGridSource::detected;
    result.beatGrid.bpm = 128.0;
    result.beatGrid.confidence = 0.9;
    result.beatGrid.beatTimesMs.addArray ({ 0, 469, 938, 1406 });
    result.beatGrid.downbeatFlags.addArray ({ true, false, false, false });

    result.waveformSamplesPerPoint = 1024;
    result.waveformNumChannels = 2;
    result.waveformSampleRate = 44100;
    result.waveformTotalSamples = 4096;
    result.waveformPeaks = juce::MemoryBlock ("jatm-fake", 10);

    return result;
}

// Processa a fila de mensagens ate `predicate` ser verdadeiro ou `timeoutMs`
// passar. O callback do AnalysisService chega por MessageManager::callAsync,
// que so e entregue se o message loop correr.
template <typename Predicate>
bool pumpUntil (Predicate predicate, int timeoutMs = 5000)
{
    const auto deadline = std::chrono::steady_clock::now()
                              + std::chrono::milliseconds (timeoutMs);

    while (! predicate())
    {
        if (std::chrono::steady_clock::now() >= deadline)
            return false;

        juce::MessageManager::getInstance()->runDispatchLoopUntil (5);
    }

    return true;
}
} // namespace

//==============================================================================
TEST_CASE ("AnalysisService: o callback chega na message thread", "[analysis]")
{
    const auto dbFile = tempDbFile ("djdeck_analysis_service_callback.sqlite");
    const auto audioFile = tempAudioFile ("djdeck_analysis_service_callback.wav");

    LibraryDatabase db;
    REQUIRE (db.open (dbFile));

    const auto trackId = insertTrack (db, audioFile);
    REQUIRE (trackId > 0);

    AnalysisService service (dbFile);

    std::atomic<bool> callbackReceived { false };
    std::atomic<bool> callbackOnMessageThread { false };
    juce::int64 receivedTrackId = -1;

    service.setCompletionCallback ([&] (const AnalysisResult& result)
    {
        callbackOnMessageThread.store (
            juce::MessageManager::getInstance()->isThisTheMessageThread());
        receivedTrackId = result.trackId;
        callbackReceived.store (true);
    });

    // Duble do pipeline: devolve um resultado sintetico sem decodificar nada.
    service.setPipelineForTest ([&] (juce::int64 id, const juce::File& file,
                                      const juce::String&, const std::atomic<bool>&)
    {
        return syntheticResult (id, file);
    });

    REQUIRE (service.submit (trackId, audioFile, audioFile.getFullPathName()));

    REQUIRE (pumpUntil ([&] { return callbackReceived.load(); }));
    REQUIRE (callbackOnMessageThread.load());
    REQUIRE (receivedTrackId == trackId);

    db.close();
    audioFile.deleteFile();
    dbFile.deleteFile();
}

//==============================================================================
TEST_CASE ("AnalysisService: a primeira faixa inicia e a segunda espera", "[analysis]")
{
    const auto dbFile = tempDbFile ("djdeck_analysis_service_queue.sqlite");

    LibraryDatabase db;
    REQUIRE (db.open (dbFile));

    // Duas faixas ficticias, com ficheiros diferentes.
    const auto audio1 = tempAudioFile ("djdeck_analysis_service_queue1.wav");
    const auto audio2 = tempAudioFile ("djdeck_analysis_service_queue2.wav");

    const auto trackId1 = insertTrack (db, audio1);
    const auto trackId2 = insertTrack (db, audio2);
    REQUIRE (trackId1 > 0);
    REQUIRE (trackId2 > 0);

    AnalysisService service (dbFile);

    std::mutex mutex;
    std::vector<juce::int64> startedOrder;
    std::atomic<int> concurrentJobs { 0 };
    std::atomic<int> maxConcurrentJobs { 0 };

    service.setPipelineForTest ([&] (juce::int64 id, const juce::File& file,
                                      const juce::String&, const std::atomic<bool>&)
    {
        // Regista a entrada no job e mede a concorrencia: com UMA worker
        // nunca pode haver dois jobs a correr ao mesmo tempo.
        const int current = ++concurrentJobs;
        maxConcurrentJobs.store (juce::jmax (maxConcurrentJobs.load(), current));

        {
            const std::lock_guard<std::mutex> lock (mutex);
            startedOrder.push_back (id);
        }

        // O primeiro job segura a worker para o segundo ter de esperar.
        juce::Thread::sleep (80);

        concurrentJobs--;
        return syntheticResult (id, file);
    });

    std::atomic<int> callbacks { 0 };
    service.setCompletionCallback ([&] (const AnalysisResult&) { ++callbacks; });

    REQUIRE (service.submit (trackId1, audio1, audio1.getFullPathName()));
    REQUIRE (service.submit (trackId2, audio2, audio2.getFullPathName()));

    REQUIRE (pumpUntil ([&] { return callbacks.load() == 2; }));

    // A ordem de inicio e FIFO: a primeira submetida comeca primeiro.
    {
        const std::lock_guard<std::mutex> lock (mutex);
        REQUIRE (startedOrder.size() == 2);
        REQUIRE (startedOrder[0] == trackId1);
        REQUIRE (startedOrder[1] == trackId2);
    }

    // UMA worker: nunca dois jobs em paralelo.
    REQUIRE (maxConcurrentJobs.load() == 1);

    db.close();
    audio1.deleteFile();
    audio2.deleteFile();
    dbFile.deleteFile();
}

//==============================================================================
TEST_CASE ("AnalysisService: o resultado e persistido numa transacao", "[analysis]")
{
    const auto dbFile = tempDbFile ("djdeck_analysis_service_persist.sqlite");
    const auto audioFile = tempAudioFile ("djdeck_analysis_service_persist.wav");

    LibraryDatabase db;
    REQUIRE (db.open (dbFile));

    const auto trackId = insertTrack (db, audioFile);
    REQUIRE (trackId > 0);

    AnalysisService service (dbFile);

    service.setPipelineForTest ([&] (juce::int64 id, const juce::File& file,
                                      const juce::String&, const std::atomic<bool>&)
    {
        return syntheticResult (id, file);
    });

    std::atomic<bool> callbackReceived { false };
    service.setCompletionCallback ([&] (const AnalysisResult&) { callbackReceived.store (true); });

    REQUIRE (service.submit (trackId, audioFile, audioFile.getFullPathName()));
    REQUIRE (pumpUntil ([&] { return callbackReceived.load(); }));

    // A GUI le o MESMO ficheiro de banco: a transacao do worker tem de estar
    // visivel depois do COMMIT.
    const auto tracks = db.loadTracks();
    REQUIRE (tracks.size() == 1);
    REQUIRE (tracks[0].trackId == trackId);
    REQUIRE (tracks[0].analysisStatus == "done");
    REQUIRE (tracks[0].bpm == 128.0);

    // analysis_results, beat_grids e waveform_levels foram gravados juntos.
    AnalysisResult persisted;
    REQUIRE (db.loadAnalysisResult (trackId, persisted));
    REQUIRE (persisted.bpm == 128.0);
    REQUIRE (persisted.bpmSource == "beat_this_ml");
    REQUIRE (persisted.keyCamelot == "8B");

    BeatGrid detected;
    BeatGrid active;
    REQUIRE (db.loadBeatGrids (trackId, detected, active));
    REQUIRE (detected.isValid());
    REQUIRE (detected.bpm == 128.0);

    db.close();
    audioFile.deleteFile();
    dbFile.deleteFile();
}

//==============================================================================
TEST_CASE ("AnalysisService: um job falhado nao persiste blobs parciais", "[analysis]")
{
    const auto dbFile = tempDbFile ("djdeck_analysis_service_failed.sqlite");
    const auto audioFile = tempAudioFile ("djdeck_analysis_service_failed.wav");

    LibraryDatabase db;
    REQUIRE (db.open (dbFile));

    const auto trackId = insertTrack (db, audioFile);
    REQUIRE (trackId > 0);

    AnalysisService service (dbFile);

    service.setPipelineForTest ([&] (juce::int64, const juce::File&, const juce::String&,
                                      const std::atomic<bool>&)
    {
        AnalysisResult result;
        result.trackId = trackId;
        result.error = "falha sintetica do pipeline";
        result.bpm = 128.0;
        result.waveformPeaks = juce::MemoryBlock ("jatm-fake", 10);
        return result;
    });

    std::atomic<bool> callbackReceived { false };
    service.setCompletionCallback ([&] (const AnalysisResult&) { callbackReceived.store (true); });

    REQUIRE (service.submit (trackId, audioFile, audioFile.getFullPathName()));
    REQUIRE (pumpUntil ([&] { return callbackReceived.load(); }));

    // O status passa a 'failed' e NAO foi gravado nenhum analysis_result.
    const auto tracks = db.loadTracks();
    REQUIRE (tracks.size() == 1);
    REQUIRE (tracks[0].analysisStatus == "failed");

    AnalysisResult persisted;
    REQUIRE_FALSE (db.loadAnalysisResult (trackId, persisted));

    db.close();
    audioFile.deleteFile();
    dbFile.deleteFile();
}

//==============================================================================
// A GUI precisa distinguir "na fila" de "a analisar" para animar a coluna
// de BPM. A worker marca 'analyzing' ANTES de entrar no pipeline; o teste
// segura o duble ate a GUI conseguir ler o status interm-diario.
TEST_CASE ("AnalysisService: a faixa fica 'analyzing' enquanto o job corre", "[analysis]")
{
    const auto dbFile = tempDbFile ("djdeck_analysis_service_analyzing.sqlite");
    const auto audioFile = tempAudioFile ("djdeck_analysis_service_analyzing.wav");

    LibraryDatabase db;
    REQUIRE (db.open (dbFile));
    const auto trackId = insertTrack (db, audioFile);
    REQUIRE (trackId > 0);

    AnalysisService service (dbFile);
    std::atomic<bool> insidePipeline { false };
    std::atomic<bool> releasePipeline { false };
    std::atomic<bool> callbackReceived { false };

    service.setPipelineForTest ([&] (juce::int64 id, const juce::File& file,
                                      const juce::String&, const std::atomic<bool>&)
    {
        insidePipeline.store (true);
        while (! releasePipeline.load())
            std::this_thread::sleep_for (std::chrono::milliseconds (5));
        return syntheticResult (id, file);
    });
    service.setCompletionCallback ([&] (const AnalysisResult&) { callbackReceived.store (true); });

    REQUIRE (service.submit (trackId, audioFile, audioFile.getFullPathName()));
    REQUIRE (pumpUntil ([&] { return insidePipeline.load(); }));

    juce::String statusDurante;
    REQUIRE (pumpUntil ([&]
    {
        const auto tracks = db.loadTracks();
        if (tracks.size() != 1)
            return false;
        statusDurante = tracks[0].analysisStatus;
        return statusDurante == "analyzing";
    }));

    std::fprintf (stderr, "[AnalysisService] status durante a analise = \"%s\" (esperado: analyzing)\n",
                  statusDurante.toRawUTF8());

    releasePipeline.store (true);
    REQUIRE (pumpUntil ([&] { return callbackReceived.load(); }));

    const auto tracks = db.loadTracks();
    REQUIRE (tracks.size() == 1);
    REQUIRE (tracks[0].analysisStatus == "done");

    db.close();
    audioFile.deleteFile();
    dbFile.deleteFile();
}

//==============================================================================
TEST_CASE ("AnalysisService: submit recusa um trackId invalido", "[analysis]")
{
    const auto dbFile = tempDbFile ("djdeck_analysis_service_invalid.sqlite");
    const auto audioFile = tempAudioFile ("djdeck_analysis_service_invalid.wav");

    AnalysisService service (dbFile);

    REQUIRE_FALSE (service.submit (-1, audioFile, audioFile.getFullPathName()));
    REQUIRE (service.getPendingJobCount() == 0);

    audioFile.deleteFile();
    dbFile.deleteFile();
}

//==============================================================================
// O que fixa este teste: "Verificar novamente" NAO reexecutava o detector.
// `runJobFor` consultava o cache ANTES de correr o pipeline e devolvia o
// resultado persistido, sem qualquer flag de forca. Consequencia real: depois
// de o detector melhorar, o utilizador nao conseguia reanalisar uma faixa que
// ja tivesse sido verificada — so um ficheiro novo, ou um bump de versao,
// escapava ao cache.
//
// O contrato que se fixa:
//   - submeter duas vezes sem forca  -> o pipeline corre UMA vez;
//   - submeter com `force=true`      -> o pipeline volta a correr.
//==============================================================================
TEST_CASE ("AnalysisService: 'Verificar novamente' reexecuta o detector", "[analysis]")
{
    const auto dbFile = tempDbFile ("djdeck_analysis_service_force.sqlite");
    const auto audioFile = tempAudioFile ("djdeck_analysis_service_force.wav");

    LibraryDatabase db;
    REQUIRE (db.open (dbFile));

    const auto trackId = insertTrack (db, audioFile);
    REQUIRE (trackId > 0);

    AnalysisService service (dbFile);

    std::atomic<int> pipelineRuns { 0 };
    service.setPipelineForTest ([&] (juce::int64 id, const juce::File& file,
                                     const juce::String&, const std::atomic<bool>&)
    {
        ++pipelineRuns;
        return syntheticResult (id, file);
    });

    std::atomic<int> callbacks { 0 };
    service.setCompletionCallback ([&] (const AnalysisResult&) { ++callbacks; });

    // 1. Primeira submissao: nao ha cache, o pipeline corre.
    REQUIRE (service.submit (trackId, audioFile, audioFile.getFullPathName()));
    REQUIRE (pumpUntil ([&] { return callbacks.load() == 1; }));
    REQUIRE (pipelineRuns.load() == 1);

    // 2. Segunda submissao SEM forca: o cache e reusado e o detector NAO corre.
    //    (E' exactamente o defeito — o resultado e devolvido do banco.)
    REQUIRE (service.submit (trackId, audioFile, audioFile.getFullPathName()));
    REQUIRE (pumpUntil ([&] { return callbacks.load() == 2; }));
    REQUIRE (pipelineRuns.load() == 1);

    // 3. Terceira submissao COM forca: o detector volta a correr.
    REQUIRE (service.submit (trackId, audioFile, audioFile.getFullPathName(), true));
    REQUIRE (pumpUntil ([&] { return callbacks.load() == 3; }));
    REQUIRE (pipelineRuns.load() == 2);

    db.close();
    audioFile.deleteFile();
    dbFile.deleteFile();
}

//==============================================================================
// ============ A1 (plano de correcoes 2026-12-28, Onda 2): encerramento ======
//
// O destrutor chamava removeAllJobs(true, 5000) e fechava a conexao SEM
// observar o retorno. Dois defeitos:
//   (1) o sinal de saída do JUCE (signalJobShouldExit) não era consultado
//       pelo Job nem pelo pipeline (que só olha para a flag de cancelamento
//       do serviço) — o removeAllJobs não interrompia nada, só esperava;
//   (2) se o timeout expirasse, workerDb.close() fechava a conexão sob um
//       job vivo (uso de conexão fechada).
// A correção posta a flag de cancelamento de todas as faixas ANTES do
// removeAllJobs (o pipeline aborta por bloco), consulta shouldExit() no
// runJob e só fecha a conexão se a drenagem for bem-sucedida.
//==============================================================================
TEST_CASE ("A1: o destrutor cancela o job em curso e drena antes de fechar a base",
           "[analysis][A1-shutdown]")
{
    const auto dbFile = tempDbFile ("djdeck_analysis_service_shutdown.sqlite");
    const auto audioFile = tempAudioFile ("djdeck_analysis_service_shutdown.wav");

    LibraryDatabase db;
    REQUIRE (db.open (dbFile));
    const auto trackId = insertTrack (db, audioFile);
    REQUIRE (trackId > 0);

    std::atomic<bool> jobStarted { false };
    std::atomic<bool> sawCancel { false };
    std::atomic<bool> jobFinished { false };
    std::chrono::steady_clock::time_point t0;

    {
        AnalysisService service (dbFile);

        // Duble longo: corre até 3 s, abortando apenas se o pipeline for
        // cancelado — como o pipeline REAL, que consulta a flag por bloco.
        service.setPipelineForTest ([&] (juce::int64 id, const juce::File&,
                                         const juce::String&, const std::atomic<bool>& shouldCancel)
        {
            jobStarted.store (true);

            const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds (3);
            while (std::chrono::steady_clock::now() < deadline)
            {
                if (shouldCancel.load())
                {
                    sawCancel.store (true);
                    break;
                }
                std::this_thread::sleep_for (std::chrono::milliseconds (5));
            }

            jobFinished.store (true);
            AnalysisResult result;
            result.trackId = id;
            result.cancelled = true;
            result.error = "cancelado";
            return result;
        });

        REQUIRE (service.submit (trackId, audioFile, audioFile.getFullPathName()));
        REQUIRE (pumpUntil ([&] { return jobStarted.load(); }));

        // O destrutor corre AQUI (fim do escopo). Com a correção, a flag
        // de cancelamento é posta antes do removeAllJobs: o duble aborta
        // em ~5 ms e a destruição termina de imediato. Sem a correção, o
        // removeAllJobs esperava os 3 s completos do job (o sinal do JUCE
        // não era observado) — ou pior, fechava a base no timeout.
        t0 = std::chrono::steady_clock::now();
    }

    const auto elapsedMs = std::chrono::duration_cast<std::chrono::milliseconds> (
                               std::chrono::steady_clock::now() - t0).count();

    // Formato ASCII de proposito: a guarda de UTF-8 exige que VALORES e
    // formatos em tests/ sejam ASCII ou explicitamente codificados (os
    // nomes de casos podem levar acentos; os formatos não).
    std::fprintf (stderr, "[A1-shutdown] destruicao do servico: %lld ms\n",
                  static_cast<long long> (elapsedMs));

    REQUIRE (sawCancel.load());          // <- RED: hoje ninguém cancela o job
    REQUIRE (elapsedMs < 1000);          // <- RED: hoje ~3000 ms (drenagem à espera)
    REQUIRE (jobFinished.load());

    // O job terminou o seu último escrito na base (status 'cancelled') COM
    // a conexão ainda aberta — a ordem drenar→fechar observada.
    LibraryDatabase dbAfter;
    REQUIRE (dbAfter.open (dbFile));
    const auto after = dbAfter.loadTracks();
    REQUIRE (after.size() == 1);
    REQUIRE (after[0].analysisStatus == "cancelled");

    db.close();
    audioFile.deleteFile();
    dbFile.deleteFile();
}

TEST_CASE ("A1: job que ignora o cancelamento ainda drena antes do fechamento",
           "[analysis][A1-shutdown]")
{
    const auto dbFile = tempDbFile ("djdeck_analysis_service_shutdown_drain.sqlite");
    const auto audioFile = tempAudioFile ("djdeck_analysis_service_shutdown_drain.wav");

    LibraryDatabase db;
    REQUIRE (db.open (dbFile));
    const auto trackId = insertTrack (db, audioFile);
    REQUIRE (trackId > 0);

    std::atomic<bool> jobStarted { false };
    std::atomic<bool> jobFinished { false };

    {
        AnalysisService service (dbFile);

        // Duble que corre ~300 ms IGNORENDO a flag: o removeAllJobs tem de
        // esperar o job terminar (drenar) antes de workerDb.close() — e o
        // job tem de conseguir escrever o resultado na base nesse intervalo.
        service.setPipelineForTest ([&] (juce::int64 id, const juce::File& file,
                                         const juce::String&, const std::atomic<bool>&)
        {
            jobStarted.store (true);
            std::this_thread::sleep_for (std::chrono::milliseconds (300));
            jobFinished.store (true);
            return syntheticResult (id, file);
        });

        REQUIRE (service.submit (trackId, audioFile, audioFile.getFullPathName()));
        REQUIRE (pumpUntil ([&] { return jobStarted.load(); }));
    }   // destrutor: drena os ~300 ms restantes e só então fecha a base

    REQUIRE (jobFinished.load());

    // O job completou o seu escrito na base com a conexão aberta: o
    // encerramento não pode ter fechado a base sob um job vivo.
    LibraryDatabase dbAfter;
    REQUIRE (dbAfter.open (dbFile));
    const auto after = dbAfter.loadTracks();
    REQUIRE (after.size() == 1);
    REQUIRE (after[0].analysisStatus == "done");

    db.close();
    audioFile.deleteFile();
    dbFile.deleteFile();
}

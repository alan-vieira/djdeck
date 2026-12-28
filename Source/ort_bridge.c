#include "ort_bridge.h"

#include <onnxruntime_c_api.h>

#include <string.h>

struct OrtBridgeSession
{
    OrtEnv* env;
    OrtSession* session;
    OrtSessionOptions* sessionOptions;
    OrtAllocator* allocator;
    const OrtApi* api;

    int inputCount;
    int outputCount;
    char inputName[128];
    char outputBeatName[128];
    char outputDownbeatName[128];
};

static const OrtApi* bridge_get_api (void)
{
    const OrtApiBase* base = OrtGetApiBase ();
    return base->GetApi (ORT_API_VERSION);
}

static void bridge_release_status (const OrtApi* api, OrtStatus* status)
{
    if (status != NULL)
        api->ReleaseStatus (status);
}

static int bridge_read_name (const OrtApi* api, OrtSession* session,
                             OrtAllocator* allocator, int index,
                             int isInput, char* out, size_t outSize)
{
    char* value = NULL;
    OrtStatus* st;
    if (isInput)
        st = api->SessionGetInputName (session, (size_t) index, allocator, &value);
    else
        st = api->SessionGetOutputName (session, (size_t) index, allocator, &value);
    if (st != NULL)
    {
        api->ReleaseStatus (st);
        return 0;
    }
    if (value == NULL)
        return 0;
    size_t len = strlen (value);
    if (len >= outSize)
        len = outSize - 1;
    memcpy (out, value, len);
    out[len] = '\0';
    api->AllocatorFree (allocator, value);
    return 1;
}

static int bridge_tensor_rank_and_dims (const OrtApi* api, OrtSession* session,
                                        int index, int isInput,
                                        int* rank, int64_t* dims, size_t maxDims)
{
    OrtTypeInfo* typeInfo = NULL;
    OrtTensorTypeAndShapeInfo* shapeInfo = NULL;
    size_t count = 0;
    OrtStatus* st;

    if (isInput)
        st = api->SessionGetInputTypeInfo (session, (size_t) index, &typeInfo);
    else
        st = api->SessionGetOutputTypeInfo (session, (size_t) index, &typeInfo);
    if (st != NULL || typeInfo == NULL)
    {
        if (st != NULL) api->ReleaseStatus (st);
        return 0;
    }

    st = api->CastTypeInfoToTensorInfo (typeInfo, &shapeInfo);
    if (st != NULL || shapeInfo == NULL)
    {
        if (st != NULL) api->ReleaseStatus (st);
        api->ReleaseTypeInfo (typeInfo);
        return 0;
    }

    st = api->GetDimensionsCount (shapeInfo, &count);
    if (st != NULL || count > maxDims)
    {
        api->ReleaseTypeInfo (typeInfo);
        if (st != NULL) api->ReleaseStatus (st);
        return 0;
    }

    st = api->GetDimensions (shapeInfo, dims, count);
    // shapeInfo e typeInfo referenciam o mesmo objeto subjacente na ORT 1.32.0;
    // liberar apenas o typeInfo e suficiente (liberar ambos e double-free).
    api->ReleaseTypeInfo (typeInfo);
    if (st != NULL)
        return 0;

    *rank = (int) count;
    return 1;
}

OrtBridgeSessionH ort_bridge_create_session (const wchar_t* modelPath)
{
    const OrtApi* api = bridge_get_api ();
    OrtBridgeSessionH h = (OrtBridgeSessionH) calloc (1, sizeof (struct OrtBridgeSession));
    if (h == NULL)
        return NULL;

    OrtStatus* st = NULL;
    OrtSessionOptions* so = NULL;

    st = api->CreateEnv (ORT_LOGGING_LEVEL_WARNING, "djdeck", &h->env);
    if (st != NULL) { api->ReleaseStatus (st); goto fail; }

    st = api->CreateSessionOptions (&so);
    if (st != NULL) { api->ReleaseStatus (st); goto fail; }
    h->sessionOptions = so;

    api->SetIntraOpNumThreads (so, 1);   // inferencia determinista
    api->SetInterOpNumThreads (so, 1);
    api->SetSessionGraphOptimizationLevel (so, ORT_ENABLE_ALL);   // otimizacao de grafo completa via API (ORT_ENABLE_ALL e enum, nao macro)

    st = api->CreateSession (h->env, (const ORTCHAR_T*) modelPath, so, &h->session);
    if (st != NULL) { api->ReleaseStatus (st); goto fail; }

    st = api->GetAllocatorWithDefaultOptions (&h->allocator);
    if (st != NULL) { api->ReleaseStatus (st); goto fail; }

    h->api = api;
    h->inputCount = 0;
    h->outputCount = 0;
    h->inputName[0] = '\0';
    h->outputBeatName[0] = '\0';
    h->outputDownbeatName[0] = '\0';

    bridge_read_name (api, h->session, h->allocator, 0, 1,
                      h->inputName, sizeof (h->inputName));
    bridge_read_name (api, h->session, h->allocator, 0, 0,
                      h->outputBeatName, sizeof (h->outputBeatName));
    bridge_read_name (api, h->session, h->allocator, 1, 0,
                      h->outputDownbeatName, sizeof (h->outputDownbeatName));

    // Conta entradas/saidas.
    {
        size_t n = 0;
        api->SessionGetInputCount (h->session, &n);
        h->inputCount = (int) n;
        n = 0;
        api->SessionGetOutputCount (h->session, &n);
        h->outputCount = (int) n;
    }

    return h;

fail:
    if (h->session != NULL) api->ReleaseSession (h->session);
    if (h->sessionOptions != NULL) api->ReleaseSessionOptions (h->sessionOptions);
    if (h->env != NULL) api->ReleaseEnv (h->env);
    free (h);
    return NULL;
}

void ort_bridge_release_session (OrtBridgeSessionH h)
{
    if (h == NULL)
        return;
    const OrtApi* api = h->api;
    if (h->session != NULL) api->ReleaseSession (h->session);
    if (h->sessionOptions != NULL) api->ReleaseSessionOptions (h->sessionOptions);
    if (h->env != NULL) api->ReleaseEnv (h->env);
    free (h);
}

int ort_bridge_validate_signature (
    OrtBridgeSessionH h,
    const char* expectedInputName,
    const int64_t* expectedInputShape, int expectedInputShapeLen,
    const char* expectedOutputBeatName,
    const char* expectedOutputDownbeatName)
{
    if (h == NULL || h->api == NULL || h->session == NULL)
        return 0;

    const OrtApi* api = h->api;

    if (h->inputCount != 1 || h->outputCount != 2)
        return 0;
    if (expectedInputName == NULL || expectedOutputBeatName == NULL
        || expectedOutputDownbeatName == NULL)
        return 0;

    // Nomes devem bater com o declarado no manifesto.
    if (strcmp (h->inputName, expectedInputName) != 0)
        return 0;
    if (strcmp (h->outputBeatName, expectedOutputBeatName) != 0)
        return 0;
    if (strcmp (h->outputDownbeatName, expectedOutputDownbeatName) != 0)
        return 0;

    int rank = 0;
    int64_t dims[8] = { 0 };

    // Entrada: rank e dimensoes estaticas batem com o manifesto (dimensoes -1
    // sao dinamicas e nao sao comparadas).
    if (! bridge_tensor_rank_and_dims (api, h->session, 0, 1, &rank, dims, 8))
        return 0;
    if (rank != expectedInputShapeLen)
        return 0;
    for (int i = 0; i < rank; ++i)
    {
        if (expectedInputShape[i] != -1 && dims[i] != expectedInputShape[i])
            return 0;
    }

    // Saidas: rank 2 (tempo e lotes dinamicos).
    if (! bridge_tensor_rank_and_dims (api, h->session, 0, 0, &rank, dims, 8))
        return 0;
    if (rank != 2)
        return 0;
    if (! bridge_tensor_rank_and_dims (api, h->session, 1, 0, &rank, dims, 8))
        return 0;
    if (rank != 2)
        return 0;

    return 1;
}

//==============================================================================
// D7 (plano de correcoes 2026-12-28, Onda 3): valida o tensor REAL de uma
// saida ANTES da copia. Exige FLOAT; se expectedRank >= 0, tambem exige
// rank e dimensoes iguais as esperadas (dim esperada -1 = qualquer); se
// expectedElementCount > 0, tambem exige a contagem total de elementos.
//
// Sem isto, um modelo substituido com forma de saida errada (ex.: [1,1] no
// lugar de [1,T]) faz o memcpy das funcoes run ler totalChunk/numClasses
// floats de um tensor menor — leitura fora do limite devolvida como se
// fosse a inferencia. A validacao so ve o que o Run DEVOLVEU; os nomes e
// o rank estatico ja sao cobertos por validate_signature.
static int bridge_validate_output_tensor (const OrtApi* api, const OrtValue* value,
                                          int expectedRank, const int64_t* expectedDims,
                                          size_t expectedElementCount)
{
    OrtTensorTypeAndShapeInfo* info = NULL;
    OrtStatus* st;
    ONNXTensorElementDataType elementType = (ONNXTensorElementDataType) 0;
    int ok = 0;

    if (api == NULL || value == NULL)
        return 0;

    st = api->GetTensorTypeAndShape (value, &info);
    if (st != NULL || info == NULL)
    {
        if (st != NULL)
            api->ReleaseStatus (st);
        return 0;
    }

    st = api->GetTensorElementType (info, &elementType);
    if (st == NULL && elementType == ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT)
    {
        size_t rank = 0;
        st = api->GetDimensionsCount (info, &rank);

        if (st == NULL)
        {
            ok = 1;

            if (expectedRank >= 0)
            {
                if ((int64_t) rank != (int64_t) expectedRank || rank > 8)
                {
                    ok = 0;
                }
                else
                {
                    int64_t dims[8] = { 0 };
                    st = api->GetDimensions (info, dims, rank);
                    if (st != NULL)
                        ok = 0;
                    else if (expectedDims != NULL)
                    {
                        for (size_t i = 0; i < rank; ++i)
                        {
                            if (expectedDims[i] != -1 && dims[i] != expectedDims[i])
                            {
                                ok = 0;
                                break;
                            }
                        }
                    }
                }
            }

            if (ok && expectedElementCount > 0)
            {
                size_t elements = 0;
                st = api->GetTensorShapeElementCount (info, &elements);
                if (st != NULL || elements != expectedElementCount)
                    ok = 0;
            }
        }
    }

    api->ReleaseTensorTypeAndShapeInfo (info);
    return ok;
}

int ort_bridge_run_chunk (OrtBridgeSessionH h,
                          const float* input, int totalChunk,
                          float* beatOut, float* downbeatOut)
{
    if (h == NULL || h->api == NULL || h->session == NULL)
        return -1;

    const OrtApi* api = h->api;
    OrtStatus* st = NULL;
    OrtValue* inputValue = NULL;
    OrtValue* outputs[2] = { NULL, NULL };

    int64_t shape[3] = { 1, (int64_t) totalChunk, 128 };

    // Cria o tensor de entrada (ORT aloca o buffer; copiamos os dados para ele).
    st = api->CreateTensorAsOrtValue (h->allocator, shape, 3,
                                      ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT,
                                      &inputValue);
    if (st != NULL) { api->ReleaseStatus (st); return -1; }

    float* tensorData = NULL;
    st = api->GetTensorMutableData (inputValue, (void**) &tensorData);
    if (st != NULL) { api->ReleaseStatus (st); api->ReleaseValue (inputValue); return -1; }
    memcpy (tensorData, input, (size_t) totalChunk * 128 * sizeof (float));

    // ORT C API contrato: o caminho do modelo e wide (ORTCHAR_T) em
    // CreateSession, mas os nomes de entrada/saida em Run sao char* estreito
    // (UTF-8). Nao converte os nomes para wide: passalos diretamente, caso
    // contrario o ORT interpreta wchar_t como char e devolve ORT code 6
    // (bad allocation) no Run.
    const char* inputNames[1] = { h->inputName };
    const char* outputNames[2] = { h->outputBeatName, h->outputDownbeatName };
    OrtValue* inputs[1] = { inputValue };

    st = api->Run (h->session, NULL, inputNames, inputs, 1,
                   outputNames, (size_t) 2, outputs);
    if (st != NULL) { api->ReleaseStatus (st); api->ReleaseValue (inputValue); return -1; }

    // D7: o tensor REAL de cada saida tem de ser FLOAT [1, totalChunk].
    // Um modelo substituido com outra forma (ex.: [1,1]) fazia o memcpy
    // abaixo ler totalChunk floats de um tensor menor (OOB). A divergencia
    // recusa a inferencia — o detector trata o erro com o fallback DSP.
    {
        const int64_t expectedChunkShape[2] = { 1, (int64_t) totalChunk };
        const int beatOk =
            bridge_validate_output_tensor (api, outputs[0], 2, expectedChunkShape, 0);
        const int downbeatOk =
            bridge_validate_output_tensor (api, outputs[1], 2, expectedChunkShape, 0);

        if (! beatOk || ! downbeatOk)
        {
            api->ReleaseValue (inputValue);
            api->ReleaseValue (outputs[0]);
            api->ReleaseValue (outputs[1]);
            return -1;
        }
    }

    float* beatData = NULL;
    float* downbeatData = NULL;
    st = api->GetTensorMutableData (outputs[0], (void**) &beatData);
    if (st != NULL) { api->ReleaseStatus (st); api->ReleaseValue (inputValue); api->ReleaseValue (outputs[0]); api->ReleaseValue (outputs[1]); return -1; }
    st = api->GetTensorMutableData (outputs[1], (void**) &downbeatData);
    if (st != NULL) { api->ReleaseStatus (st); api->ReleaseValue (inputValue); api->ReleaseValue (outputs[0]); api->ReleaseValue (outputs[1]); return -1; }

    memcpy (beatOut, beatData, (size_t) totalChunk * sizeof (float));
    memcpy (downbeatOut, downbeatData, (size_t) totalChunk * sizeof (float));

    api->ReleaseValue (inputValue);
    api->ReleaseValue (outputs[0]);
    api->ReleaseValue (outputs[1]);
    return 0;
}

//==============================================================================
// KeyNet: executa uma inferencia sobre um espectrograma CQT [1,1,nBins,nFrames]
// e devolve os numClasses logitos.
int ort_bridge_run_key (OrtBridgeSessionH h,
                        const float* input, int nBins, int nFrames,
                        float* logitsOut, int numClasses)
{
    if (h == NULL || h->api == NULL || h->session == NULL)
        return -1;

    const OrtApi* api = h->api;
    OrtStatus* st = NULL;
    OrtValue* inputValue = NULL;
    OrtValue* outputs[1] = { NULL };

    int64_t shape[4] = { 1, 1, (int64_t) nBins, (int64_t) nFrames };

    st = api->CreateTensorAsOrtValue (h->allocator, shape, 4,
                                      ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT,
                                      &inputValue);
    if (st != NULL) { api->ReleaseStatus (st); return -1; }

    float* tensorData = NULL;
    st = api->GetTensorMutableData (inputValue, (void**) &tensorData);
    if (st != NULL) { api->ReleaseStatus (st); api->ReleaseValue (inputValue); return -1; }
    memcpy (tensorData, input, (size_t) nBins * nFrames * sizeof (float));

    const char* inputNames[1] = { h->inputName };
    const char* outputNames[2] = { h->outputBeatName, h->outputDownbeatName };
    OrtValue* inputs[1] = { inputValue };

    st = api->Run (h->session, NULL, inputNames, inputs, 1,
                   outputNames, (size_t) 1, outputs);
    if (st != NULL) { api->ReleaseStatus (st); api->ReleaseValue (inputValue); return -1; }

    // D7: o tensor REAL da saida tem de ser FLOAT com numClasses elementos
    // (forma [1, numClasses] no modelo canonico; a contagem e o contrato
    // da copia abaixo). Um modelo substituido com outra contagem fazia o
    // memcpy ler numClasses floats de um tensor menor (OOB). A divergencia
    // recusa a inferencia — o chamador trata o erro (fallback DSP).
    if (! bridge_validate_output_tensor (api, outputs[0], -1, NULL,
                                         (size_t) numClasses))
    {
        api->ReleaseValue (inputValue);
        api->ReleaseValue (outputs[0]);
        return -1;
    }

    float* logitsData = NULL;
    st = api->GetTensorMutableData (outputs[0], (void**) &logitsData);
    if (st != NULL) { api->ReleaseStatus (st); api->ReleaseValue (inputValue); api->ReleaseValue (outputs[0]); return -1; }

    memcpy (logitsOut, logitsData, (size_t) numClasses * sizeof (float));

    api->ReleaseValue (inputValue);
    api->ReleaseValue (outputs[0]);
    return 0;
}

//==============================================================================
// Valida a assinatura tensor do KeyNet: 1 entrada "cqt" e 1 saida "logits".
int ort_bridge_validate_key_signature (OrtBridgeSessionH h)
{
    if (h == NULL || h->api == NULL || h->session == NULL)
        return 0;

    if (h->inputCount != 1 || h->outputCount != 1)
        return 0;

    if (strcmp (h->inputName, "cqt") != 0)
        return 0;
    if (strcmp (h->outputBeatName, "logits") != 0)
        return 0;

    return 1;
}

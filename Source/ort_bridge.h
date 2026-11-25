#pragma once

// Ponte opaco para a sessao ONNX Runtime (ambiente + sessao + alocador).
// Implementado em ort_bridge.c (compilado como C, porque os cabeçalhos C da
// ONNX Runtime nao analisam como C++ no MSVC por causa de noexcept em
// typedefs de ponteiro de funcao).
#include <stdint.h>   // int64_t (usado na assinatura de validate_signature)

struct OrtBridgeSession;
typedef struct OrtBridgeSession* OrtBridgeSessionH;

#ifdef __cplusplus
extern "C" {
#endif

// Cria ambiente, opcoes de sessao e carrega o modelo. Retorna NULL em falha.
OrtBridgeSessionH ort_bridge_create_session (const void* modelPath);
void ort_bridge_release_session (OrtBridgeSessionH h);

// Valida a assinatura tensor da sessao:
// exatamente 1 entrada e 2 saidas cujos nomes/rank/dimensoes batem com o
// esperado (declarado no manifesto). Retorna 1 se valida, 0 caso contrario.
int ort_bridge_validate_signature (
    OrtBridgeSessionH h,
    const char* expectedInputName,
    const int64_t* expectedInputShape, int expectedInputShapeLen,
    const char* expectedOutputBeatName,
    const char* expectedOutputDownbeatName);

// Executa um chunk: input tem totalChunk*128 floats (layout [1,totalChunk,128]).
// Preenche beatOut/downbeatOut (cada um com totalChunk floats). Retorna 0 em sucesso.
int ort_bridge_run_chunk (OrtBridgeSessionH h,
                          const float* input, int totalChunk,
                          float* beatOut, float* downbeatOut);

// Executa o KeyNet: input tem layout [1, 1, nBins, nFrames] (espectrograma
// CQT log-magnitude) e produz numClasses logitos em logitsOut.
// Retorna 0 em sucesso.
int ort_bridge_run_key (OrtBridgeSessionH h,
                        const float* input, int nBins, int nFrames,
                        float* logitsOut, int numClasses);

// Valida a assinatura tensor do KeyNet: exatamente 1 entrada chamada "cqt"
// e 1 saida chamada "logits". Retorna 1 se valida, 0 caso contrario.
int ort_bridge_validate_key_signature (OrtBridgeSessionH h);

#ifdef __cplusplus
}
#endif

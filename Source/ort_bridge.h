#pragma once

// Ponte opaco para a sessao ONNX Runtime (ambiente + sessao + alocador).
// Implementado em ort_bridge.c (compilado como C, porque os cabeçalhos C da
// ONNX Runtime nao analisam como C++ no MSVC por causa de noexcept em
// typedefs de ponteiro de funcao).
struct OrtBridgeSession;
typedef struct OrtBridgeSession* OrtBridgeSessionH;

#ifdef __cplusplus
extern "C" {
#endif

// Cria ambiente, opcoes de sessao e carrega o modelo. Retorna NULL em falha.
OrtBridgeSessionH ort_bridge_create_session (const void* modelPath);
void ort_bridge_release_session (OrtBridgeSessionH h);

// Valida a assinatura tensor da sessao:
// exatamente 1 entrada "input_spectrogram" [1,-1,128] e 2 saidas "beat"/"downbeat" rank 2.
// Retorna 1 se valida, 0 caso contrario.
int ort_bridge_validate_signature (OrtBridgeSessionH h);

// Executa um chunk: input tem totalChunk*128 floats (layout [1,totalChunk,128]).
// Preenche beatOut/downbeatOut (cada um com totalChunk floats). Retorna 0 em sucesso.
int ort_bridge_run_chunk (OrtBridgeSessionH h,
                          const float* input, int totalChunk,
                          float* beatOut, float* downbeatOut);

#ifdef __cplusplus
}
#endif

#pragma once

#include <juce_core/juce_core.h>

//==============================================================================
// SHA-256 de um ficheiro usando a API Windows CNG BCrypt (sem dependencias
// criptograficas adicionais no projeto).
//
// Produz hash hex lowercase de 64 caracteres sobre os bytes brutos do ficheiro,
// lidos em blocos de 64 KiB. Em plataformas nao suportadas falha claramente
// (retorna false), sem fallback criptografico fraco.
class FileHash
{
public:
    // SHA-256 streaming dos bytes do arquivo, lowercase hex (64 chars).
    // Retorna false em falha (plataforma nao suportada, erro de leitura, etc.).
    static bool sha256File (const juce::File& file, juce::String& hexOut);

    // Mesmo que sha256File (file, hexOut), mas lendo o ficheiro em blocos de
    // `blockSize` bytes. Usado para verificar que o digest e independente do
    // tamanho de bloco (invariancia de leitura por pedacos). O tamanho
    // padrao e 64 KiB, igual à assinatura obrigatoria.
    static bool sha256File (const juce::File& file, juce::String& hexOut, int blockSize);

private:
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FileHash)
};

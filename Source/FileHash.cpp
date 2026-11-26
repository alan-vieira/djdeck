#include "FileHash.h"

#include <juce_core/juce_core.h>

#if defined(JUCE_WINDOWS) && defined(_M_X64)
#include <windows.h>
#include <bcrypt.h>
#pragma comment (lib, "bcrypt.lib")
#endif

#include <cstring>
#include <memory>

//==============================================================================
bool FileHash::sha256File (const juce::File& file, juce::String& hexOut, int blockSize)
{
#if ! (defined(JUCE_WINDOWS) && defined(_M_X64))
    return false;
#endif

    BCRYPT_ALG_HANDLE hAlg = NULL;
    BCRYPT_HASH_HANDLE hHash = NULL;
    PBYTE pbBlob = NULL;
    PBYTE pbHash = NULL;
    DWORD cbBlob = 0, cbHash = 0, cbData = 0;
    bool ok = false;

    if (BCryptOpenAlgorithmProvider (&hAlg, BCRYPT_SHA256_ALGORITHM, NULL, 0) != 0)
        return false;
    if (BCryptGetProperty (hAlg, BCRYPT_OBJECT_LENGTH, (PBYTE)&cbBlob,
                           sizeof (cbBlob), &cbData, 0) != 0)
    {
        BCryptCloseAlgorithmProvider (hAlg, 0);
        return false;
    }
    pbBlob = (PBYTE) HeapAlloc (GetProcessHeap (), 0, cbBlob);
    if (pbBlob == NULL)
    {
        BCryptCloseAlgorithmProvider (hAlg, 0);
        return false;
    }
    if (BCryptCreateHash (hAlg, &hHash, pbBlob, cbBlob, NULL, 0, 0) != 0)
    {
        HeapFree (GetProcessHeap (), 0, pbBlob);
        BCryptCloseAlgorithmProvider (hAlg, 0);
        return false;
    }
    if (BCryptGetProperty (hAlg, BCRYPT_HASH_LENGTH, (PBYTE)&cbHash,
                           sizeof (cbHash), &cbData, 0) != 0)
    {
        BCryptDestroyHash (hHash);
        HeapFree (GetProcessHeap (), 0, pbBlob);
        BCryptCloseAlgorithmProvider (hAlg, 0);
        return false;
    }
    pbHash = (PBYTE) HeapAlloc (GetProcessHeap (), 0, cbHash);
    if (pbHash == NULL)
    {
        BCryptDestroyHash (hHash);
        HeapFree (GetProcessHeap (), 0, pbBlob);
        BCryptCloseAlgorithmProvider (hAlg, 0);
        return false;
    }

    std::unique_ptr<juce::InputStream> stream (file.createInputStream());
    if (stream == nullptr)
    {
        HeapFree (GetProcessHeap (), 0, pbHash);
        HeapFree (GetProcessHeap (), 0, pbBlob);
        BCryptDestroyHash (hHash);
        BCryptCloseAlgorithmProvider (hAlg, 0);
        return false;
    }

    // Leitura em blocos de `blockSize` bytes (padrao 64 KiB).
    const int effectiveBlockSize = blockSize > 0 ? blockSize : 65536;
    juce::MemoryBlock block ((size_t) effectiveBlockSize);
    bool readOk = true;
    while (! stream->isExhausted())
    {
        int n = (int) stream->read (block.getData(), (int) block.getSize());
        if (n <= 0)
        {
            readOk = false;
            break;
        }
        if (BCryptHashData (hHash, (PBYTE) block.getData(), (ULONG) n, 0) != 0)
        {
            readOk = false;
            break;
        }
    }

    if (readOk && BCryptFinishHash (hHash, pbHash, cbHash, 0) == 0)
    {
        juce::String hex;
        for (DWORD i = 0; i < cbHash; ++i)
            hex = hex + juce::String::formatted ("%02x", pbHash[i]);
        hexOut = hex;
        ok = true;
    }

    HeapFree (GetProcessHeap (), 0, pbHash);
    HeapFree (GetProcessHeap (), 0, pbBlob);
    BCryptDestroyHash (hHash);
    BCryptCloseAlgorithmProvider (hAlg, 0);
    return ok;
}

bool FileHash::sha256File (const juce::File& file, juce::String& hexOut)
{
    return sha256File (file, hexOut, 65536);
}

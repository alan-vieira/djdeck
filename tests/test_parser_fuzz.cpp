#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include <juce_core/juce_core.h>

#include <vector>

#include "BeatGrid.h"

using Catch::Approx;

//==============================================================================
// T3 — Fuzz determinístico dos parsers (plano de testes
// .hermes/plans/2026-12-28_202113-test-strategy-djdeck.md).
//
// Alvo: decodeBeatGrid (BLOB DJBG v1) — o parser persistido/externo com mais
// trafego: a LibraryDatabase o descodifica em cada carregamento da biblioteca.
// Sem libFuzzer (nao corre em MSVC) -> fuzz deterministico in-process com
// gerador semeado (semente fixa -> corrida reprodutivel, criterio de aceicao).
//
// Mordida: correr sob ASan (gate T2, arvore Builds_asan):
//   djdeck_tests.exe "[fuzz]"
// Um input malformado que cause OOB/UB faz o ASan abortar (RED); uma corrida
// limpa consolida o gate de regressao (GREEN). O parser JA e' robusto por
// construcao (Cursor com limites + guardas de overflow + isValid final), logo
// o valor principal e' de regressao: qualquer futuro afrouxamento rebenta aqui.
//
// Nota honesta sobre os outros dois parsers do plano:
//  - Manifesto JSON (BeatThisDetector::loadManifest): robusto por inspeccao
//    (checagens de tipo/null/tamanho de array em todos os campos); e' file-based
//    e privado — fuzzialo limpo exigiria uma seam de testabilidade (parse a
//    partir de string), fora do ambito do T3 (que e' teste, nao refactor de
//    producao). Fica um edge teorico registado: readShape faz
//    static_cast<int64_t> de um double sem acantonar NaN/fora-de-Intervalo —
//    input de confianca (manifesto com SHA-256 verificado), por isso nao e'
//    perseguido aqui.
//  - Headers WAV: o djdeck NAO tem parser WAV proprio (o JUCE/TagLib
//    descodificam WAV); nao ha codigo do djdeck para fuzzillar neste eixo.
//==============================================================================

namespace
{
//==============================================================================
// LCG semeado (Numerical Recipes) — determinístico e reprodutível.
struct FuzzRng
{
    juce::uint32 state;
    explicit FuzzRng (juce::uint32 seed) noexcept : state (seed != 0u ? seed : 1u) {}
    juce::uint32 next() noexcept { state = state * 1664525u + 1013904223u; return state; }
    juce::uint32 below (juce::uint32 n) noexcept { return n == 0u ? 0u : next() % n; }
};

//==============================================================================
juce::MemoryBlock toBlock (const std::vector<juce::uint8>& v)
{
    if (v.empty())
        return juce::MemoryBlock();
    return juce::MemoryBlock (v.data(), v.size());
}

// Grade aleatoria que satisfaz BeatGrid::isValid() — para o round-trip
// encode->decode ter de succeeded (propsieta forte, so' vale se o gerador
// produce grades validas de facto).
BeatGrid makeRandomValidGrid (FuzzRng& rng)
{
    BeatGrid g;
    g.mode   = rng.below (2u) == 0u ? BeatGridMode::linear : BeatGridMode::dynamic;
    g.source = static_cast<BeatGridSource> (rng.below (3u));          // detected/userEdited/fallbackDsp
    g.bpm    = 60.0 + static_cast<double> (rng.next() % 14000u) / 100.0;   // 60.00 .. 199.99
    g.confidence = static_cast<double> (rng.next() % 100000u) / 100000.0;  // 0 .. 0.99999
    g.firstDownbeatMs   = static_cast<juce::int64> (rng.next());
    g.gridOffsetMs      = static_cast<juce::int64> (rng.next());
    // Dominio valido de downbeatShiftBeats e [-127, 127]: BeatGrid::isValid()
    // rejeita -128 (o minimo do int8) de proposito, a coadjuvar com o limite
    // operacional de shiftDownbeat. O gerador so' produz valores no dominio,
    // para a propriedade round-trip nao falhe por fora do contrato.
    g.downbeatShiftBeats = static_cast<int> (rng.below (255u)) - 127;   // [-127, 127]

    const int nBeats = 1 + static_cast<int> (rng.next() % 64u);       // 1 .. 64
    g.beatTimesMs.ensureStorageAllocated (nBeats);
    g.downbeatFlags.ensureStorageAllocated (nBeats);
    juce::int64 t = static_cast<juce::int64> (rng.next() % 100000u);  // inicio >= 0
    for (int i = 0; i < nBeats; ++i)
    {
        g.beatTimesMs.add (t);
        g.downbeatFlags.add (rng.below (2u) != 0u);
        t += 1 + static_cast<juce::int64> (rng.next() % 2000u);       // estritamente crescente
    }
    return g;
}

// Mutacao de uma copia de `src`: flip de bit, truncagem, extensao, remocao de
// um byte, ou corruptao de uma word de 32 bits (cideira de beatCount/version).
juce::MemoryBlock mutateBlob (const juce::MemoryBlock& src, FuzzRng& rng)
{
    const auto* s = static_cast<const juce::uint8*> (src.getData());
    std::vector<juce::uint8> v (s, s + src.getSize());
    if (v.empty())
        return juce::MemoryBlock();

    const int numMutations = 1 + static_cast<int> (rng.next() % 4u);   // 1 .. 4
    for (int i = 0; i < numMutations && ! v.empty(); ++i)
    {
        switch (rng.next() % 5u)
        {
            case 0:   v[rng.below ((juce::uint32) v.size())] = static_cast<juce::uint8> (rng.next());  break;
            case 1:   v.resize (rng.below ((juce::uint32) v.size()));  break;                         // truncar
            case 2:   { const int extra = 1 + static_cast<int> (rng.next() % 32u);
                        for (int k = 0; k < extra; ++k)
                            v.push_back (static_cast<juce::uint8> (rng.next())); }  break;            // extender
            case 3:   if (v.size() >= 4u)
                        { const size_t pos = rng.below ((juce::uint32) (v.size() - 3u));
                          for (int k = 0; k < 4; ++k)
                              v[pos + static_cast<size_t> (k)] = static_cast<juce::uint8> (rng.next()); }  break;
            default:  v.erase (v.begin() + rng.below ((juce::uint32) v.size()));  break;              // remover
        }
    }
    return toBlock (v);
}

// Blob aleatorio: minimo/pequeno/tamanho-de-cabecalho, por vezes com a magia
// valida 'DJBG' no prefixo (para entrar fundo no parsing, nao so rebentar na
// verificacao da magia).
juce::MemoryBlock makeGarbageBlob (FuzzRng& rng)
{
    std::vector<juce::uint8> v;
    const juce::uint32 kind = rng.next() % 4u;
    size_t len;
    if (kind == 0u)      len = rng.below (64u);           // 0 .. 63
    else if (kind == 1u) len = rng.below (128u);          // pequeno
    else if (kind == 2u) len = 41u + rng.below (200u);    // à volta do header (41)
    else                 len = rng.below (4u);            // minimo
    if ((rng.next() % 2u) == 0u && len >= 4u)
    {
        v.push_back (static_cast<juce::uint8> ('D'));
        v.push_back (static_cast<juce::uint8> ('J'));
        v.push_back (static_cast<juce::uint8> ('B'));
        v.push_back (static_cast<juce::uint8> ('G'));
        len -= 4u;
    }
    v.reserve (v.size() + len);
    for (size_t i = 0; i < len; ++i)
        v.push_back (static_cast<juce::uint8> (rng.next()));
    return toBlock (v);
}

} // namespace

//==============================================================================
TEST_CASE ("Fuzz: decodeBeatGrid tolera BLOBs malformados sem crash/UB", "[fuzz][grid]")
{
    // Semente fixa -> corrida reprodutível (criterio de aceicao do T3).
    FuzzRng rng (0x4A12BE67u);
    constexpr int kRoundTrip = 2000;
    constexpr int kMutations = 20000;
    constexpr int kGarbage   = 20000;

    //--------------------------------------------------------------------------
    // Fase 1 — Propriedade round-trip: uma grade valida, encode->decode, tem
    // de succeeded e preservar os campos (confidence passa por float: tolerancia).
    //--------------------------------------------------------------------------
    for (int i = 0; i < kRoundTrip; ++i)
    {
        const BeatGrid g = makeRandomValidGrid (rng);
        const juce::MemoryBlock blob = encodeBeatGrid (g);
        BeatGrid out;
        const bool ok = decodeBeatGrid (blob, out);
        REQUIRE (ok);                                    // grade valida tem de descodificar
        REQUIRE (out.isValid());
        CHECK (out.bpm   == Approx (g.bpm));
        CHECK (out.confidence == Approx (g.confidence).epsilon (1e-4));
        CHECK (static_cast<int> (out.mode)   == static_cast<int> (g.mode));
        CHECK (static_cast<int> (out.source) == static_cast<int> (g.source));
        CHECK (out.firstDownbeatMs   == g.firstDownbeatMs);
        CHECK (out.gridOffsetMs      == g.gridOffsetMs);
        CHECK (out.downbeatShiftBeats == g.downbeatShiftBeats);
        REQUIRE (out.beatTimesMs.size() == g.beatTimesMs.size());
        REQUIRE (out.downbeatFlags.size() == g.downbeatFlags.size());
        for (int k = 0; k < g.beatTimesMs.size(); ++k)
        {
            CHECK (out.beatTimesMs[k]   == g.beatTimesMs[k]);
            CHECK (out.downbeatFlags[k] == g.downbeatFlags[k]);
        }
    }

    //--------------------------------------------------------------------------
    // Fase 2 — Robustez a mutacao: blobs validos mutados (flip/truncar/extender/
    // remover/corromper word 32) nao podem rebentar; se descodificarem, o
    // resultado tem de ser valido (contrato: succeeded => grade valida).
    //--------------------------------------------------------------------------
    for (int i = 0; i < kMutations; ++i)
    {
        const BeatGrid g = makeRandomValidGrid (rng);
        const juce::MemoryBlock mutated = mutateBlob (encodeBeatGrid (g), rng);
        BeatGrid out;
        const bool ok = decodeBeatGrid (mutated, out);   // nao pode rebentar (ASan ve)
        if (ok)
            CHECK (out.isValid());                       // contrato: succeeded => valida
    }

    //--------------------------------------------------------------------------
    // Fase 3 — Lixo aleatorio/estruturado: nao pode rebentar.
    //--------------------------------------------------------------------------
    for (int i = 0; i < kGarbage; ++i)
    {
        const juce::MemoryBlock blob = makeGarbageBlob (rng);
        BeatGrid out;
        const bool ok = decodeBeatGrid (blob, out);
        if (ok)
            CHECK (out.isValid());
    }
}
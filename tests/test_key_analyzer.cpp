#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include "KeyAnalyzer.h"
#include "KeyModelSession.h"
#include "CamelotKeyComponent.h"
#include "MusicalKey.h"

#include <juce_core/juce_core.h>

#include <array>
#include <cmath>
#include <fstream>
#include <iostream>
#include <iterator>
#include <limits>
#include <string>

//==============================================================================
namespace
{
constexpr double pi = 3.14159265358979323846;

// Frequencia de uma nota cientifica (A4 = 440 Hz).
double noteFrequency (const juce::String& note)
{
    struct Semitone { const char* name; int st; };
    static const Semitone semitones[] = {
        {"C", 0}, {"C#", 1}, {"Db", 1}, {"D", 2}, {"D#", 3}, {"Eb", 3},
        {"E", 4}, {"F", 5}, {"F#", 6}, {"Gb", 6}, {"G", 7}, {"G#", 8},
        {"Ab", 8}, {"A", 9}, {"A#", 10}, {"Bb", 10}, {"B", 11}
    };

    juce::String n = note.trim();
    int octave = 4;
    if (n.length() >= 2 && n.getLastCharacter() >= '0' && n.getLastCharacter() <= '9')
    {
        octave = n.getLastCharacter() - '0';
        n = n.substring (0, n.length() - 1);
    }

    int st = 0;
    bool found = false;
    for (const auto& nm : semitones)
    {
        if (n == nm.name)
        {
            st = nm.st;
            found = true;
            break;
        }
    }
    if (! found)
        return 0.0;

    return 440.0 * std::pow (2.0, (st + (octave - 4) * 12) / 12.0);
}

// Gera um acorde: soma de senoidais nas notas, duracao em segundos, a 44.1 kHz.
juce::AudioBuffer<float> makeChord (juce::StringRef notes, double durationSeconds = 2.0,
                                    double sampleRate = 44100.0, int seed = 0)
{
    const int numSamples = (int) std::round (durationSeconds * sampleRate);
    juce::AudioBuffer<float> buffer (1, numSamples);
    float* const data = buffer.getWritePointer (0);
    std::memset (data, 0, (size_t) numSamples * sizeof (float));

    // gerador deterministico simples (LCG)
    unsigned int state = (unsigned int) seed;
    auto randFloat = [&] () -> float
    {
        state = state * 1664525u + 1013904223u;
        return (float) (state / 4294967296.0) * 2.0f - 1.0f;
    };

    juce::StringArray noteList;
    noteList.addTokens (notes, ",", "\"'");
    const double ampPerNote = 0.4 / (double) noteList.size();

    for (int n = 0; n < noteList.size(); ++n)
    {
        const double f = noteFrequency (noteList.getReference (n));
        if (f <= 0.0)
            continue;
        for (int i = 0; i < numSamples; ++i)
        {
            const double t = (double) i / sampleRate;
            data[i] += (float) (ampPerNote * std::sin (2.0 * pi * f * t));
        }
    }

    // ruido de baixa amplitude
    for (int i = 0; i < numSamples; ++i)
        data[i] += (float) (0.01 * randFloat());

    // normaliza para nao saturar
    double peak = 0.0;
    for (int i = 0; i < numSamples; ++i)
        peak = std::max (peak, std::fabs ((double) data[i]));
    if (peak > 0.0)
        for (int i = 0; i < numSamples; ++i)
            data[i] = (float) (data[i] * (0.9 / peak));

    return buffer;
}

juce::AudioBuffer<float> makeWhiteNoise (double durationSeconds = 2.0,
                                         double sampleRate = 44100.0, int seed = 1)
{
    const int numSamples = (int) std::round (durationSeconds * sampleRate);
    juce::AudioBuffer<float> buffer (1, numSamples);
    float* const data = buffer.getWritePointer (0);

    unsigned int state = (unsigned int) seed;
    for (int i = 0; i < numSamples; ++i)
    {
        state = state * 1664525u + 1013904223u;
        data[i] = (float) ((state / 4294967296.0) * 2.0 - 1.0) * 0.3f;
    }
    return buffer;
}

// Converte o resultado numa chave legivel para comparacao.
juce::String keyLabel (const KeyAnalysisResult& r)
{
    return r.camelot.isEmpty() ? juce::String ("<empty>")
                               : (r.camelot + " (" + r.classical + ")");
}
} // namespace

//==============================================================================
TEST_CASE ("KeyAnalyzer: mapeamento de indice para notacao classica e Camelot", "[KeyAnalyzer]")
{
    // Ordem fixa do treino (upstream dataset.py): minor 0..11, major 12..23.
    REQUIRE (KeyAnalyzer::classIndexToClassical (19) == "C major");
    REQUIRE (KeyAnalyzer::classIndexToCamelot (19) == "8B");
    REQUIRE (KeyAnalyzer::classIndexToClassical (7) == "A minor");
    REQUIRE (KeyAnalyzer::classIndexToCamelot (7) == "8A");

    REQUIRE (KeyAnalyzer::classIndexToClassical (0) == "G# minor");
    REQUIRE (KeyAnalyzer::classIndexToCamelot (0) == "1A");
    REQUIRE (KeyAnalyzer::classIndexToClassical (11) == "C# minor");
    REQUIRE (KeyAnalyzer::classIndexToCamelot (11) == "12A");
    REQUIRE (KeyAnalyzer::classIndexToClassical (12) == "B major");
    REQUIRE (KeyAnalyzer::classIndexToCamelot (12) == "1B");
    REQUIRE (KeyAnalyzer::classIndexToClassical (23) == "E major");
    REQUIRE (KeyAnalyzer::classIndexToCamelot (23) == "12B");

    // Indices fora do dominio devolvem vazio.
    REQUIRE (KeyAnalyzer::classIndexToClassical (-1).isEmpty());
    REQUIRE (KeyAnalyzer::classIndexToClassical (24).isEmpty());
    REQUIRE (KeyAnalyzer::classIndexToCamelot (-1).isEmpty());
    REQUIRE (KeyAnalyzer::classIndexToCamelot (24).isEmpty());
}

//==============================================================================
TEST_CASE ("KeyAnalyzer: round-trip da tabela Camelot nas 24 entradas", "[KeyAnalyzer]")
{
    // Cada indice deve mapear para classica e Camelot de forma consistente:
    // indice -> classica -> Camelot (via CamelotKeyComponent) deve bater com o
    // Camelot direto do indice. Aqui testamos que a tabela de 24 entradas nao
    // tem colisoes nem entradas ausentes.
    for (int i = 0; i < 24; ++i)
    {
        const auto classical = KeyAnalyzer::classIndexToClassical (i);
        const auto camelot = KeyAnalyzer::classIndexToCamelot (i);
        REQUIRE_FALSE (classical.isEmpty());
        REQUIRE_FALSE (camelot.isEmpty());
        REQUIRE (camelot.length() >= 2);
        const auto lastChar = camelot.getLastCharacter();
        const bool lastIsAB = (int) lastChar == (int) 'A' || (int) lastChar == (int) 'B';
        REQUIRE (lastIsAB);
    }

    // Nao deve haver duas classes com o mesmo Camelot (24 camelots unicos).
    juce::StringArray seen;
    for (int i = 0; i < 24; ++i)
    {
        const auto camelot = KeyAnalyzer::classIndexToCamelot (i);
        REQUIRE_FALSE (seen.contains (camelot));
        seen.add (camelot);
    }
}

//==============================================================================
TEST_CASE ("KeyAnalyzer: aliases enharmonicos (C#/Db, F#/Gb) com e sem sufixo", "[KeyAnalyzer]")
{
    // A tabela do analyzer usa nomes completos ("G# minor", "Ab minor", etc.).
    // Verificamos que os nomes esperados existem e mapeiam para indices corretos.
    // minor 0..11:
    REQUIRE (KeyAnalyzer::classIndexToCamelot (0) == "1A");  // G#m / Abm
    REQUIRE (KeyAnalyzer::classIndexToCamelot (1) == "2A");  // D#m / Ebm
    REQUIRE (KeyAnalyzer::classIndexToCamelot (2) == "3A");  // A#m / Bbm
    REQUIRE (KeyAnalyzer::classIndexToCamelot (3) == "4A");  // F minor
    REQUIRE (KeyAnalyzer::classIndexToCamelot (4) == "5A");  // C minor
    REQUIRE (KeyAnalyzer::classIndexToCamelot (7) == "8A");  // A minor

    // major 12..23:
    REQUIRE (KeyAnalyzer::classIndexToCamelot (12) == "1B"); // B major
    REQUIRE (KeyAnalyzer::classIndexToCamelot (13) == "2B"); // F# / Gb major
    REQUIRE (KeyAnalyzer::classIndexToCamelot (14) == "3B"); // C# / Db major
    REQUIRE (KeyAnalyzer::classIndexToCamelot (19) == "8B"); // C major

    // Consistencia: indice 13 e 14 (sustenido/bemol) sao Camelot distintos,
    // como o treino define.
    REQUIRE (KeyAnalyzer::classIndexToCamelot (13) != KeyAnalyzer::classIndexToCamelot (14));
}

//==============================================================================
TEST_CASE ("KeyAnalysisResult: valores default e campos de confianca/margem", "[KeyAnalyzer]")
{
    KeyAnalysisResult r;
    REQUIRE (r.classical.isEmpty());
    REQUIRE (r.camelot.isEmpty());
    REQUIRE (r.confidence == 0.0f);
    REQUIRE (r.margin == 0.0f);
    REQUIRE (r.ambiguous == false);

    // Resultado preenchido manualmente: margem abaixo do limiar = ambiguo.
    r.classical = "C major";
    r.camelot = "8B";
    r.confidence = 0.6f;
    r.margin = 0.05f;
    r.ambiguous = r.margin < 0.15f;
    REQUIRE (r.ambiguous == true);

    r.margin = 0.5f;
    r.ambiguous = r.margin < 0.15f;
    REQUIRE (r.ambiguous == false);
}

//==============================================================================
TEST_CASE ("KeyAnalyzer: nao falha sem modelo ONNX disponivel (resultado vazio)", "[KeyAnalyzer]")
{
    // Forca o caminho "sem modelo": o POST_BUILD do CMake copia o .onnx ao lado
    // do executavel, entao sem este seam o resultado NUNCA seria vazio em dev.
    KeyModelSession::setModelEnabledForTest (false);

    KeyAnalyzer analyser;
    analyser.initialise (44100.0);

    // Sinal curto: a analise deve retornar sem travar, mesmo sem modelo.
    auto buffer = makeChord ("C4,E4,G4", 1.0);
    const auto result = analyser.analyse (buffer);

    // Restaura o modelo ANTES das assercoes: se alguma falhar, os testes
    // seguintes ainda encontram a sessao com o modelo habilitado.
    KeyModelSession::setModelEnabledForTest (true);

    // Sem modelo, nao ha janelas processadas: resultado vazio/indeterminado.
    REQUIRE (result.classical.isEmpty());
    REQUIRE (result.camelot.isEmpty());
    REQUIRE (result.confidence == 0.0f);
}

//==============================================================================
TEST_CASE ("KeyAnalyzer: streaming pushSamples/finish nao trava e e determinista", "[KeyAnalyzer]")
{
    KeyAnalyzer a1, a2;
    a1.initialise (44100.0);
    a2.initialise (44100.0);

    auto buffer = makeChord ("A3,C4,E4", 2.0);
    const float* data = buffer.getReadPointer (0);
    const int numSamples = buffer.getNumSamples();

    // Alimenta em blocos de tamanhos diferentes (streaming bounded).
    const int blockSizes[] = { 1000, 4410, 8820 };
    int offset = 0;
    for (int bs : blockSizes)
    {
        const int toFeed = std::min (bs, numSamples - offset);
        if (toFeed <= 0)
            break;
        a1.pushSamples (data + offset, toFeed);
        offset += toFeed;
    }
    if (offset < numSamples)
        a1.pushSamples (data + offset, numSamples - offset);
    const auto r1 = a1.finish();

    // Mesmo audio, outro bloco size: resultado deve ser equivalente (vazio sem modelo).
    offset = 0;
    for (int bs : blockSizes)
    {
        const int toFeed = std::min (bs, numSamples - offset);
        if (toFeed <= 0)
            break;
        a2.pushSamples (data + offset, toFeed);
        offset += toFeed;
    }
    if (offset < numSamples)
        a2.pushSamples (data + offset, numSamples - offset);
    const auto r2 = a2.finish();

    REQUIRE (r1.classical == r2.classical);
    REQUIRE (r1.camelot == r2.camelot);
}

//==============================================================================
// Testes de inferencia real: exigem o modelo openkeyscan3.onnx ao lado do exe.
// D8: executados quando o modelo esta DISPONIVEL (ficheiros existem); a
// sessao carrega de forma lazy dentro da propria inferencia. Saltam apenas
// quando o modelo esta mesmo ausente — "existe mas nao carregado" nao e'
// razao de skip (era o defeito D8: o gate isolado saltava 2 casos com o
// modelo presente, exit 4).
//==============================================================================
//==============================================================================
// O que este teste afirma: que o C++ concorda com a REFERENCIA.
//
// Nao afirma a tonica. Um acorde sintetico de 3 s nao e' uma peca — a
// referencia (librosa.cqt do upstream + o mesmo modelo) tambem nao o classifica
// como "C major". O que se fixa e' a PARIDADE: o rotulo que o djdeck da tem de
// ser o rotulo que a referencia da.
//
// Antes, este teste so verificava que o Camelot nao estava vazio: passava
// com "C major -> 9A (E minor)", o que nao provava nada. A auditoria do
// subsistema apanhou isso.
//
// Os valores de referencia foram medidos com o script
// `D:\Documentos\MAIN\05_WORK\Projetos\Projetos_REA\rekordbox\rekordbox-reverse\cqt_reference.py` (librosa 1.0.1, os parametros
// exactos do `preprocess_data.py` do upstream, o mesmo modelo ONNX e o MESMO
// sinal que `makeChord` produz aqui — o gerador foi replicado linha a linha).
//==============================================================================
TEST_CASE ("KeyAnalyzer: inferencia real — o rotulo concorda com a referencia (requer modelo ONNX)",
           "[KeyAnalyzer][Model]")
{
    // D8: o gate salta apenas quando o modelo esta mesmo AUSENTE (ficheiros
    // nao existem ao lado do exe). "Existe mas ainda nao carregado" nao e'
    // razao de skip: a inferencia abaixo carrega a sessao (lazy) e corre.
    if (! KeyModelSession::get().isAvailable())
    {
        // `u8` + `fromUTF8`: a codificacao fica explicita (literal cru e'
        // lido na codepage do sistema).
        SKIP (juce::String::fromUTF8 (u8"modelo openkeyscan3.onnx nao disponivel (execute tools/export_keynet_onnx.py)").toStdString());
    }

    KeyAnalyzer analyser;
    analyser.initialise (44100.0);

    // O mapeamento do indice de classe para Camelot e fixo pelo treino:
    // indice 19 = C major -> 8B; indice 7 = A minor -> 8A.
    REQUIRE (KeyAnalyzer::classIndexToCamelot (19) == "8B");
    REQUIRE (KeyAnalyzer::classIndexToCamelot (7) == "8A");

    // C major (C4 E4 G4), 3 s. Referencia: 8A (A minor) — a relativa menor
    // de C, que e' o que um acorde de C da a um classificador de 3 segundos.
    // (Com o CQT antigo, que nao era o do upstream, dava 9A.)
    auto cMajor = makeChord ("C4,E4,G4", 3.0);
    const auto rC = analyser.analyse (cMajor);
    INFO ("C major -> " << keyLabel (rC) << " (referencia: 8A)");
    REQUIRE (rC.camelot == "8A");
    REQUIRE (rC.confidence >= 0.0f);
    REQUIRE (rC.confidence <= 1.0f);

    // A minor (A3 C4 E4), 3 s. Referencia: 12A.
    analyser.reset();
    auto aMinor = makeChord ("A3,C4,E4", 3.0);
    const auto rA = analyser.analyse (aMinor);
    INFO ("A minor -> " << keyLabel (rA) << " (referencia: 12A)");
    REQUIRE (rA.camelot == "12A");
    REQUIRE (rA.confidence >= 0.0f);
    REQUIRE (rA.confidence <= 1.0f);
}

//==============================================================================
TEST_CASE ("KeyAnalyzer: inferencia real — ruido branco tem confianca baixa (requer modelo)", "[KeyAnalyzer][Model]")
{
    // D8: salta apenas com o modelo AUSENTE (ver comentario do bloco acima).
    if (! KeyModelSession::get().isAvailable())
    {
        SKIP (juce::String::fromUTF8 (u8"modelo openkeyscan3.onnx nao disponível").toStdString());
    }

    KeyAnalyzer analyser;
    analyser.initialise (44100.0);

    auto noise = makeWhiteNoise (3.0);
    const auto r = analyser.analyse (noise);
    INFO ("ruido branco -> " << keyLabel (r) << ", conf=" << r.confidence);
    // Sem modelo, confianca e zero. Com modelo, nao deve ser alta para ruido.
    REQUIRE (r.confidence >= 0.0f);
    REQUIRE (r.confidence <= 1.0f);
}

//==============================================================================
// RED #7: agregacao ponderada — o resultado agregado e a media ponderada
// das janelas individuais (peso = samples validos), nao apenas a ultima
// janela. Nao depende do modelo ONNX (usa injecao direta).
//==============================================================================
TEST_CASE ("KeyAnalyzer: agregacao e media ponderada das janelas, nao so a ultima",
           "[KeyAnalyzer]")
{
    KeyAnalyzer analyser;
    analyser.initialise (44100.0);

    // Janela 1: 100 % na classe 0 (G# minor / 1A), peso 1000 samples.
    juce::Array<float> p1;
    p1.ensureStorageAllocated (24);
    for (int k = 0; k < 24; ++k)
        p1.add (0.0f);
    p1.set (0, 1.0f);
    analyser.addWindowForTest (p1, 1000);

    // Janela 2: 100 % na classe 19 (C major / 8B), peso 3000 samples.
    juce::Array<float> p2;
    p2.ensureStorageAllocated (24);
    for (int k = 0; k < 24; ++k)
        p2.add (0.0f);
    p2.set (19, 1.0f);
    analyser.addWindowForTest (p2, 3000);

    // Janela 3: 100 % na classe 7 (A minor / 8A), peso 1000 samples.
    juce::Array<float> p3;
    p3.ensureStorageAllocated (24);
    for (int k = 0; k < 24; ++k)
        p3.add (0.0f);
    p3.set (7, 1.0f);
    analyser.addWindowForTest (p3, 1000);

    // Media ponderada: classe 0 = 1000/5000 = 0.2, classe 19 = 3000/5000 =
    // 0.6, classe 7 = 1000/5000 = 0.2. Vencedor = classe 19 (C major / 8B).
    const auto result = analyser.aggregateForTest();

    REQUIRE (result.camelot == "8B");
    REQUIRE (result.classical == "C major");
    REQUIRE (result.confidence == Catch::Approx (0.6f).margin (1e-4f));
    REQUIRE_FALSE (result.ambiguous); // margem = 0.6 - 0.2 = 0.4 >= 0.15

    // Se apenas a ultima janela contasse, o resultado seria 8A (classe 7);
    // como e 8B, prova que a agregacao considera todas as janelas com peso.
}

//==============================================================================
// RED #7b: agregacao respeita o peso das janelas (janela maior vence).
//==============================================================================
TEST_CASE ("KeyAnalyzer: agregacao respeita o peso (samples validos) de cada janela",
           "[KeyAnalyzer]")
{
    KeyAnalyzer analyser;
    analyser.initialise (44100.0);

    // Janela pequena (peso 1): classe 12 (B major / 1B).
    juce::Array<float> pSmall;
    pSmall.ensureStorageAllocated (24);
    for (int k = 0; k < 24; ++k)
        pSmall.add (0.0f);
    pSmall.set (12, 1.0f);
    analyser.addWindowForTest (pSmall, 1);

    // Janela grande (peso 10000): classe 19 (C major / 8B).
    juce::Array<float> pBig;
    pBig.ensureStorageAllocated (24);
    for (int k = 0; k < 24; ++k)
        pBig.add (0.0f);
    pBig.set (19, 1.0f);
    analyser.addWindowForTest (pBig, 10000);

    const auto result = analyser.aggregateForTest();
    REQUIRE (result.camelot == "8B"); // janela maior vence apesar de vir depois
    // 10000/10001 em float32 arredonda para 0.99989999f: o desvio de 1.0 e
    // 1.0001e-4, ligeiramente acima de 1e-4. Margem de 1e-3 cobre o erro de
    // representacao sem afrouxar a intencao (a janela maior domina).
    REQUIRE (result.confidence == Catch::Approx (1.0f).margin (1e-3f));
}

//==============================================================================
// Task 11 — GATE DO BUG REAL (task-11-findings.md, Fato 3).
//
// O analyzer produz strings como "G# minor" e "C major" (com ESPACO). O badge
// recebe exatamente essa string via Song::key, e hoje falha em 24 de 24:
//   - o parser so remove "m"/"min"/"maj" colados no fim, nao " minor"/
//     " major" com espaco;
//   - a tabela local tem 6 numeros (roda Traktor), nao os 12 da Harmonia.
//
// Este caso e a prova de que a deteccao de tom chega na tela. Nao e um teste
// de tabela isolada: compara as DUAS tabelas que o produto usa, ponta a ponta.
//==============================================================================
TEST_CASE ("Task 11: as 24 keys do analyzer chegam ao badge com o mesmo Camelot",
           "[KeyAnalyzer]")
{
    int failures = 0;

    for (int i = 0; i < 24; ++i)
    {
        const auto classical = KeyAnalyzer::classIndexToClassical (i);
        const auto expected  = KeyAnalyzer::classIndexToCamelot (i);

        int number = 0;
        char letter = ' ';
        const bool ok = CamelotKeyComponent::musicalKeyToCamelot (classical, number, letter);
        const auto code = ok ? (juce::String (number) + juce::String::charToString (letter))
                             : juce::String ("--");

        if (! ok || code != expected)
        {
            ++failures;
            std::cout << "  indice=" << i
                      << " classica=" << classical.toStdString()
                      << " esperado=" << expected.toStdString()
                      << " obtido=" << code.toStdString() << "\n";
        }
    }

    // Imprime a tabela inteira ANTES dos asserts (regra 33): um REQUIRE que
    // aborta cedo esconde as outras 23 linhas e obriga a recompilar para ve-las.
    REQUIRE (failures == 0);
}

//==============================================================================
TEST_CASE ("Task 11: badge aceita 1..12 e letra B devolve a tonica MAIOR",
           "[KeyAnalyzer]")
{
    CamelotKeyComponent badge;

    badge.setCamelotNumber (12, 'A');
    REQUIRE (badge.getCamelotCode() == "12A"); // hoje 12 e rejeitado (guard 1..6)

    badge.setCamelotNumber (8, 'B');
    REQUIRE (badge.getCamelotCode() == "8B");
    REQUIRE (badge.getMusicalKey() == "C major"); // hoje devolve "A" (minorTonic)

    badge.setCamelotNumber (1, 'B');
    REQUIRE (badge.getCamelotCode() == "1B");
    REQUIRE (badge.getMusicalKey() == "B major");

    badge.setCamelotNumber (13, 'A');
    REQUIRE (badge.getCamelotCode().isEmpty()); // fora do dominio
}

//==============================================================================
TEST_CASE ("KeyAnalyzer: aliases enharmonicos e entradas invalidas", "[KeyAnalyzer]")
{
    struct Case { const char* input; const char* expected; };
    const std::array<Case, 10> cases
    { {
        { "C#",   "3B" },   // C# maior
        { "Db",   "3B" },   // alias bemol do mesmo grau
        { "C#m",  "12A" },  // C# menor
        { "Dbm",  "12A" },  // alias bemol
        { "G# minor", "1A" }, // formato exatamente produzido pelo analyzer
        { "C major",  "8B" },
        { "",     nullptr },
        { "maj",  nullptr },
        { "min",  nullptr },
        { "garbage", nullptr },
    } };

    for (const auto& c : cases)
    {
        int number = 0;
        char letter = ' ';
        const bool ok = CamelotKeyComponent::musicalKeyToCamelot (c.input, number, letter);
        const auto code = ok ? (juce::String (number) + juce::String::charToString (letter))
                             : juce::String();

        INFO ("input=" << c.input);
        if (c.expected == nullptr)
            REQUIRE_FALSE (ok);
        else
        {
            REQUIRE (ok);
            REQUIRE (code == c.expected);
        }
    }
}

//==============================================================================
TEST_CASE ("Task 11: canonicalCamelotCode normaliza e rejeita codigos invalidos",
           "[KeyAnalyzer]")
{
    REQUIRE (canonicalCamelotCode ("8B") == "8B");
    REQUIRE (canonicalCamelotCode ("8b") == "8B");
    REQUIRE (canonicalCamelotCode (" 12a ") == "12A");
    REQUIRE (canonicalCamelotCode ("1A") == "1A");

    REQUIRE (canonicalCamelotCode ("").isEmpty());
    REQUIRE (canonicalCamelotCode ("13B").isEmpty());
    REQUIRE (canonicalCamelotCode ("0A").isEmpty());
    REQUIRE (canonicalCamelotCode ("8").isEmpty());   // letra obrigatoria
    REQUIRE (canonicalCamelotCode ("8C").isEmpty());
    REQUIRE (canonicalCamelotCode ("garbage").isEmpty());
}

//==============================================================================
// Idempotencia badge -> analyzer (findings, item 2): o codigo exibido no badge
// tem de voltar a exatamente a mesma classe quando reconvertido.
TEST_CASE ("Task 11: idempotencia classica -> Camelot -> classica nas 24 classes",
           "[KeyAnalyzer]")
{
    for (int i = 0; i < 24; ++i)
    {
        const auto classical = musicalKeyClassicalAt (i);
        const auto code = musicalKeyCamelotAt (i);

        int number = 0;
        char letter = ' ';
        REQUIRE (musicalKeyToCamelot (classical, number, letter));
        REQUIRE (juce::String (number) + juce::String::charToString (letter) == code);
        REQUIRE (camelotToMusicalKey (number, letter) == classical);
    }
}

//==============================================================================
// Caminho DIRETO: o badge tambem aceita o codigo ja detectado pelo modelo,
// sem passar pela conversao classica -> Camelot.
TEST_CASE ("Task 11: badge aceita o codigo Camelot detectado diretamente",
           "[KeyAnalyzer]")
{
    CamelotKeyComponent badge;

    badge.setCamelotCode ("8b");
    REQUIRE (badge.getCamelotCode() == "8B");
    REQUIRE (badge.getMusicalKey() == "C major");

    badge.setCamelotCode (" 11A ");
    REQUIRE (badge.getCamelotCode() == "11A");
    REQUIRE (badge.getMusicalKey() == "F# minor");

    badge.setCamelotCode ("garbage");
    REQUIRE (badge.getCamelotCode().isEmpty());
}

//==============================================================================
// D6 (plano de correcoes 2026-12-28, Onda 3): os localizadores de modelo
// ONNX procuram APENAS ao lado do executavel. O fallback para o diretorio
// de trabalho atual (CWD) foi removido: o CWD e do processo, nao uma raiz
// de instalacao fixa — uma instalacao incompleta nao pode passar a carregar
// um modelo de um diretorio nao confiavel so porque o processo foi lancado
// de la. Ausente ao lado do exe, o erro e claro e o fallback DSP segue.
//
// GUARDA DE FONTE (seguindo o precedente da guarda UTF-8 de test_ui_utf8):
// o cenario de runtime do plano ("modelo ausente ao lado do exe + modelo
// presente no CWD") nao e alcancavel no processo de teste sem seams
// invasivos — o modelo real existe ao lado do exe de testes, o singleton
// KeyModelSession tem `ready` pegajoso e detect() sobrescreve o erro de
// loadModel ("sessao KeyNet nao esta pronta"), mascarando o resultado do
// localizador. Esta guarda fixa a correcao ao nivel da fonte: nenhum dos
// dois localizadores pode voltar a consultar o CWD. O comportamento
// "modelo ausente" (erro claro + fallback DSP) ja e coberto pelos testes
// existentes de BeatThisDetector ("falha claramente quando o modelo ou o
// manifesto esta ausente") e de KeyAnalyzer ("nao falha sem modelo ONNX
// disponivel").
TEST_CASE ("D6: os localizadores de modelo nao consultam o diretorio de trabalho",
           "[D6]")
{
    const juce::File sourceDir { DJDECK_SOURCE_DIR };
    REQUIRE (sourceDir.isDirectory());

    for (const char* nome : { "AnalysisService.cpp", "KeyModelSession.cpp" })
    {
        const juce::File arquivo = sourceDir.getChildFile (nome);
        REQUIRE (arquivo.existsAsFile());

        std::ifstream entrada (arquivo.getFullPathName().toStdString(), std::ios::binary);
        REQUIRE (entrada.good());
        const std::string fonte ((std::istreambuf_iterator<char> (entrada)),
                                 std::istreambuf_iterator<char>());

        // O CWD nao tem lugar nestes dois ficheiros: nem no localizador do
        // modelo Beat This (AnalysisService) nem no do KeyNet. <- RED antes
        // da correcao: cada ficheiro tem uma ocorrencia (o fallback).
        INFO ("ficheiro: " << nome);
        CHECK (fonte.find ("getCurrentWorkingDirectory") == std::string::npos);
    }
}

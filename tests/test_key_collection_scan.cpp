#include <catch2/catch_test_macros.hpp>

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_core/juce_core.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <map>
#include <random>
#include <string>
#include <vector>

#include "KeyAnalyzer.h"
#include "KeyModelSession.h"
#include "TagLibReader.h"
#include "TrackAnalysisPipeline.h"
#include "TrackMetadata.h"

//==============================================================================
// Batch de tom (caminho B - extensao do T1 do plano de testes
// .hermes/plans/2026-12-28_202113-test-strategy-djdeck.md): varredura
// DIAGNOSTICA da detecao de tom numa coleccao real (D:\Musicas).
//
// Reusa o CAMINHO DE PRODUCCAO exacto (o mesmo de AnalysisService::runPipeline):
//   TrackAnalysisPipeline (decode + mix mono, taxa NATIVA)
//     -> block observer -> KeyAnalyzer (reamostra nativa->44.1k + CQT + KeyNet)
//     -> KeyAnalysisResult
//   + TagLibReader.readMetadata (tag de tom do ficheiro).
// Por isso mede o que a APP realmente detecta, nao uma reimplementacao.
//
// Opt-in via variavel de ambiente DJDECK_KEY_COLLECTION (salta quando vazia -
// nao parte a suite hermetica). E ferramenta de MEDICAO, nao gate: as asserts
// so de sanidade; o entregavel e o CSV + o resumo impresso.
//
// Uso:
//   DJDECK_KEY_COLLECTION="D:\Musicas" djdeck_tests.exe "[collection]"
// Ambiente opcional:
//   DJDECK_KEYSCAN_CSV=<ficheiro>  CSV de saida (default: <cwd>/keyscan_results.csv)
//   DJDECK_KEYSCAN_LIMIT=<n>       maximo de faixas (validar num subconjunto)
//
// Reporta: distribuicao das keys detectadas, estatisticas de confianca,
// contagem de ambiguas, cobertura de tags + accuracia vs tag normalizada,
// e uma linha por faixa no CSV.
//
// Nota de implementacao: toda a normalizacao/parse/saida e feita em std::string
// (ASCII); juce::String so' aparece onde as APIs JUCE exigem (File, resultados
// do KeyAnalyzer, TrackMetadata). Evita juce_wchar/charToString e operadores
// de String ambíguos.
//==============================================================================

namespace
{
//==============================================================================
struct ScanRow
{
    juce::String file;
    juce::String detectedClassical;
    juce::String detectedCamelot;
    float confidence = 0.0f;
    float margin     = 0.0f;
    bool  ambiguous  = false;
    juce::String taggedKey;    // tag crua (TrackMetadata.key)
    bool  hasTag      = false;
    std::string tagCamelot;    // tag normalizada -> Camelot ("" = nao interpretavel)
    int   match       = -1;    // 1 igual, 0 diferente, -1 nao comparavel
    juce::String error;
};

//==============================================================================
// A roda Camelot na ordem do upstream (dataset.py), copiada da tabela do
// KeyAnalyzer (INDEX_TO_CLASSICAL/CAMELOT em verify_keynet_parity.py):
//   1A..12A (menores): G# D# A# F  C  G  D  A  E  B  F# C#
//   1B..12B (maiores): B  F# C# G# D# A# F  C  G  D  A  E
// Mapeia pitch-class (0=C .. 11=B) -> posicao na roda, portanto os
// enarmonicos (Ab==G#) caem na mesma tecla automaticamente.
const int kMinorPitchClasses[12] = { 8, 3, 10, 5, 0, 7, 2, 9, 4, 11, 6, 1 };
const int kMajorPitchClasses[12] = { 11, 6, 1, 8, 3, 10, 5, 0, 7, 2, 9, 4 };

int pitchClassOf (const std::string& note)   // "C", "C#", "Db", "Bb" -> 0..11, -1 se invalido
{
    if (note.empty())
        return -1;

    const char letter = static_cast<char> (std::toupper (static_cast<unsigned char> (note[0])));
    int base;
    switch (letter)
    {
        case 'C': base = 0;  break;
        case 'D': base = 2;  break;
        case 'E': base = 4;  break;
        case 'F': base = 5;  break;
        case 'G': base = 7;  break;
        case 'A': base = 9;  break;
        case 'B': base = 11; break;
        default:  return -1;
    }

    if (note.size() > 1)
    {
        const char acc = note[1];
        if (acc == '#')      base += 1;
        else if (acc == 'b') base -= 1;
    }

    base %= 12;
    if (base < 0) base += 12;
    return base;
}

// Normaliza uma tag de tom para Camelot ("8B"). Best-effort: cobre Camelot
// directo ("8A", "Camelot:8B"), classica completa ("C major", "A minor") e
// abbreviada ("Cm", "Am", "C", "C#m", "Eb", "Bb"). Devolve "" se nao
// interpretavel (a faixa fica de fora da comparacao de accuracia).
std::string normalizeTagToCamelot (const std::string& rawIn)
{
    auto trim = [] (const std::string& s)
    {
        size_t a = 0;
        while (a < s.size() && std::isspace (static_cast<unsigned char> (s[a])))
            ++a;
        size_t b = s.size();
        while (b > a && std::isspace (static_cast<unsigned char> (s[b - 1])))
            --b;
        return s.substr (a, b - a);
    };
    auto lower = [] (std::string s)
    {
        for (auto& c : s) c = static_cast<char> (std::tolower (static_cast<unsigned char> (c)));
        return s;
    };

    std::string s = trim (rawIn);
    if (s.empty())
        return {};

    // Prefixo "Camelot:".
    if (lower (s).rfind ("camelot:", 0) == 0)
    {
        s = trim (s.substr (8));
    }

    // Ja' Camelot? ^\d{1,2}[AB]$
    if (s.size() >= 2 && s.size() <= 3)
    {
        bool digitsOnly = true;
        for (size_t k = 0; k + 1 < s.size(); ++k)
            if (! std::isdigit (static_cast<unsigned char> (s[k]))) { digitsOnly = false; break; }

        const char last = static_cast<char> (std::toupper (static_cast<unsigned char> (s.back())));
        if (digitsOnly && (last == 'A' || last == 'B'))
        {
            const int num = std::atoi (s.substr (0, s.size() - 1).c_str());
            if (num >= 1 && num <= 12)
                return std::to_string (num) + last;
        }
    }

    // Classica: nota (A-G + opcional #/b) + modo.
    std::string notePart;
    size_t p = 0;
    if (p < s.size())
    {
        const char u = static_cast<char> (std::toupper (static_cast<unsigned char> (s[p])));
        if (u >= 'A' && u <= 'G') { notePart += s[p]; ++p; }
    }
    if (notePart.size() == 1 && p < s.size())
    {
        const char c = s[p];
        if (c == '#' || c == 'b') { notePart += c; ++p; }
    }
    if (notePart.empty())
        return {};

    const int pc = pitchClassOf (notePart);
    if (pc < 0)
        return {};

    // Modo: limpa o resto (espacos/tracos/parenteses) e classifica.
    std::string cleaned;
    for (char c : lower (s.substr (p)))
        if (c != ' ' && c != '\t' && c != '-' && c != '_' && c != '(' && c != ')')
            cleaned += c;

    bool minor;
    if (cleaned.empty() || cleaned == "maj" || cleaned == "major")      minor = false;
    else if (cleaned == "m"   || cleaned == "min" || cleaned == "minor") minor = true;
    else return {};   // modo desconhecido

    const int* const table = minor ? kMinorPitchClasses : kMajorPitchClasses;
    const char suffix = minor ? 'A' : 'B';
    for (int k = 0; k < 12; ++k)
        if (table[k] == pc)
            return std::to_string (k + 1) + suffix;

    return {};
}

bool isAudioFile (const juce::File& f)
{
    static const juce::StringArray kExts
    { "mp3", "wav", "flac", "m4a", "ogg", "oga", "aac", "aif", "aiff",
      "aifc", "wma", "mp4", "opus", "m4b" };
    // getFileExtension() pode devolver a extensao com ou sem o ponto inicial
    // (medido neste build: ".mp3", com ponto); aceita as duas formas.
    const juce::String ext = f.getFileExtension().toLowerCase();
    return kExts.contains (ext) || kExts.contains (ext.substring (1));
}

std::string f2s (double v, int decimals = 4)
{
    char buf[32];
    std::snprintf (buf, sizeof buf, "%.*f", decimals, v);
    return std::string (buf);
}

// Escapa um campo CSV conforme RFC 4180: nova linha/CR torna-se espaço (um
// registo por linha); campo com vírgula ou aspas vai entre aspas duplas e as
// aspas internas duplicam-se. Sem caracteres especiais, devolve o campo tal
// qual (sem aspas). Corrige o bug observado no batch de 120: um filename com
// vírgula partia as colunas da linha (CSV sem aspas).
std::string csvField (const std::string& s)
{
    bool needsQuotes = false;
    std::string out;
    out.reserve (s.size() + 2);
    for (const char c : s)
    {
        if (c == '\n' || c == '\r')  out += ' ';
        else if (c == ',')           { out += ',';    needsQuotes = true; }
        else if (c == '"')           { out += "\"\""; needsQuotes = true; }
        else                         out += c;
    }
    if (needsQuotes)
    {
        out.insert (out.begin(), '"');
        out.push_back ('"');
    }
    return out;
}

} // namespace

//==============================================================================
TEST_CASE ("Key collection scan: deteccion de tom em faixas reais (diagnostico opt-in)",
           "[collection]")
{
    const juce::String collectionPath =
        juce::SystemStats::getEnvironmentVariable ("DJDECK_KEY_COLLECTION", juce::String {});

    if (collectionPath.isEmpty())
        return;   // opt-in: nao definido -> salta em silencio (nao parte a suite)

    juce::File collection (collectionPath);
    if (! collection.exists() || ! collection.isDirectory())
    {
        std::cout << "[keyscan] ERRO: caminho nao e' directorio valido: "
                  << collectionPath.toStdString() << "\n";
        REQUIRE (false);
        return;
    }

    // O modelo openkeyscan3 tem de estar ao lado do executavel (POST_BUILD copia).
    KeyModelSession& session = KeyModelSession::get();
    if (! session.isAvailable())
    {
        std::cout << "[keyscan] ERRO: modelo openkeyscan3 indisponivel: "
                  << session.getLastError().toStdString() << "\n";
        REQUIRE (false);
        return;
    }

    // Enumera + filtra audio (recursivo).
    juce::Array<juce::File> allFiles = collection.findChildFiles (juce::File::findFiles, true);
    juce::Array<juce::File> audioFiles;
    for (const auto& f : allFiles)
        if (isAudioFile (f))
            audioFiles.add (f);

    REQUIRE (audioFiles.size() > 0);   // caminho tem de ter faixas de audio

    int maxFiles = audioFiles.size();
    const juce::String limitStr =
        juce::SystemStats::getEnvironmentVariable ("DJDECK_KEYSCAN_LIMIT", juce::String {});
    if (limitStr.isNotEmpty())
        maxFiles = juce::jmin (maxFiles, limitStr.getIntValue());

    // Opcional: limita a analise de tom aos primeiros N segundos de cada faixa.
    // A key e'estavel ao longo da faixa; um segmento basta para medir accuracia
    // e evita a inferencia ONNX da faixa inteira (~55 s/faixa -> ~10-20 s/faixa).
    // 0 / ausente = faixa inteira (caminho de producao completo).
    const double segmentSeconds =
        juce::SystemStats::getEnvironmentVariable ("DJDECK_KEYSCAN_SEGMENT_SECONDS",
                                                   juce::String {}).getDoubleValue();

    // Amostra representativa: copia para um std::vector e embaralha com
    // std::shuffle (mt19937, seed fixa) antes de aplicar o LIMIT. Sem isto,
    // "primeiras N" ficava viciado na ordem do filesystem (pastas alfabeticas
    // primeiro -> um genero domina a amostra). Seed fixa -> mesma amostra
    // reproduzivel entre corridas.
    // (std::vector + std::shuffle em vez de permuta in-place em juce::Array:
    //  as trocas via operator[] de Array nao persistiram na validacao.)
    std::vector<juce::File> workFiles;
    workFiles.reserve ((size_t) audioFiles.size());
    for (int i = 0; i < audioFiles.size(); ++i)
        workFiles.push_back (audioFiles[i]);

    if (maxFiles < (int) workFiles.size())
    {
        std::mt19937 rng (20261229u);
        std::shuffle (workFiles.begin(), workFiles.end(), rng);
    }

    std::cout << "[keyscan] coleccao: " << collectionPath.toStdString() << "\n";
    std::cout << "[keyscan] faixas de audio encontradas: " << audioFiles.size()
              << " (a processar: " << maxFiles << ")\n";
    std::cout.flush();

    //--------------------------------------------------------------------------
    // Varredura: replica AnalysisService::runPipeline (decode + observer + KeyAnalyzer).
    //--------------------------------------------------------------------------
    juce::AudioFormatManager formatManager;
    formatManager.registerBasicFormats();
    TagLibReader tagReader;

    std::vector<ScanRow> rows;
    rows.reserve ((size_t) maxFiles);

    int scanned = 0, decodeErrors = 0, emptyKeys = 0;
    double confSum = 0.0, confMin = 1.0, confMax = 0.0;
    int ambiguousCount = 0;
    std::map<std::string, int> camelotCounts;

    // CSV INCREMENTAL: abre antes do loop e escreve cada linha assim que a
    // faixa e' processada (flush por faixa). Uma corrida longa (amostras de
    // ~1h) interrompida mantem os resultados parciais no disco em vez de os
    // perder todos; tambem permite acompanhar o progresso pelo ficheiro.
    juce::String csvPathStr =
        juce::SystemStats::getEnvironmentVariable ("DJDECK_KEYSCAN_CSV", juce::String {});
    juce::File csvFile;
    if (csvPathStr.isEmpty())
        csvFile = juce::File::getCurrentWorkingDirectory().getChildFile ("keyscan_results.csv");
    else
        csvFile = juce::File (csvPathStr);
    const std::string csvPathStd = csvFile.getFullPathName().toStdString();
    std::ofstream csv (csvPathStd, std::ios::binary);
    REQUIRE (csv.is_open());
    csv << "file,detected_classical,detected_camelot,confidence,margin,ambiguous,"
           "tagged_key,has_tag,tag_camelot,match,error\n";

    int withTag = 0, tagParsed = 0, tagMatch = 0, tagMismatch = 0;

    for (int i = 0; i < maxFiles; ++i)
    {
        const juce::File& f = workFiles[(size_t) i];
        ScanRow row;
        row.file = f.getFileName();

        TrackAnalysisPipeline pipeline (formatManager);
        KeyAnalyzer keyAnalyser;
        bool keyInit = false;
        double samplesFed = 0.0;

        pipeline.addBlockObserver ([&] (const juce::AudioBuffer<float>& mono,
                                        juce::int64, double nativeRate)
        {
            if (segmentSeconds > 0.0 && nativeRate > 0.0 && samplesFed / nativeRate >= segmentSeconds)
                return;   // segmento alcancado: para de alimentar o KeyAnalyzer
            if (! keyInit)
                keyInit = keyAnalyser.initialise (nativeRate);
            if (keyInit && mono.getNumSamples() > 0)
            {
                keyAnalyser.pushSamples (mono.getReadPointer (0), mono.getNumSamples());
                samplesFed += (double) mono.getNumSamples();
            }
        });

        const juce::uint32 trackStartMs = juce::Time::getMillisecondCounter();
        const AnalysisResult result = pipeline.analyse (f, (juce::int64) i, nullptr, nullptr);
        const bool ok = result.error.isEmpty() && ! result.cancelled && keyInit;

        if (ok)
        {
            const KeyAnalysisResult key = keyAnalyser.finish();
            row.detectedClassical = key.classical;
            row.detectedCamelot   = key.camelot;
            row.confidence        = key.confidence;
            row.margin            = key.margin;
            row.ambiguous         = key.ambiguous;

            if (key.classical.isEmpty())
                ++emptyKeys;
            else
            {
                ++camelotCounts[key.camelot.toStdString()];
                confSum += key.confidence;
                confMin  = juce::jmin (confMin, (double) key.confidence);
                confMax  = juce::jmax (confMax, (double) key.confidence);
                if (key.ambiguous) ++ambiguousCount;
            }
        }
        else
        {
            row.error = result.error;
            ++decodeErrors;
        }

        // Tag do ficheiro (TagLib) + normalizacao para Camelot.
        const TrackMetadata meta = tagReader.readMetadata (f);
        row.hasTag = meta.isValid && meta.key.isNotEmpty();
        row.taggedKey = meta.key;
        if (row.hasTag)
        {
            row.tagCamelot = normalizeTagToCamelot (meta.key.toStdString());
            if (! row.tagCamelot.empty() && row.detectedCamelot.isNotEmpty())
                row.match = (row.tagCamelot == row.detectedCamelot.toStdString()) ? 1 : 0;
        }

        rows.push_back (row);
        ++scanned;

        // Escreve a linha no CSV ja (incremental) + acumula as contagens de tags.
        if (row.hasTag)                  ++withTag;
        if (! row.tagCamelot.empty())    ++tagParsed;
        if (row.match == 1)              ++tagMatch;
        else if (row.match == 0)         ++tagMismatch;
        {
            std::string line;
            line += csvField (row.file.toStdString());              line += ",";
            line += csvField (row.detectedClassical.toStdString()); line += ",";
            line += csvField (row.detectedCamelot.toStdString());   line += ",";
            line += f2s (row.confidence);                           line += ",";
            line += f2s (row.margin);                               line += ",";
            line += (row.ambiguous ? "1" : "0");                    line += ",";
            line += csvField (row.taggedKey.toStdString());         line += ",";
            line += (row.hasTag ? "1" : "0");                       line += ",";
            line += csvField (row.tagCamelot);                      line += ",";
            line += (row.match >= 0 ? std::to_string (row.match) : "-1"); line += ",";
            line += csvField (row.error.toStdString());
            csv << line << "\n";
            csv.flush();
        }

        const double trackSecs = (juce::Time::getMillisecondCounter() - trackStartMs) / 1000.0;
        std::cout << "[keyscan] (" << scanned << "/" << maxFiles << ") " << row.file.toStdString()
                  << " -> " << (row.detectedCamelot.isEmpty() ? std::string ("?")
                                                              : row.detectedCamelot.toStdString())
                  << " conf=" << f2s (row.confidence, 2)
                  << " [" << f2s (trackSecs, 1) << "s]\n";
        std::cout.flush();
    }

    //--------------------------------------------------------------------------
    // CSV fechado (as linhas foram escritas incrementalmente no loop).
    //--------------------------------------------------------------------------
    csv.flush();
    REQUIRE (csv.good());

    //--------------------------------------------------------------------------
    // Resumo (stdout).
    //--------------------------------------------------------------------------
    const int detected = scanned - emptyKeys - decodeErrors;
    std::cout << "\n================ KEYSCAN RESUMO ================\n";
    std::cout << "Coleccao           : " << collectionPath.toStdString() << "\n";
    std::cout << "Faixas processadas : " << scanned << "\n";
    std::cout << "Erros de decode    : " << decodeErrors << "\n";
    std::cout << "Keys vazias        : " << emptyKeys << "\n";
    std::cout << "Confianca (detectadas): media=" << (detected > 0 ? f2s (confSum / detected, 3) : "n/a")
              << "  min=" << (detected > 0 ? f2s (confMin, 3) : "n/a")
              << "  max=" << (detected > 0 ? f2s (confMax, 3) : "n/a") << "\n";
    std::cout << "Ambiguas (margem<0.15): " << ambiguousCount << "\n";
    std::cout << "\n-- Distribuicao de keys detectadas (Camelot) --\n";
    for (const auto& kv : camelotCounts)
        std::cout << "  " << kv.first << " : " << kv.second << "\n";
    std::cout << "\n-- Tags --\n";
    std::cout << "Com tag de tom     : " << withTag << " / " << scanned << "\n";
    std::cout << "Tags interpretaveis: " << tagParsed << "\n";
    if (tagParsed > 0)
        std::cout << "Accuracia vs tag  : " << tagMatch << "/" << tagParsed
                  << " = " << f2s (100.0 * tagMatch / tagParsed, 1)
                  << "%  (mismatch: " << tagMismatch << ")\n";
    std::cout << "\nCSV: " << csvPathStd << "\n";
    std::cout << "=================================================\n";
    std::cout.flush();

    //--------------------------------------------------------------------------
    // Asserts de sanidade (e ferramenta de medicao, nao gate estrito).
    //--------------------------------------------------------------------------
    REQUIRE (scanned > 0);

    // Toda a key detectada nao-vazia tem de ser um Camelot valido (^\d{1,2}[AB]$).
    int invalidCamelot = 0;
    for (const auto& r : rows)
    {
        const std::string c = r.detectedCamelot.toStdString();
        if (c.empty()) continue;
        bool ok = (c.size() >= 2 && c.size() <= 3);
        if (ok)
            for (size_t k = 0; k + 1 < c.size(); ++k)
                if (! std::isdigit (static_cast<unsigned char> (c[k]))) { ok = false; break; }
        const char last = c.back();
        if (ok && last != 'A' && last != 'B') ok = false;
        if (! ok) ++invalidCamelot;
    }
    CHECK (invalidCamelot == 0);
}
//==============================================================================
// Regressão de acentuação: nenhum rótulo de UI pode chegar à tela em mojibake.
//
// Causa que este teste protege: em JUCE 9, juce::String(const char*) usa
// CharPointer_ASCII, que converte CADA byte >= 0x80 em um code point Latin-1.
// Assim, "Título" (UTF-8: 54 C3 AD ...) vira "TÃtulo" (U+00C3, U+00AD) e
// "Álbum" (UTF-8: C3 81 ...) vira "Ã" + U+0081 (caixa de substituição).
// A correção é passar UTF-8 explicitamente: juce::String::fromUTF8(u8"...").
//==============================================================================

#include <catch2/catch_test_macros.hpp>

#include <juce_core/juce_core.h>

#include "PlaylistColumns.h"

#include <algorithm>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace
{
// Reconhece as assinaturas clássicas de UTF-8 lido como Windows-1252.
bool contemMojibake (const juce::String& texto)
{
    const auto utf8 = texto.toUTF8();
    const std::string bytes (utf8.getAddress());

    const auto contem = [&bytes] (const char* sequencia)
    {
        return bytes.find (sequencia) != std::string::npos;
    };

    // U+FFFD (caixa de substituição "□").
    if (contem ("\xEF\xBF\xBD"))
        return true;

    // "—" (E2 80 94) lido como Latin-1 vira "â€" (U+00E2 U+20AC ...).
    if (contem ("\xC3\xA2\xE2\x82\xAC") || contem ("\xC3\xA2\xC2\x80"))
        return true;

    // Um byte de continuação UTF-8 lido como Latin-1 vira "Ã" (U+00C3)
    // seguido de U+0080..U+00BF, codificado em UTF-8 como C3 83 C2 xx.
    for (size_t i = 0; i + 3 < bytes.size(); ++i)
    {
        const auto b = [] (unsigned char c) { return static_cast<unsigned char> (c); };

        if (b (bytes[i]) == 0xC3 && b (bytes[i + 1]) == 0x83
            && b (bytes[i + 2]) == 0xC2
            && b (bytes[i + 3]) >= 0x80 && b (bytes[i + 3]) <= 0xBF)
            return true;
    }

    return false;
}

std::string bytesUtf8 (const juce::String& texto)
{
    const auto utf8 = texto.toUTF8();
    return std::string (utf8.getAddress());
}

// Varredura estática: todo literal não-ASCII em Source/ precisa declarar
// explicitamente sua codificação (u8"..." em C++17, L"..." para wide).
// Um literal nu com acento volta a usar String(const char*) e quebra.
// O NOME de um caso de teste e' um literal nao-ASCII legitimo: nunca vai
// para a tela da aplicacao — vai para o relatorio do Catch2. O que interessa
// guardar e' o VALOR (um nome de ficheiro, uma string comparada).
//
// A distincao: o literal e' o PRIMEIRO argumento de uma macro de nomeacao
// (TEST_CASE, SECTION, ...). Nesse caso e' um nome.
bool eNomeDeCaso (const std::string& fonte, size_t posicaoDoLiteral)
{
    static const char* const macrosDeNomeacao[] = {
        "TEST_CASE", "TEST_CASE_METHOD", "SECTION", "SCENARIO", "GIVEN", "WHEN", "THEN"
    };

    // O inicio da linha: entre o `(` da macro e o literal so pode haver
    // espaco em branco (o literal e' o primeiro argumento).
    const auto inicioDaLinha = fonte.rfind ('\n', posicaoDoLiteral);
    const auto inicio = (inicioDaLinha == std::string::npos) ? 0 : inicioDaLinha + 1;
    const std::string ate = fonte.substr (inicio, posicaoDoLiteral - inicio);

    for (const auto* macro : macrosDeNomeacao)
    {
        // A macro pode vir seguida de espaco ou nao: `TEST_CASE ("...")` e
        // `TEST_CASE("...")` sao as duas formas.
        const std::string nome = std::string (macro);
        const auto pos = ate.rfind (nome);
        if (pos == std::string::npos)
            continue;

        // Entre a macro e o literal so pode haver o parentese e espaco — entao
        // o literal e' o primeiro argumento.
        const std::string meio = ate.substr (pos + nome.size());
        if (meio.find_first_not_of (" (\t") == std::string::npos)
            return true;
    }

    return false;
}

std::vector<std::string> literaisNaoCodificados (const std::string& fonte)
{
    std::vector<std::string> encontrados;
    bool emLinha = false;
    bool emBloco = false;

    for (size_t i = 0; i < fonte.size();)
    {
        const char c = fonte[i];

        if (emLinha)
        {
            if (c == '\n') emLinha = false;
            ++i;
            continue;
        }
        if (emBloco)
        {
            if (c == '*' && i + 1 < fonte.size() && fonte[i + 1] == '/')
            {
                emBloco = false;
                i += 2;
            }
            else
            {
                ++i;
            }
            continue;
        }
        if (c == '/' && i + 1 < fonte.size() && fonte[i + 1] == '/')
        {
            emLinha = true;
            i += 2;
            continue;
        }
        if (c == '/' && i + 1 < fonte.size() && fonte[i + 1] == '*')
        {
            emBloco = true;
            i += 2;
            continue;
        }

        if (c != '"' && c != '\'')
        {
            ++i;
            continue;
        }

        const char aspas = c;
        const bool prefixado = (i >= 2 && fonte[i - 2] == 'u' && fonte[i - 1] == '8')
                             || (i >= 1 && fonte[i - 1] == 'L');

        const size_t inicio = i;
        ++i;
        while (i < fonte.size())
        {
            if (fonte[i] == '\\')
            {
                i += 2;
                continue;
            }
            if (fonte[i] == aspas)
            {
                ++i;
                break;
            }
            ++i;
        }

        const std::string literal = fonte.substr (inicio, i - inicio);
        const bool temNaoAscii = std::any_of (literal.begin(), literal.end(),
                                             [] (unsigned char b) { return b > 0x7F; });

        // Um literal que e' o NOME de um caso de teste nao e' um problema.
        if (aspas == '"' && temNaoAscii && ! prefixado && ! eNomeDeCaso (fonte, inicio))
            encontrados.push_back (literal);
    }

    return encontrados;
}
} // namespace

TEST_CASE("Cabeçalhos da playlist decodificam acentos UTF-8", "[ui][utf8]")
{
    const auto colunas = getPlaylistColumnDefinitions();
    REQUIRE (colunas.size() == 7);

    // Bytes UTF-8 esperados, escritos como u8 para não depender da conversão
    // que estamos testando.
    const std::vector<std::string> esperados {
        "#", u8"Título", "Artista", u8"Álbum", "BPM", "Tempo", "Tonalidade"
    };

    for (size_t i = 0; i < esperados.size(); ++i)
    {
        const auto& cabecalho = colunas[i].header;

        INFO ("coluna " << i << ": " << bytesUtf8 (cabecalho));
        CHECK (bytesUtf8 (cabecalho) == esperados[i]);
        CHECK_FALSE (contemMojibake (cabecalho));
    }
}

TEST_CASE("Nenhum rótulo não-ASCII em Source/ usa literal sem codificação explícita", "[ui][utf8]")
{
    const juce::File diretorio { DJDECK_SOURCE_DIR };
    REQUIRE (diretorio.isDirectory());

    juce::Array<juce::File> arquivos;
    diretorio.findChildFiles (arquivos, juce::File::findFiles, false, "*.cpp");
    diretorio.findChildFiles (arquivos, juce::File::findFiles, false, "*.h");
    REQUIRE (arquivos.size() > 0);

    // Os TESTES tambem entram na varredura.
    //
    // Motivo (medido): um literal cru com acentos num TESTE nasce em
    // mojibake (o MSVC le-o na codepage do sistema). Num valor ESPERADO isso
    // fabrica um bug que nao existe — e num valor lido de um ficheiro, masca
    // um bug que existe. Durante o trabalho do caminho Unicode, um literal
    // assim no album causou um "mojibake" que era do teste, nao do produto.
    const juce::File diretorioTestes { DJDECK_TEST_DIR };
    REQUIRE (diretorioTestes.isDirectory());

    juce::Array<juce::File> arquivosTestes;
    diretorioTestes.findChildFiles (arquivosTestes, juce::File::findFiles, false, "*.cpp");
    diretorioTestes.findChildFiles (arquivosTestes, juce::File::findFiles, false, "*.h");
    REQUIRE (arquivosTestes.size() > 0);
    arquivos.addArray (arquivosTestes);

    int verificados = 0;

    for (const auto& arquivo : arquivos)
    {
        std::ifstream entrada (arquivo.getFullPathName().toStdString(), std::ios::binary);
        REQUIRE (entrada.good());

        const std::string fonte ((std::istreambuf_iterator<char> (entrada)),
                                 std::istreambuf_iterator<char>());

        const auto literais = literaisNaoCodificados (fonte);

        // O relatorio vai JUNTO com a asercao: um `INFO` dentro do `for`
        // fecha o seu escopo antes do `CHECK` e a falha sai sem dizer QUAL
        // ficheiro nem QUAL literal — uma guarda que nao diz o que apanhou
        // obriga a ir procurar a la. Aqui o `INFO` esta no escopo do bloco,
        // portanto continua activo durante o `CHECK`.
        std::string relatorio;
        for (const auto& literal : literais)
            relatorio += "\n    " + arquivo.getFileName().toStdString() + ": " + literal;

        INFO (relatorio);
        CHECK (literais.empty());
        ++verificados;
    }

    CHECK (verificados > 30);
}

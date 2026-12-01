//==============================================================================
// Testes de LibraryOpenReport (M4).
//
// M4: a falha de abertura do banco da GUI ia apenas para o log — a aplicacao
// seguia com a conexao fechada, a biblioteca aparecia vazia e nada era
// persistido, sem aviso nenhum ao utilizador. A regra do que dizer (e quando
// dizer) vive em LibraryOpenReport, isolada da janela, para poder ser testada.
//
// Escritos ANTES do codigo de producao (RED -> GREEN).
//==============================================================================
#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include "LibraryOpenReport.h"

#include <juce_core/juce_core.h>

// `using` deliberado: ha um REQUIRE_ com `||` cuja decomposicao encadeada
// o Catch2 nao suporta, por isso a expressao e avaliada numa variavel local.

//==============================================================================
TEST_CASE ("M4: relatorio nao construido nao pede aviso", "[hotfix][M4]")
{
    LibraryOpenReport report;   // construtor por omissao: nada foi avaliado

    REQUIRE_FALSE (report.isKnown());
    REQUIRE_FALSE (report.succeeded());
    REQUIRE_FALSE (report.shouldWarnUser());   // nao ha nada para avisar ainda

    // Os textos continuam utilizaveis (vazios), para quem os usar sem state.
    REQUIRE (report.warningTitle().isEmpty());
    REQUIRE (report.warningMessage().isEmpty());
}

//==============================================================================
TEST_CASE ("M4: banco aberto nao gera aviso", "[hotfix][M4]")
{
    const LibraryOpenReport report { true, juce::String() };

    REQUIRE (report.isKnown());
    REQUIRE (report.succeeded());
    REQUIRE_FALSE (report.shouldWarnUser());
    REQUIRE (report.warningTitle().isEmpty());
    REQUIRE (report.warningMessage().isEmpty());
}

//==============================================================================
TEST_CASE ("M4: falha de abertura pede aviso e descreve a consequencia",
           "[hotfix][M4]")
{
    const juce::String erro = juce::String::fromUTF8 (u8"unable to open database file");
    const LibraryOpenReport report { false, erro };

    REQUIRE (report.isKnown());
    REQUIRE_FALSE (report.succeeded());
    REQUIRE (report.shouldWarnUser());

    REQUIRE_FALSE (report.warningTitle().isEmpty());

    const auto mensagem = report.warningMessage();

    // A consequencia tem de estar dita: sem o banco a biblioteca fica vazia.
    REQUIRE (mensagem.isNotEmpty());
    REQUIRE (mensagem.containsIgnoreCase ("biblioteca"));
    REQUIRE (mensagem.containsIgnoreCase ("vazia"));

    // E a causa tecnica tem de acompanhar, senao o aviso nao serve de nada.
    REQUIRE (mensagem.contains (erro));
}

//==============================================================================
TEST_CASE ("M4: falha sem descricao usa texto generico, sem placeholder",
           "[hotfix][M4]")
{
    const LibraryOpenReport report { false, juce::String() };

    REQUIRE (report.shouldWarnUser());

    const auto mensagem = report.warningMessage();

    // Sem `getLastError()` o aviso continua completo: nao pode ficar vazio
    // nem exibir um buraco onde estaria o erro.
    REQUIRE (mensagem.isNotEmpty());
    REQUIRE (mensagem.containsIgnoreCase ("biblioteca"));
    REQUIRE_FALSE (mensagem.contains (" EXCEPTION_DESCRIPTION "));
    REQUIRE_FALSE (mensagem.trim().endsWith (":"));
}

//==============================================================================
TEST_CASE ("M4: o relatorio avisa que a persistencia fica desligada",
           "[hotfix][M4]")
{
    const LibraryOpenReport report { false, juce::String::fromUTF8 (u8"disco cheio") };
    const auto mensagem = report.warningMessage();

    // Sem banco aberto, saveLibrary() sai cedo: o utilizador tem de saber
    // que o que ele fizer nao sobrevive ao fecho da aplicacao.
    const bool falaDePersistencia =
        mensagem.containsIgnoreCase ("gravad")
     || mensagem.containsIgnoreCase ("salv")
     || mensagem.containsIgnoreCase ("persist");
    REQUIRE (falaDePersistencia);
}

//==============================================================================
TEST_CASE ("M4: textos estaveis entre chamadas", "[hotfix][M4]")
{
    const LibraryOpenReport report { false, "erro de teste" };

    REQUIRE (report.warningTitle() == report.warningTitle());
    REQUIRE (report.warningMessage() == report.warningMessage());
}
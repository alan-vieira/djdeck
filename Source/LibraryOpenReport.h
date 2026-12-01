/*
  ==============================================================================

    LibraryOpenReport.h

    Relatorio da abertura da conexao GUI do banco da biblioteca.

  ==============================================================================
*/

#pragma once

#include <juce_core/juce_core.h>

//==============================================================================
// M4: a falha de abertura do banco da GUI ia apenas para o log — a aplicacao
// seguia com a conexao fechada, a biblioteca aparecia vazia e nada era
// persistido, sem aviso nenhum ao utilizador.
//
// Esta classe isola a REGRA (o que dizer e quando dizer) para que possa ser
// testada sem instanciar a janela — o mesmo padrao de DeckMasterState (M1).
// O MainComponent constroi o relatorio e, se shouldWarnUser() for verdadeiro,
// mostra warningTitle()/warningMessage() ao utilizador.
//
// A mensagem descreve a CONSEQUENCIA (biblioteca vazia, nada persistido) e
// inclui a causa tecnica quando existir: sem o banco aberto, saveLibrary()
// sai cedo e nada do que o utilizador fizer sobrevive ao fecho da aplicacao.
//==============================================================================
class LibraryOpenReport
{
public:
    // Estado indeterminado: nada foi avaliado ainda.
    LibraryOpenReport() = default;

    // `openedSucceeded` e o resultado de LibraryDatabase::open(); `errorText`
    // e o getLastError() correspondente (pode ser vazio).
    LibraryOpenReport (bool openedSucceeded, const juce::String& errorText);

    // Verdadeiro quando algum resultado de abertura foi registado.
    [[nodiscard]] bool isKnown() const;

    // Verdadeiro quando o banco abriu.
    [[nodiscard]] bool succeeded() const;

    // Verdadeiro quando o utilizador tem de ser avisado (a abertura falhou).
    [[nodiscard]] bool shouldWarnUser() const;

    // Titulo da caixa de aviso; vazio quando nao ha aviso.
    [[nodiscard]] juce::String warningTitle() const;

    // Mensagem do aviso: descreve a consequencia (biblioteca vazia, nada
    // persistido) e inclui a causa tecnica quando existir. Vazia quando nao
    // ha aviso.
    [[nodiscard]] juce::String warningMessage() const;

private:
    bool known = false;
    bool opened = false;
    juce::String error;
};
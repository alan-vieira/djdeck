#include "LibraryOpenReport.h"

//==============================================================================
LibraryOpenReport::LibraryOpenReport (bool openedSucceeded, const juce::String& errorText)
    : known (true), opened (openedSucceeded), error (errorText)
{
}

//==============================================================================
bool LibraryOpenReport::isKnown() const
{
    return known;
}

bool LibraryOpenReport::succeeded() const
{
    return known && opened;
}

bool LibraryOpenReport::shouldWarnUser() const
{
    return known && ! opened;
}

juce::String LibraryOpenReport::warningTitle() const
{
    if (! shouldWarnUser())
        return {};

    return juce::String::fromUTF8 (u8"djdeck — biblioteca indisponível");
}

juce::String LibraryOpenReport::warningMessage() const
{
    if (! shouldWarnUser())
        return {};

    // Consequencia primeiro: e isso que o utilizador precisa de saber.
    juce::String message = juce::String::fromUTF8 (
        u8"Não foi possível abrir a base de dados da biblioteca." "\n\n"
        u8"A biblioteca aparece vazia e nada será gravado: as faixas, "
        u8"análises e alterações feitas agora não serão persistidas ao "
        u8"fechar a aplicação." "\n\n");

    // Causa tecnica: varia por maquina (disco, permissoes, ficheiro
    // bloqueado), por isso e incluida — mas nunca deixa um buraco na
    // mensagem quando getLastError() devolve uma string vazia.
    if (error.isNotEmpty())
        message += error;

    return message;
}
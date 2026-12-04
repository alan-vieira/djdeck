#include "DeckMasterState.h"
#include <juce_core/juce_core.h>

//==============================================================================
int DeckMasterState::setSyncFollower (int deckId)
{
    // A app tem dois decks: o par de um e o outro.
    int master = 0;

    if (deckId == 1)
        master = 2;
    else if (deckId == 2)
        master = 1;

    if (master == 0)
        return 0;   // deck que nao existe: nao ha par, nao mexe no estado

    masterDeck = master;
    return masterDeck;
}

//==============================================================================
void DeckMasterState::setMaster (int deckId, bool isMaster)
{
    // Deck 0 (ou invalido) nao existe: nao ha master.
    if (deckId <= 0)
        return;

    if (isMaster)
    {
        // No maximo um deck e master: ativar o MASTER de um deck move o
        // master para ele.
        masterDeck = deckId;
    }
    else if (masterDeck == deckId)
    {
        // Desligar o MASTER do deck que e master deixa a relacao sem master.
        masterDeck = 0;
    }
}

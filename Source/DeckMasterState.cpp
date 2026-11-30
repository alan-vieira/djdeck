#include "DeckMasterState.h"
#include <juce_core/juce_core.h>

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

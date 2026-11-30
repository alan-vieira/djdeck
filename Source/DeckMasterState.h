#pragma once

//==============================================================================
// M1: qual deck e o MASTER na relacao master/escravo.
//
// Regra: no maximo um deck e master. Ligar o MASTER de um deck move o master
// para esse deck (desligando o do outro). Desligar o MASTER do deck que e
// master deixa a relacao sem master.
//
// A regra vive aqui, fora da GUI, para poder ser testada sem instanciar o
// MainComponent. Ver `.hermes/plans/2026-11-21_201500-key-lock-and-deck-sync.md`
// ("MASTER define quem e o master").
//==============================================================================
class DeckMasterState
{
public:
    void setMaster (int deckId, bool isMaster);

    // 0 = nenhum deck e master.
    [[nodiscard]] int getMasterDeck() const noexcept { return masterDeck; }
    [[nodiscard]] bool isMaster (int deckId) const noexcept { return masterDeck == deckId; }
    [[nodiscard]] bool hasMaster() const noexcept { return masterDeck != 0; }

private:
    int masterDeck = 0;
};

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

    //==========================================================================
    // SYNC: "este deck passa a seguir o outro".
    //
    // O botao SYNC do cabecalho significa isso, e o resultado passa a ser
    // EXACTAMENTE o do MASTER: quem e seguido passa a master (so ha um), e a
    // maquina de estado aplica a razao ao escravo. Antes, o SYNC era um
    // caminho proprio — um one-shot pelo slider de pitch, que truncava a
    // +-16% em silencio e deixava a faixa do escravo desafinada.
    //
    // A app tem dois decks, por isso o par de um deck e o outro. Devolve o id
    // do novo master (0 se o deck nao existir; nesse caso o estado nao mexe).
    int setSyncFollower (int deckId);

    // 0 = nenhum deck e master.
    [[nodiscard]] int getMasterDeck() const noexcept { return masterDeck; }
    [[nodiscard]] bool isMaster (int deckId) const noexcept { return masterDeck == deckId; }
    [[nodiscard]] bool hasMaster() const noexcept { return masterDeck != 0; }

private:
    int masterDeck = 0;
};

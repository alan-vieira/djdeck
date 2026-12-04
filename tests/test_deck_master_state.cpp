//==============================================================================
// Testes de regressao do botao MASTER (achado M1 da auditoria 2026-11-30).
// Escritos ANTES do codigo de producao (RED -> GREEN).
//
// M1 — `onMasterToggled` era disparado pelo cabecalho do deck mas NINGUEM
//      recebia o callback: o botao MASTER nao fazia nada. O plano
//      `.hermes/plans/2026-11-21_201500-key-lock-and-deck-sync.md` define a
//      semantica: "MASTER define quem e o master".
//
// A regra fica numa classe sem GUI para ser testada isoladamente; o
// MainComponent e quem a aplica aos decks.
//==============================================================================
#include <catch2/catch_test_macros.hpp>

#include "DeckMasterState.h"

TEST_CASE ("M1: so um deck e master", "[hotfix][M1]")
{
    DeckMasterState state;

    REQUIRE_FALSE (state.hasMaster());
    REQUIRE (state.getMasterDeck() == 0);

    state.setMaster (1, true);
    REQUIRE (state.hasMaster());
    REQUIRE (state.isMaster (1));
    REQUIRE (state.getMasterDeck() == 1);

    // Ligar o MASTER do deck 2 move o master para o deck 2.
    state.setMaster (2, true);
    REQUIRE (state.isMaster (2));
    REQUIRE_FALSE (state.isMaster (1));
    REQUIRE (state.getMasterDeck() == 2);

    // Desligar o MASTER de um deck que NAO e master nao muda nada.
    state.setMaster (1, false);
    REQUIRE (state.isMaster (2));
    REQUIRE (state.getMasterDeck() == 2);

    // Desligar o MASTER do deck que e master deixa a relacao sem master.
    state.setMaster (2, false);
    REQUIRE_FALSE (state.hasMaster());
    REQUIRE (state.getMasterDeck() == 0);
}

TEST_CASE ("M1: ids de deck invalidos sao ignorados", "[hotfix][M1]")
{
    DeckMasterState state;

    state.setMaster (0, true);
    REQUIRE_FALSE (state.hasMaster());

    state.setMaster (-3, true);
    REQUIRE_FALSE (state.hasMaster());
}


//==============================================================================
// B2: o SYNC do cabecalho passa a usar a MESMA maquina de estado do MASTER.
//
// O caminho antigo (um one-shot de +-16% em silencio, sem key lock) E' AINDA
// a razao que a v0.7.8 ja tinha substituido noutro lugar. A regra fica aqui,
// fora da GUI: carregar no SYNC de um deck significa "este deck segue o
// outro" — quem e seguido passa a master.
//==============================================================================
TEST_CASE ("M1: SYNC num deck faz o OUTRO passar a master", "[hotfix][M1]")
{
    DeckMasterState state;

    // Sem master: SYNC no deck 1 -> o deck 2 passa a master.
    REQUIRE (state.setSyncFollower (1) == 2);
    REQUIRE (state.getMasterDeck() == 2);
    REQUIRE_FALSE (state.isMaster (1));

    // SYNC no outro deck: os papeis trocam (so ha um master).
    REQUIRE (state.setSyncFollower (2) == 1);
    REQUIRE (state.getMasterDeck() == 1);
    REQUIRE (state.isMaster (2) == false);
}

TEST_CASE ("M1: SYNC com deck invalido nao mexe no estado", "[hotfix][M1]")
{
    DeckMasterState state;
    state.setSyncFollower (1);
    REQUIRE (state.getMasterDeck() == 2);

    // Um deck que nao existe (a app tem dois): nao ha par, nao ha master novo.
    REQUIRE (state.setSyncFollower (0) == 0);
    REQUIRE (state.getMasterDeck() == 2);

    REQUIRE (state.setSyncFollower (3) == 0);
    REQUIRE (state.getMasterDeck() == 2);

    REQUIRE (state.setSyncFollower (-1) == 0);
    REQUIRE (state.getMasterDeck() == 2);
}

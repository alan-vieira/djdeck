#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include <juce_gui_basics/juce_gui_basics.h>

#include "JogWheelComponent.h"

//==============================================================================
// O centro do jog mostra o BPM EFETIVO: o BPM base da faixa multiplicado
// pela variacao de pitch. Antes o disco nao era avisado quando o slider
// mudava e ficava preso ao valor original.
TEST_CASE ("Jog mostra o BPM efetivo com pitch para cima e para baixo", "[Jog]")
{
    JogWheelComponent jog (false);
    jog.setBpm (130.0);

    REQUIRE (jog.getBpm() == Catch::Approx (130.0));
    REQUIRE (jog.getEffectiveBpm() == Catch::Approx (130.0));

    jog.setPitchPercent (10.0);
    REQUIRE (jog.getPitchPercent() == Catch::Approx (10.0));
    REQUIRE (jog.getEffectiveBpm() == Catch::Approx (143.0));

    jog.setPitchPercent (-16.0);
    REQUIRE (jog.getEffectiveBpm() == Catch::Approx (109.2));

    // Limites do slider do deck: +-16%. O jog limita a +-100% (scratch),
    // mas o intervalo util do pitch e o do slider.
    jog.setPitchPercent (200.0);
    REQUIRE (jog.getPitchPercent() == Catch::Approx (100.0));
}

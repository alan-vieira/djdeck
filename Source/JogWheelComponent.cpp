#include "JogWheelComponent.h"
#include "LayoutConfig.hpp"
#include "MockColors.h"

#include <cmath>

//==============================================================================
JogWheelComponent::JogWheelComponent (bool mirroredToUse)
    : mirrored (mirroredToUse)
{
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

JogWheelComponent::~JogWheelComponent() = default;

//==============================================================================
void JogWheelComponent::updatePlatterRevolutions()
{
    if (bpm > 0.0 && audibleSeconds >= 0.0)
    {
        // Uma volta por compasso de 4 batidas: velocidade angular constante,
        // proporcional ao BPM — como um prato de vinil a 33/45 rpm.
        const auto beats = audibleSeconds * bpm / 60.0;
        platterRevolutions = beats / beatsPerRevolution;
    }
    else
    {
        // Sem BPM o unico referencial e a propria faixa.
        platterRevolutions = positionRelative;
    }
}

double JogWheelComponent::getPlatterAngle() const
{
    const auto volta = 2.0 * juce::MathConstants<double>::pi;
    auto angulo = std::fmod (platterRevolutions * volta, volta);
    if (angulo < 0.0)
        angulo += volta;
    return angulo;
}

double JogWheelComponent::getTrackProgressAngle() const
{
    const auto volta = 2.0 * juce::MathConstants<double>::pi;
    auto angulo = std::fmod (positionRelative * volta, volta);
    if (angulo < 0.0)
        angulo += volta;
    return angulo;
}

//==============================================================================
void JogWheelComponent::setBpm (double newBpm)
{
    bpm = newBpm;
    // A5: faixa nova, valor novo — o override do sync nao se aplica mais.
    effectiveBpmOverride = 0.0;
    updatePlatterRevolutions();
    repaint();
}

//==============================================================================
void JogWheelComponent::setEffectiveBpm (double bpmToUse)
{
    // A5: o BPM efectivo passa a poder vir do PLAYER (fonte de verdade
    // unica). Um comando externo (o sync) pode comandar uma razao fora da
    // faixa do slider, e o calculo a partir do valor do slider mentiria.
    effectiveBpmOverride = bpmToUse > 0.0 ? bpmToUse : 0.0;
    repaint();
}

void JogWheelComponent::setPositionRelative (double pos)
{
    positionRelative = juce::jlimit (0.0, 1.0, pos);
    audibleSeconds = -1.0;
    updatePlatterRevolutions();
    repaint();
}

void JogWheelComponent::setPlayhead (double relative, double seconds)
{
    positionRelative = juce::jlimit (0.0, 1.0, relative);
    audibleSeconds = seconds;
    updatePlatterRevolutions();
    repaint();
}

void JogWheelComponent::setPitchPercent (double percent)
{
    pitchPercent = static_cast<float> (juce::jlimit (-100.0, 100.0, percent));
    repaint();
}

//==============================================================================
double JogWheelComponent::getEffectiveBpm() const
{
    // Se um comando externo (o sync) publicou o valor, esse e' a verdade.
    if (effectiveBpmOverride > 0.0)
        return effectiveBpmOverride;

    // Caso contrario, o BPM efetivo e o BPM original com a variacao aplicada.
    return bpm * (1.0 + static_cast<double> (pitchPercent) / 100.0);
}

void JogWheelComponent::setMode (Mode newMode)
{
    if (mode == newMode)
        return;

    mode = newMode;

    if (onModeChanged != nullptr)
        onModeChanged (mode);

    repaint();
}

//==============================================================================
float JogWheelComponent::getAngleAt (juce::Point<float> position) const
{
    const auto area = getLocalBounds().toFloat();
    const auto centre = area.getCentre();
    const auto delta = position - centre;

    // 0 = topo, sentido horario. Mesmo sistema do Path::addCentredArc.
    return std::atan2 (delta.x, -delta.y);
}

//==============================================================================
void JogWheelComponent::mouseDown (const juce::MouseEvent& e)
{
    lastAngle = getAngleAt (e.position);
    dragging = true;
}

void JogWheelComponent::mouseDrag (const juce::MouseEvent& e)
{
    if (! dragging)
        return;

    const auto angle = getAngleAt (e.position);

    // Diferenca com wrap em ±pi.
    auto delta = angle - lastAngle;

    if (delta > juce::MathConstants<float>::pi)
        delta -= 2.0f * juce::MathConstants<float>::pi;

    if (delta < -juce::MathConstants<float>::pi)
        delta += 2.0f * juce::MathConstants<float>::pi;

    lastAngle = angle;

    // Modo pitch: arrasto vertical.
    if (mode == Mode::pitch)
    {
        const auto change = -e.getDistanceFromDragStartY() * 0.5f;

        pitchPercent = juce::jlimit (-100.0f, 100.0f, pitchPercent + change);
        if (onPitchChanged != nullptr)
            onPitchChanged (pitchPercent);
        repaint();
        return;
    }

    // Modo touch: arrasto circular vira deslocamento de posicao.
    // Girar para a direita (delta > 0) AVANCA o audio.
    if (onScratch != nullptr)
        onScratch (delta);
}

void JogWheelComponent::mouseUp (const juce::MouseEvent&)
{
    dragging = false;
}

void JogWheelComponent::mouseDoubleClick (const juce::MouseEvent&)
{
    // Clique no disco alterna o modo.
    setMode (mode == Mode::touch ? Mode::pitch : Mode::touch);
}

//==============================================================================
void JogWheelComponent::drawJogRings (juce::Graphics& g,
                                      const juce::Point<float>& centre,
                                      float outerRadius, float innerRadius,
                                      double platterAngle, double progressAngle)
{
    // Camadas, de fora para dentro:
    //  1) anel BRANCO, gira com a batida da musica, com um corte PRETO;
    //  2) banda PRETA com RETANGULO VERMELHO que marca o tempo da faixa;
    //  3) anel AZUL fechado e PARADO;
    //  4) fundo preto (ja pintado por paint()).
    const auto quartoGiro = juce::MathConstants<float>::halfPi;
    const auto volta = juce::MathConstants<float>::twoPi;

    // 3) Anel AZUL fechado e PARADO: so um circulo, nao gira e nao preenche.
    g.setColour (juce::Colour (0xFF1473EB));
    g.drawEllipse (centre.x - innerRadius, centre.y - innerRadius,
                   innerRadius * 2.0f, innerRadius * 2.0f, 4.0f);

    // 2) RETÂNGULO VERMELHO na banda preta: marca o TEMPO DA FAIXA. Anda
    //    conforme a agulha movel da mini waveform (posicao relativa).
    //    O retangulo corre NO ESPACO PRETO entre o anel branco (raio 46) e o
    //    anel azul (raio 32): centro em raio 39, com 8 px de altura.
    g.saveState();
    g.addTransform (juce::AffineTransform::rotation (static_cast<float> (progressAngle),
                                                    centre.x, centre.y));
    g.setColour (djdeck::layout::colours::Cue);
    g.fillRect (centre.x - 4.0f, centre.y - outerRadius + 3.0f, 8.0f, 8.0f);
    g.restoreState();

    // 1) Anel BRANCO com um GAP no topo (o fundo preto aparece cortando o
    //    anel). Gira com a BATIDA da musica — o gap e o que torna a
    //    rotacao visivel, sem nenhum traco extra desenhado em cima.
    g.saveState();
    g.addTransform (juce::AffineTransform::rotation (static_cast<float> (platterAngle),
                                                    centre.x, centre.y));

    const auto gap = volta / 18.0f; // 20 graus
    juce::Path anelBranco;
    anelBranco.addCentredArc (centre.x, centre.y, outerRadius, outerRadius, 0.0f,
                              -quartoGiro + gap * 0.5f,
                              -quartoGiro + volta - gap * 0.5f, true);
    g.setColour (djdeck::layout::colours::Primary);
    g.strokePath (anelBranco, juce::PathStrokeType (3.0f));

    g.restoreState();
}

//==============================================================================
void JogWheelComponent::paint (juce::Graphics& g)
{
    auto area = getLocalBounds();

    g.fillAll (mock::deckControlBg);

    const auto centre = area.getCentre().toFloat();

    // Jog do mock 08 (sandbox DeckZoneComponent, px reais 161/137): anel de
    // fora #D5D5D6 com corte de 16° (344°->360°) que gira com a levada;
    // preenchimento #1B1B1B; retangulo vermelho no anel a 215° (tempo da
    // faixa, estatico); elipse de dentro 137 com borda #8CACF2.
    // (Paleta literal do mock; a centralizacao e' a Fase 9 do plano.)
    {
        constexpr float kDeg2Rad = 0.017453292519943295f;
        const auto bounds = area.toFloat();
        const float outerD = juce::jmin (bounds.getWidth(), bounds.getHeight());
        const float cx = bounds.getCentreX();
        const float cy = bounds.getCentreY();
        const float jogX = cx - outerD / 2.0f;
        const float jogY = cy - outerD / 2.0f;
        const float k = outerD / 161.0f;   // escala px reais -> bounds

        // 1. Anel de fora + corte a girar com a levada (342.5->361.5 + rot).
        //    O corte GIRA com o platter (pedido do utilizador 2026-12-25);
        //    os 1.5deg de folga em cada lado cobrem o sliver de anti-aliasing
        //    do anel claro que aparecia como "resquicio" a atrapalhar o corte.
        g.setColour (juce::Colour (0xFFFFFFFF));
        g.fillEllipse (jogX, jogY, outerD, outerD);
        {
            // getPlatterAngle() devolve RADIANOS; o wedge e' especificado em
            // graus — converter antes de somar a rotacao.
            const float rot = static_cast<float> (getPlatterAngle () * 180.0
                                                  / juce::MathConstants<double>::pi);
            juce::Path wedge;
            wedge.addPieSegment (juce::Rectangle<float> (jogX, jogY, outerD, outerD),
                                 (342.5f + rot) * kDeg2Rad,
                                 (361.5f + rot) * kDeg2Rad, 0.0f);
            g.setColour (juce::Colour (0xFF1E1E1E));
            g.fillPath (wedge);
        }
        // 2. Preenchimento (deixa ver ~3.875px de anel).
        {
            const float fillD = 153.25f * k;
            g.setColour (juce::Colour (0xFF1E1E1E));
            g.fillEllipse (cx - fillD / 2.0f, cy - fillD / 2.0f, fillD, fillD);
        }
        // 3. Retangulo vermelho no anel: COMECA NO TOPO (0°) e anda com o
        //    progresso da faixa (pedido do utilizador 2026-12-25: "tem que
        //    comecar de cima"); a base 215° do mock 08 era estatica.
        {
            g.saveState();
            const float progDeg = static_cast<float> (getTrackProgressAngle () * 180.0
                                                      / juce::MathConstants<double>::pi);
            g.addTransform (juce::AffineTransform::rotation (progDeg * kDeg2Rad,
                                                             cx, cy));
            const float r = 72.5f * k;
            const float rectW = 18.75f * k;
            const float rectH = 5.0f * k;
            g.setColour (juce::Colour (0xFFD0453A));
            g.fillRoundedRectangle (cx - rectW / 2.0f, cy - r - rectH / 2.0f,
                                    rectW, rectH, 1.0f);
            g.restoreState();
        }
        // 4. Elipse de dentro 137: fill preto + borda #1473EB 2.5.
        {
            const float innerD = 137.0f * k;
            const float stroke = 2.5f * k;
            g.setColour (juce::Colour (0xFF000000));
            g.fillEllipse (cx - innerD / 2.0f, cy - innerD / 2.0f, innerD, innerD);
            juce::Path ring;
            ring.addEllipse (cx - innerD / 2.0f + stroke / 2.0f,
                             cy - innerD / 2.0f + stroke / 2.0f,
                             innerD - stroke, innerD - stroke);
            g.setColour (juce::Colour (0xFF1473EB));
            g.strokePath (ring, juce::PathStrokeType (stroke));
        }
    }

    // ---- BPM no centro: 88 x 30 px, Segoe UI Bold 24 (nao gira com o disco) ----
    // Stack BPM+pitch centrado verticalmente na elipse de dentro (137 px):
    // topo = centre.y - (bpmH + gap + pitchH) / 2.
    constexpr float kCentreGap = 4.0f;
    const float centreStackTop = centre.y
        - (djdeck::layout::jogWheel::bpm::heightPx + kCentreGap
           + djdeck::layout::jogWheel::pitch::heightPx) * 0.5f;

    g.setFont (juce::Font (juce::FontOptions (djdeck::layout::typography::fontFamily,
                                              static_cast<float> (djdeck::layout::jogWheel::bpm::sizePx),
                                              djdeck::layout::jogWheel::bpm::weight)));
    g.setColour (djdeck::layout::colours::Primary);

    const auto bpmText = bpm > 0.0 ? juce::String (getEffectiveBpm(), 2) : juce::String ("--.--");
    const auto bpmArea = juce::Rectangle<float> (
        centre.x - djdeck::layout::jogWheel::bpm::widthPx * 0.5f,
        centreStackTop,
        djdeck::layout::jogWheel::bpm::widthPx, djdeck::layout::jogWheel::bpm::heightPx);
    g.drawText (bpmText, juce::Rectangle<int> ((int) bpmArea.getX(), (int) bpmArea.getY(),
                                               (int) bpmArea.getWidth(), (int) bpmArea.getHeight()),
                juce::Justification::centred, true);

    // ---- Variacao de pitch em relacao ao BPM: 64 x 18 px, Consolas 14 ----
    const auto isUp = pitchPercent > 0.001f;
    const auto isDown = pitchPercent < -0.001f;

    const auto pitchColour = isUp ? djdeck::layout::colours::Cue
                                  : (isDown ? djdeck::layout::colours::Loop
                                            : djdeck::layout::colours::Secondary);

    g.setColour (pitchColour);
    g.setFont (juce::Font (juce::FontOptions (djdeck::layout::typography::monoFontFamily,
                                              static_cast<float> (djdeck::layout::jogWheel::pitch::sizePx),
                                              djdeck::layout::jogWheel::pitch::weight)));

    const auto direcao = isUp ? juce::String::fromUTF8 (u8"▲")
                              : (isDown ? juce::String::fromUTF8 (u8"▼") : juce::String());
    const auto percentText = (pitchPercent > 0.001f ? juce::String ("+") : juce::String())
                           + juce::String (pitchPercent, 2) + "%" + direcao;

    const auto pitchArea = juce::Rectangle<float> (
        centre.x - djdeck::layout::jogWheel::pitch::widthPx * 0.5f,
        centreStackTop + djdeck::layout::jogWheel::bpm::heightPx + kCentreGap,
        djdeck::layout::jogWheel::pitch::widthPx, djdeck::layout::jogWheel::pitch::heightPx);
    g.drawText (percentText, juce::Rectangle<int> ((int) pitchArea.getX(), (int) pitchArea.getY(),
                                                   (int) pitchArea.getWidth(), (int) pitchArea.getHeight()),
                juce::Justification::centred, true);

    // Sem rotulo de modo no jog: "TOUCH"/"PITCH" ocupavam o rodape do disco
    // sem informacao util (o modo ja e visivel pelo comportamento do jog).
}

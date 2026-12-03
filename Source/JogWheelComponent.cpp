#include "JogWheelComponent.h"
#include "LayoutConfig.hpp"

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
    g.setColour (djdeck::layout::colours::Accent);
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

    g.fillAll (djdeck::layout::colours::Panel);

    const auto centre = area.getCentre().toFloat();

    // Camadas do jog, de fora para dentro:
    //   anel BRANCO com corte PRETO — gira com a BATIDA da musica;
    //   banda PRETA com retangulo VERMELHO (= tempo da faixa);
    //   anel AZUL fechado e parado;
    //   fundo PRETO.
    drawJogRings (g, centre, 46.0f, 32.0f,
                  getPlatterAngle(), getTrackProgressAngle());

    // ---- BPM no centro: 58.49 x 20.42 px, Inter Bold 15 (nao gira com o disco) ----
    g.setFont (juce::Font (juce::FontOptions (djdeck::layout::typography::fontFamily,
                                              static_cast<float> (djdeck::layout::jogWheel::bpm::sizePx),
                                              djdeck::layout::jogWheel::bpm::weight)));
    g.setColour (djdeck::layout::colours::Primary);

    const auto bpmText = bpm > 0.0 ? juce::String (getEffectiveBpm(), 2) : juce::String ("--.--");
    const auto bpmArea = juce::Rectangle<float> (
        centre.x - djdeck::layout::jogWheel::bpm::widthPx * 0.5f,
        centre.y - djdeck::layout::jogWheel::bpm::heightPx * 0.5f - 4.0f,
        djdeck::layout::jogWheel::bpm::widthPx, djdeck::layout::jogWheel::bpm::heightPx);
    g.drawText (bpmText, juce::Rectangle<int> ((int) bpmArea.getX(), (int) bpmArea.getY(),
                                               (int) bpmArea.getWidth(), (int) bpmArea.getHeight()),
                juce::Justification::centred, true);

    // ---- Variacao de pitch em relacao ao BPM: 52 x 11 px, Inter Medium 9 ----
    const auto isUp = pitchPercent > 0.001f;
    const auto isDown = pitchPercent < -0.001f;

    const auto pitchColour = isUp ? djdeck::layout::colours::Cue
                                  : (isDown ? djdeck::layout::colours::Loop
                                            : djdeck::layout::colours::Secondary);

    g.setColour (pitchColour);
    g.setFont (juce::Font (juce::FontOptions (djdeck::layout::typography::fontFamily,
                                              static_cast<float> (djdeck::layout::jogWheel::pitch::sizePx),
                                              djdeck::layout::jogWheel::pitch::weight)));

    const auto direcao = isUp ? juce::String::fromUTF8 (u8"▲")
                              : (isDown ? juce::String::fromUTF8 (u8"▼") : juce::String());
    const auto percentText = (pitchPercent > 0.001f ? juce::String ("+") : juce::String())
                           + juce::String (pitchPercent, 2) + "%" + direcao;

    const auto pitchArea = juce::Rectangle<float> (
        centre.x - djdeck::layout::jogWheel::pitch::widthPx * 0.5f,
        centre.y + djdeck::layout::jogWheel::bpm::heightPx * 0.5f - 2.0f,
        djdeck::layout::jogWheel::pitch::widthPx, djdeck::layout::jogWheel::pitch::heightPx);
    g.drawText (percentText, juce::Rectangle<int> ((int) pitchArea.getX(), (int) pitchArea.getY(),
                                                   (int) pitchArea.getWidth(), (int) pitchArea.getHeight()),
                juce::Justification::centred, true);

    // Sem rotulo de modo no jog: "TOUCH"/"PITCH" ocupavam o rodape do disco
    // sem informacao util (o modo ja e visivel pelo comportamento do jog).
}

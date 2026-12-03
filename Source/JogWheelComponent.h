#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_graphics/juce_graphics.h>

//==============================================================================
// Jog wheel — o disco de manipulacao.
//
// NAO e um juce::Slider: o Slider nao tem o conceito de rotacao livre com
// inercia. E um Component customizado que captura os eventos de mouse.
//
// Dois modos, alternados pelo clique no disco:
//
//   | Modo    | Arrasto     | Efeito                              |
//   |---------|-------------|-------------------------------------|
//   | Touch   | circular    | faz "scratch" — move a posicao      |
//   | Pitch   | vertical    | ajusta a velocidade de reproducao  |
//
// No modo touch, o angulo de arrasto do mouse mapeia para deslocamento de
// posicao. Girar o disco PARA A DIREITA avanca o audio.
//
// O `mirrored` so move os botoes laterais (CUE, play/pause) — nao inverte o
// sentido da rotacao.
//
// Ver docs/DOCUMENTACAO_LAYOUT_UI.md §6.3.
class JogWheelComponent : public juce::Component
{
public:
    explicit JogWheelComponent (bool mirroredToUse);
    ~JogWheelComponent() override;

    void paint (juce::Graphics& g) override;

    void mouseDown (const juce::MouseEvent& e) override;
    void mouseDrag (const juce::MouseEvent& e) override;
    void mouseUp (const juce::MouseEvent& e) override;
    void mouseDoubleClick (const juce::MouseEvent& e) override;

    // BPM exibido no centro do disco.
    void setBpm (double bpm);
    double getBpm() const { return bpm; }

    // Posicao relativa de reproducao (0.0 a 1.0). Sem BPM conhecido, gira o
    // disco uma volta por faixa (compatibilidade com o comportamento antigo).
    void setPositionRelative (double pos);
    double getPositionRelative() const { return positionRelative; }

    // Posicao AUDIVEL em segundos de arquivo + posicao relativa. Com BPM
    // conhecido o prato gira uma volta por compasso (4 batidas), o que da
    // rotacao continua e visivel como num vinil.
    void setPlayhead (double relative, double audibleSeconds);

    // Numero de voltas acumuladas e angulo da marca rotativa (0 = topo).
    double getPlatterRevolutions() const { return platterRevolutions; }
    double getPlatterAngle() const;

    // Arco INTERNO: avanca devagar com a posicao da faixa no tempo total
    // (uma volta completa da faixa = uma volta do arco). Independe do BPM.
    double getTrackProgressRevolutions() const { return positionRelative; }
    double getTrackProgressAngle() const;

    // Variacao de BPM, em percent (-100 .. +100). O valor real do BPM
    // resultante e BPM * (1 + percent/100).
    void setPitchPercent (double percent);

    // A5: o BPM efectivo passa a vir do PLAYER (fonte de verdade única), não
    // do cálculo a partir do valor do slider. Um comando externo (o sync) pode
    // comandar uma razão fora da faixa do slider: sem isto, o jog mostraria um
    // BPM que não é o real.
    void setEffectiveBpm (double bpm);
    double getPitchPercent() const { return pitchPercent; }

    // BPM resultante, ja com a variacao aplicada.
    double getEffectiveBpm() const;

    // Modo atual do disco.
    enum class Mode { touch, pitch };
    Mode getMode() const { return mode; }
    void setMode (Mode newMode);

    // Chamado no arrasto circular: `deltaRadians` e o deslocamento angular
    // acumulado (ja com wrap em ±pi). Girar para a direita AVANCA o audio.
    std::function<void (float deltaRadians)> onScratch;

    // Disparado quando o usuario altera o pitch arrastando o disco no modo
    // PITCH. O deck usa-o para sincronizar slider, velocidade e BPM exibido.
    std::function<void (float percent)> onPitchChanged;

    // Chamado quando o modo muda por clique no disco.
    std::function<void (Mode)> onModeChanged;

private:
    // Angulo do ponteiro em torno do centro, em radianos, 0 = topo.
    float getAngleAt (juce::Point<float> position) const;

    // Camadas do jog, de fora para dentro: anel branco com corte preto,
    // banda preta com corte vermelho (CUE), arco azul parado que preenche
    // com a posicao da faixa, fundo preto.
    void drawJogRings (juce::Graphics& g, const juce::Point<float>& centre,
                       float outerRadius, float innerRadius,
                       double platterAngle, double progressAngle);
    void updatePlatterRevolutions();

    static constexpr double beatsPerRevolution = 4.0;

    bool mirrored;
    bool dragging = false;

    float lastAngle = 0.0f;
    float pitchPercent = 0.0;

    // A5: BPM efectivo publicado pelo player (0.0 = nao ha override).
    double effectiveBpmOverride = 0.0;
    double bpm = 0.0;
    double positionRelative = 0.0;
    double audibleSeconds = -1.0;
    double platterRevolutions = 0.0;

    Mode mode = Mode::touch;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (JogWheelComponent)
};

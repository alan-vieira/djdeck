#include "CamelotKeyComponent.h"
#include "LayoutConfig.hpp"
#include "MusicalKey.h"

// Tabela e parsing: Task 11 removeu a roda local de 6 numeros e delega em
// MusicalKey.cpp (roda Harmonia canonica de 12 numeros), a MESMA usada pelo
// KeyAnalyzer. Duas tabelas divergentes faziam 24/24 keys virarem "--".

//==============================================================================
CamelotKeyComponent::CamelotKeyComponent()
{
    setInterceptsMouseClicks (false, false);
}

CamelotKeyComponent::~CamelotKeyComponent() = default;

//==============================================================================
void CamelotKeyComponent::setCamelotNumber (int number, char letter)
{
    if (number < 1 || number > 12)
    {
        camelotNumber = 0;
        camelotLetter = ' ';
        repaint();
        return;
    }

    camelotNumber = number;
    camelotLetter = (letter == 'B' || letter == 'b') ? 'B' : 'A';
    repaint();
}

//==============================================================================
// Caminho DIRETO: o resultado da analise ja traz o codigo Camelot detectado
// (AnalysisResult::keyCamelot -> Song::keyCamelot). Usa-lo evita depender da
// conversao classica -> Camelot quando o codigo detectado esta disponivel.
void CamelotKeyComponent::setCamelotCode (const juce::String& code)
{
    const auto canonical = canonicalCamelotCode (code);
    if (canonical.isEmpty())
    {
        setCamelotNumber (0, ' ');
        return;
    }

    // `getLastCharacter()` devolve juce_wchar: a conversao para char e
    // explicita (warning C4244).
    setCamelotNumber (canonical.substring (0, canonical.length() - 1).getIntValue(),
                      static_cast<char> (canonical.getLastCharacter()));
}

//==============================================================================
void CamelotKeyComponent::setMusicalKey (const juce::String& key)
{
    int number = 0;
    char letter = ' ';

    if (key.isEmpty() || ! musicalKeyToCamelot (key, number, letter))
    {
        camelotNumber = 0;
        camelotLetter = ' ';
        repaint();
        return;
    }

    setCamelotNumber (number, letter);
}

//==============================================================================
juce::String CamelotKeyComponent::getCamelotCode() const
{
    if (camelotNumber < 1 || camelotNumber > 12)
        return {};

    return juce::String (camelotNumber) + juce::String::charToString (camelotLetter);
}

//==============================================================================
juce::String CamelotKeyComponent::getMusicalKey() const
{
    return camelotToMusicalKey (camelotNumber, camelotLetter);
}

//==============================================================================
bool CamelotKeyComponent::musicalKeyToCamelot (const juce::String& key, int& numberOut, char& letterOut)
{
    // '::' e obrigatorio: sem ele este metodo chamaria a si proprio.
    return ::musicalKeyToCamelot (key, numberOut, letterOut);
}

//==============================================================================
void CamelotKeyComponent::paint (juce::Graphics& g)
{
    auto area = getLocalBounds().toFloat();

    const auto code = getCamelotCode();

    if (code.isEmpty())
    {
        // Tom desconhecido: badge vazio, sem destaque.
        g.setColour (djdeck::layout::colours::Panelraised);
        g.fillRoundedRectangle (area, 2.0f);

        g.setColour (djdeck::layout::colours::Disabled);
        g.setFont (juce::Font (juce::FontOptions (11.0f)));
        g.drawText ("--", area, juce::Justification::centred, true);
        return;
    }

    // Badge do tom: fundo vermelho, codigo Camelot em cima e notacao
    // classica embaixo.
    g.setColour (djdeck::layout::colours::Cue);
    g.fillRoundedRectangle (area, 2.0f);

    g.setColour (djdeck::layout::colours::Primary);
    g.setFont (juce::Font (juce::FontOptions (13.0f)));
    g.drawText (code, area.removeFromTop (area.getHeight() * 0.6f), juce::Justification::centred, true);

    g.setFont (juce::Font (juce::FontOptions (9.0f)));
    g.drawText (getMusicalKey(), area, juce::Justification::centred, true);
}

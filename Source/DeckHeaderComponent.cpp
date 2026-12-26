#include "DeckHeaderComponent.h"
#include "DeckHeaderLayout.h"
#include "LayoutConfig.hpp"
#include "MockColors.h"
#include <cmath>

//==============================================================================
DeckHeaderComponent::DeckHeaderComponent (int deckIdToUse, bool isDeck2ToUse)
    : deckId (deckIdToUse),
      isDeck2 (isDeck2ToUse)
{
    syncButton.setClickingTogglesState (true);
    syncButton.setTooltip ("Sincroniza este deck com o deck master");
    syncButton.addListener (this);
    addAndMakeVisible (syncButton);

    masterButton.setClickingTogglesState (true);
    masterButton.setTooltip ("Define este deck como master");
    masterButton.setColour (juce::TextButton::buttonOnColourId, djdeck::layout::colours::Loop);
    masterButton.addListener (this);
    addAndMakeVisible (masterButton);
}

void DeckHeaderComponent::setDeckPosition (int x, int y)
{
    deckAbsPosition = juce::Point<int> (x, y);
}

DeckHeaderComponent::~DeckHeaderComponent() = default;

//==============================================================================
void DeckHeaderComponent::setTrackTitle (const juce::String& title)
{
    trackTitle = title.isNotEmpty() ? title : juce::String ("Sem faixa");
    repaint();
}

void DeckHeaderComponent::setTrackArtist (const juce::String& artist)
{
    trackArtist = artist;
    repaint();
}

void DeckHeaderComponent::setBpm (double newBpm)
{
    bpm = newBpm;
    repaint();
}

void DeckHeaderComponent::setKey (const juce::String& key)
{
    camelotKey.setMusicalKey (key);
    // A coluna Tom do header usa SEMPRE notacao Camelot. Se a conversao
    // falhar, mantemos o texto original para nao perder informacao.
    const auto code = camelotKey.getCamelotCode();
    trackKey = code.isNotEmpty() ? code : key;
    repaint();
}

void DeckHeaderComponent::setCamelotCode (const juce::String& code)
{
    if (code.isEmpty())
        return;

    camelotKey.setCamelotCode (code);
    const auto canonical = camelotKey.getCamelotCode();
    trackKey = canonical.isNotEmpty() ? canonical : code;
    repaint();
}

void DeckHeaderComponent::setRawKey (const juce::String& key)
{
    // `raw` e a chave classica lida do TagLib; o display do deck e Camelot.
    int number = 0;
    char letter = ' ';
    trackKey = CamelotKeyComponent::musicalKeyToCamelot (key, number, letter)
             ? juce::String (number) + juce::String::charToString (letter)
             : key;
    repaint();
}

void DeckHeaderComponent::setTimes (double elapsed, double remaining, double duration)
{
    elapsedSeconds = elapsed;
    remainingSeconds = remaining;
    durationSeconds = duration;
    repaint();
}

//==============================================================================
void DeckHeaderComponent::buttonClicked (juce::Button* button)
{
    if (button == &syncButton)
    {
        if (onSyncToggled != nullptr)
            onSyncToggled (syncButton.getToggleState());
    }
    else if (button == &masterButton)
    {
        if (onMasterToggled != nullptr)
            onMasterToggled (masterButton.getToggleState());
    }
}

//==============================================================================
void DeckHeaderComponent::drawDeckBadge (juce::Graphics& g, const juce::Rectangle<int>& area)
{
    g.setColour (djdeck::layout::colours::Primary);
    g.setFont (juce::Font (juce::FontOptions ("Inter", 14.0f, juce::Font::bold)));
    g.drawText (juce::String (deckId), area, juce::Justification::centredLeft, true);
}

//==============================================================================
void DeckHeaderComponent::drawArtworkPlaceholder (juce::Graphics& g,
                                                   const juce::Rectangle<int>& area)
{
    if (area.isEmpty())
        return;

    const auto bounds = area.toFloat();
    g.setColour (djdeck::layout::colours::Artwork);
    g.fillRoundedRectangle (bounds, 2.0f);

    g.setColour (juce::Colour (0xff042433));
    g.drawRoundedRectangle (bounds, 2.0f, 2.0f);

    // Disco no centro: contorno de um vinil com furo central.
    const auto centre = bounds.getCentre();
    constexpr float radius = 11.0f;
    g.setColour (juce::Colour (0xff042433));
    g.drawEllipse (centre.x - radius, centre.y - radius,
                   radius * 2.0f, radius * 2.0f, 2.0f);
    g.fillEllipse (centre.x - 1.5f, centre.y - 1.5f, 3.0f, 3.0f);
}

//==============================================================================
void DeckHeaderComponent::paint (juce::Graphics& g)
{
    auto area = getLocalBounds();

    // ---- Mock 07 v0.4 (sandbox DisplayComponent): fundo do display + ----
    // separador em baixo; linha [identity 53 | content flex | buttons 96].
    g.setColour (mock::displayBackground);
    g.fillRect (area);
    g.setColour (mock::separator);
    g.fillRect (0, area.getHeight() - 1, area.getWidth(), 1);

    const auto buttonsCol = juce::Rectangle<int> (area.getWidth() - 96, 0, 96,
                                                  area.getHeight());
    const auto content = juce::Rectangle<int> (53, 0,
                                               area.getWidth() - 53 - 96,
                                               area.getHeight());
    juce::ignoreUnused (buttonsCol);

    // ---- identity: nº do deck (larg 15, topo) + capa 31x31 + ponto ----
    // Tamanhos da spec (decisao do utilizador 2026-12-26): numero e titulo
    // 16 bold; artista 13; BPM 16 mono bold; tempos 11 mono. Familias dos
    // tokens: Segoe UI (texto) + Consolas (numeros).
    namespace ty = djdeck::layout::typography;
    const auto numberFont = juce::Font (juce::FontOptions (ty::fontFamily,
                                                           static_cast<float> (ty::deckNumberSizePx),
                                                           ty::deckNumberWeight));
    g.setColour (mock::textWhite);
    g.setFont (numberFont);
    g.drawFittedText (juce::String (isDeck2 ? 2 : 1),
                      juce::Rectangle<int> (0, 2, 15, 18),
                      juce::Justification::centred, 1);

    const auto coverY = (area.getHeight() - 31) / 2;
    g.setColour (mock::coverTeal);
    g.fillRoundedRectangle (15.0f, static_cast<float> (coverY), 31.0f, 31.0f, 2.0f);
    g.setColour (mock::coverDot);
    g.fillEllipse (25.0f, static_cast<float> (coverY) + 10.0f, 11.0f, 11.0f);

    // ---- content: titulo (16 bold) + line2 com respiros 1:1:0.7 ----
    constexpr int kTitleH = 20, kLine2H = 18;
    const auto blockY = (area.getHeight() - (kTitleH + kLine2H)) / 2;
    const auto titleFont = juce::Font (juce::FontOptions (ty::fontFamily,
                                                          static_cast<float> (ty::titleSizePx),
                                                          ty::titleWeight));
    g.setColour (mock::textWhite);
    g.setFont (titleFont);
    g.drawFittedText (trackTitle,
                      juce::Rectangle<int> (content.getX(), blockY,
                                            content.getWidth(), kTitleH),
                      juce::Justification::left, 1);

    const auto formatTime = [] (double seconds)
    {
        const auto sign = seconds < 0.0 ? juce::String ("-") : juce::String();
        const auto abs = std::abs (seconds);

        const auto totalTenths = juce::roundToInt (abs * 10.0);
        const auto minutes = totalTenths / 600;
        const auto remainingTenths = totalTenths % 600;
        const auto secs = remainingTenths / 10;
        const auto tenths = remainingTenths % 10;

        return sign + juce::String (minutes).paddedLeft ('0', 2) + ":"
                     + juce::String (secs).paddedLeft ('0', 2) + "."
                     + juce::String (tenths);
    };

    const auto artistFont = juce::Font (juce::FontOptions (ty::fontFamily,
                                                           static_cast<float> (ty::artistSizePx),
                                                           ty::artistWeight));
    const auto bpmFont = juce::Font (juce::FontOptions (ty::monoFontFamily,
                                                        static_cast<float> (ty::bpmSizePx),
                                                        ty::bpmWeight));
    const auto keyFont = artistFont;   // key como o artista ate haver badge
    const auto timeFont = juce::Font (juce::FontOptions (ty::monoFontFamily,
                                                         static_cast<float> (ty::timeSizePx),
                                                         ty::timeWeight));
    const auto bpmText = bpm > 0.0 ? juce::String (bpm, 2) : juce::String ("--.--");
    const auto keyText = trackKey.isEmpty() ? "--" : getKeyDisplayText ();
    const auto remText = formatTime (-remainingSeconds);
    const auto elText = formatTime (elapsedSeconds);

    constexpr float kGap = 10.0f;   // gap interno dos grupos (mock 07)
    const float wArtist = juce::GlyphArrangement::getStringWidth (artistFont, trackArtist);
    const float wBpm = juce::GlyphArrangement::getStringWidth (bpmFont, bpmText);
    const float wKey = juce::GlyphArrangement::getStringWidth (keyFont, keyText);
    const float wRem = juce::GlyphArrangement::getStringWidth (timeFont, remText);
    const float wEl = juce::GlyphArrangement::getStringWidth (timeFont, elText);

    const float fixed = wArtist + kGap + wBpm + wKey + kGap + wRem + wEl;
    const float freeSpace = juce::jmax (0.0f, static_cast<float> (content.getWidth()) - fixed);
    const float sp1 = freeSpace / 2.7f;   // respiros 1 : 1 : 0.7

    float x = static_cast<float> (content.getX());
    const auto line2Y = blockY + kTitleH;
    const auto line2H = kLine2H;

    g.setFont (artistFont);
    g.setColour (mock::textGray);
    g.drawFittedText (trackArtist,
                      { static_cast<int> (x), line2Y, static_cast<int> (wArtist) + 2, line2H },
                      juce::Justification::left, 1);
    x += wArtist + sp1;

    g.setFont (bpmFont);
    g.drawFittedText (bpmText,
                      { static_cast<int> (x), line2Y, static_cast<int> (wBpm) + 2, line2H },
                      juce::Justification::left, 1);
    x += wBpm + kGap;
    g.setFont (keyFont);
    g.drawFittedText (keyText,
                      { static_cast<int> (x), line2Y, static_cast<int> (wKey) + 2, line2H },
                      juce::Justification::left, 1);
    x += wKey + sp1;

    // Regressiva em Cue quando restam <= 10s (funcionalidade do djdeck
    // preservada dentro da paleta do mock). Sem faixa carregada (duration
    // 0) a regressiva e cinzento, nao vermelho.
    g.setFont (timeFont);
    g.setColour (durationSeconds > 0.0 && remainingSeconds <= 10.0
                     ? mock::jogRed : mock::textGray);
    g.drawFittedText (remText,
                      { static_cast<int> (x), line2Y, static_cast<int> (wRem) + 2, line2H },
                      juce::Justification::left, 1);
    x += wRem + kGap;
    g.setColour (mock::textWhite);   // decorrido a branco (mock 07)
    g.drawFittedText (elText,
                      { static_cast<int> (x), line2Y, static_cast<int> (wEl) + 2, line2H },
                      juce::Justification::left, 1);

    // ---- buttons: TextButtons reais estilizados pelo mock ----
    mock::styleMockButton (syncButton);
    mock::styleMockButton (masterButton);
}

//==============================================================================
void DeckHeaderComponent::resized()
{
    // ---- Mock 07 v0.4: linha [identity 53 fixo | content flex | buttons 96 ----
    // fixo]. Os botoes sao TextButtons reais em duas rows (gap 2): BEAT SYNC
    // largo em cima; GRID + MASTER meia-largura em baixo. O GRID e dono do
    // DeckComponent e e' posicionado la (coluna de botoes, row de baixo).
    const auto bounds = getLocalBounds();

    const auto btnArea = juce::Rectangle<int> (bounds.getWidth() - 96 + 6, 2,
                                               96 - 10, bounds.getHeight() - 4);
    const auto rowH = (btnArea.getHeight() - 2) / 2;
    const auto halfW = (btnArea.getWidth() - 2) / 2;

    syncButton.setBounds (btnArea.getX(), btnArea.getY(),
                          btnArea.getWidth(), rowH);
    masterButton.setBounds (btnArea.getX() + halfW + 2, btnArea.getY() + rowH + 2,
                            halfW, rowH);

    // Areas legadas do content (mantem o bloco de 2 linhas para os testes
    // que leem titulo/line2); a pintura nova calcula os grupos em paint().
    const auto contentW = bounds.getWidth() - 53 - 96;
    const auto blockY = (bounds.getHeight() - 38) / 2;
    titleArea = juce::Rectangle<int> (53, blockY, contentW, 20);
    artistArea = juce::Rectangle<int> (53, blockY + 20, contentW, 18);
    bpmArea = artistArea;
    tomArea = artistArea;
    timerArea = artistArea;
    deckNumberArea = juce::Rectangle<int> (0, 2, 15, 18);
    artworkArea = juce::Rectangle<int> (15, (bounds.getHeight() - 31) / 2, 31, 31);
}
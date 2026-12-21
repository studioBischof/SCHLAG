#include "SettingsPage.h"

using namespace juce;
using namespace klangtheme;
using namespace polyui;
using namespace schlagui;

CreditsText::CreditsText()
{
    lines = {
        "SCHLAG v0.1.0",
        "https://github.com/studioBischof/SCHLAG",
        "",
        "THANKS TO THE OPEN SOURCE FROM",
        "Erica Synths - LXR-02 firmware (GPL-3.0)",
        "ELABS RLX / EntropiaLabs - original LXR-02 port"
    };
}

void CreditsText::paint(Graphics& g)
{
    int y = 0;
    for (int i = 0; i < lines.size(); ++i)
    {
        const auto& line = lines[i];
        const bool heading = line.isNotEmpty() && line == line.toUpperCase();
        const bool first = i == 0;
        g.setFont(Font(klangfont::options(first ? 11.5f : 10.5f,
                                          (first || heading) ? Font::bold
                                                             : Font::plain)));
        g.setColour(first ? color::text::primaryWhite
                          : (heading ? color::text::labelGray
                                     : color::text::mutedGray));
        g.drawText(line, 0, y, getWidth(), 16,
                   Justification::centredLeft, false);
        y += line.isEmpty() ? 8 : 17;
    }
}

SettingsPage::SettingsPage(std::function<void(int)> onThemeSelected,
                           int initialTheme,
                           std::function<void()> onRescanFolder)
    : onTheme(std::move(onThemeSelected)),
      onRescan(std::move(onRescanFolder))
{
    // General card: theme toggle and user folder actions.
    auto* general = addCard("GENERAL", 0, 48, 344, 186);

    setupSectionLabel(themeLabel, "THEME");
    general->addAndMakeVisible(themeLabel);
    themeLabel.setBounds(12, 44, 240, 16);

    // Display order like KLANG: Dark, Mid-Dark, Cream (slots 0, 2, 1).
    setupSegment(darkButton, "DARK", 0);
    setupSegment(midDarkButton, "MID-DARK", 1);
    setupSegment(creamButton, "CREAM", 2);
    general->addAndMakeVisible(darkButton);
    general->addAndMakeVisible(midDarkButton);
    general->addAndMakeVisible(creamButton);
    darkButton.setBounds(12, 64, 104, 28);
    midDarkButton.setBounds(116, 64, 104, 28);
    creamButton.setBounds(220, 64, 104, 28);
    darkButton.onClick = [this] { if (onTheme) onTheme(0); };
    midDarkButton.onClick = [this] { if (onTheme) onTheme(2); };
    creamButton.onClick = [this] { if (onTheme) onTheme(1); };

    setupSectionLabel(folderLabel, "USER FOLDER");
    general->addAndMakeVisible(folderLabel);
    folderLabel.setBounds(12, 116, 240, 16);

    const auto folder = File::getSpecialLocation(
        File::userDocumentsDirectory).getChildFile("SCHLAG");

    setupSmall(openFolderButton, "OPEN FOLDER");
    setupSmall(rescanButton, "RESCAN FOLDER");
    general->addAndMakeVisible(rescanButton);
    general->addAndMakeVisible(openFolderButton);
    rescanButton.setBounds(12, 140, 154, 28);
    openFolderButton.setBounds(178, 140, 154, 28);
    openFolderButton.onClick = [this, folder]
    {
        openFolderButton.flashFor(120);
        folder.createDirectory();
        folder.revealToUser();
    };
    rescanButton.onClick = [this]
    {
        rescanButton.flashFor(120);
        if (onRescan)
            onRescan();
    };

    // Output routing card (placeholder for later per-voice routing).
    auto* routing = addCard("OUTPUT ROUTING", 360, 48, 344, 186);
    setupSectionLabel(routingLabel, "ROUTING MODE");
    routing->addAndMakeVisible(routingLabel);
    routingLabel.setBounds(12, 44, 240, 16);

    setupSegment(stereoButton, "STEREO OUT", 0);
    setupSegment(multiButton, "MULTI OUT", 1);
    routing->addAndMakeVisible(stereoButton);
    routing->addAndMakeVisible(multiButton);
    stereoButton.setBounds(12, 64, 120, 28);
    multiButton.setBounds(132, 64, 120, 28);
    stereoButton.onClick = [this] { setRoutingMode(0); };
    multiButton.onClick = [this] { setRoutingMode(1); };

    auto setupNote = [&](Label& label, const String& text)
    {
        label.setText(text, dontSendNotification);
        label.setFont(Font(klangfont::options(9.5f)));
        label.setColour(Label::textColourId, color::text::mutedGray);
        label.setJustificationType(Justification::centredLeft);
        label.setInterceptsMouseClicks(false, false);
        routing->addAndMakeVisible(label);
        label.setBounds(12, 104, 320, 16);
    };
    setupNote(routingNote,
              "Per-voice routing is planned in each voice's MIX section.");

    // Credits card.
    auto* creditsCard = addCard("CREDITS", 0, 250, 704, 154);
    creditsCard->addAndMakeVisible(credits);
    credits.setBounds(12, 38, 680, 104);

    setThemeIndex(initialTheme);
    setRoutingMode(0);
}

void SettingsPage::setRoutingMode(int index)
{
    routingMode = index;
    stereoButton.setToggleState(index == 0, dontSendNotification);
    multiButton.setToggleState(index == 1, dontSendNotification);
    stereoButton.repaint();
    multiButton.repaint();
}

void SettingsPage::setThemeIndex(int index)
{
    index = polytheme::clampTheme(index);
    darkButton.setToggleState(index == polytheme::themeDark, dontSendNotification);
    midDarkButton.setToggleState(index == polytheme::themeMidDark, dontSendNotification);
    creamButton.setToggleState(index == polytheme::themePaper, dontSendNotification);
    darkButton.repaint();
    midDarkButton.repaint();
    creamButton.repaint();
}

void SettingsPage::paint(Graphics& g)
{
    g.fillAll(color::bg::saturnBlack);
    g.setFont(klangSectionTitleFont());
    g.setColour(color::text::primaryWhite);
    g.drawText("SETTINGS", 0, designtokens::titleInsetY, 220,
               designtokens::titleTextHeight,
               Justification::centredLeft, false);
}

MacroSixSectionFrame* SettingsPage::addCard(const String& title, int x, int y,
                                            int w, int h)
{
    auto frame = std::make_unique<MacroSixSectionFrame>(title);
    frame->setInterceptsMouseClicks(false, true);
    addAndMakeVisible(*frame);
    frame->setBounds(x, y, w, h);
    auto* raw = frame.get();
    cards.push_back(std::move(frame));
    return raw;
}

void SettingsPage::setupSegment(MacroSixPushButton& b, const String& text,
                                int index)
{
    b.setButtonText(text);
    b.setV05MaxFontHeight(11.0f);
    b.setClickingTogglesState(false);
    b.setV05SegmentGroup(index, 3, false);
}

void SettingsPage::setupSmall(MacroSixPushButton& b, const String& text)
{
    b.setButtonText(text);
    b.setDrawsBox(true);
    b.setCalmText(false);
    b.setV05MaxFontHeight(10.0f);
}

void SettingsPage::setupSectionLabel(Label& label, const String& text)
{
    label.setText(text, dontSendNotification);
    label.setFont(Font(klangfont::options(10.0f, Font::bold)));
    label.setColour(Label::textColourId, color::text::primaryWhite);
    label.setJustificationType(Justification::centredLeft);
    label.setInterceptsMouseClicks(false, false);
}

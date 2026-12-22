#include "SettingsPage.h"

#include "model/GuiState.h"

using namespace juce;
using namespace klangtheme;
using namespace polyui;
using namespace schlagui;

CreditsText::CreditsText()
{
    lines = {
        "SCHLAG v0.2.0",
        "https://github.com/studioBischof/SCHLAG",
        "",
        "THANKS TO THE OPEN SOURCE FROM",
        "Erica Synths - LXR-02 firmware (GPL-3.0)",
        "ELABS RLX / EntropiaLabs - original LXR-02 port",
        "CLATTER - random kit archetype recipes (GPL-3.0)",
        "https://github.com/clickysteve/clatter"
    };
    licenseLines = {
        "LICENSE",
        "AGPL-3.0 - free and open source",
        "Engine: GPL-3.0-only (Erica Synths terms)",
        "JUCE: AGPL-3.0 or commercial",
        "KLANG UI kit: AGPL-3.0",
        "",
        "Full terms: LICENSE + NOTICE.md in the repository"
    };
}

void CreditsText::paint(Graphics& g)
{
    const auto paintColumn = [&g](const StringArray& text, int x, int width)
    {
        int y = 0;
        for (int i = 0; i < text.size(); ++i)
        {
            const auto& line = text[i];
            const bool heading = line.isNotEmpty() && line == line.toUpperCase();
            const bool first = i == 0;
            g.setFont(Font(klangfont::options(first ? 11.5f : 10.5f,
                                              (first || heading) ? Font::bold
                                                                 : Font::plain)));
            g.setColour(first ? color::text::primaryWhite
                              : (heading ? color::text::labelGray
                                         : color::text::mutedGray));
            g.drawText(line, x, y, width, 16,
                       Justification::centredLeft, false);
            y += line.isEmpty() ? 8 : 17;
        }
    };

    paintColumn(lines, 0, 332);
    paintColumn(licenseLines, 348, 332);
}

SettingsPage::SettingsPage(AudioProcessorValueTreeState& state,
                           std::function<void(int)> onThemeSelected,
                           int initialTheme,
                           std::function<void()> onRescanFolder)
    : apvts(state),
      onTheme(std::move(onThemeSelected)),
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
    darkButton.setBounds(12, 64, 76, 28);
    midDarkButton.setBounds(88, 64, 76, 28);
    creamButton.setBounds(164, 64, 76, 28);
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

    // Output routing card: each voice goes to Stereo or its own output
    // channel Ch3..Ch8 (voice 1 = Ch3 ... voice 6 = Ch8).
    auto* routing = addCard("OUTPUT ROUTING", 360, 48, 344, 186);
    for (int voice = 0; voice < 6; ++voice)
    {
        const String id = "voiceOut" + String(voice + 1);
        const String channelName = "Ch" + String(voice + 3);
        const int y = 36 + voice * 23;

        auto label = std::make_unique<Label>();
        label->setText("Voice " + String(voice + 1), dontSendNotification);
        label->setFont(Font(klangfont::options(9.5f)));
        label->setColour(Label::textColourId, color::text::primaryWhite);
        label->setJustificationType(Justification::centredLeft);
        label->setInterceptsMouseClicks(false, false);
        routing->addAndMakeVisible(*label);
        label->setBounds(12, y, 70, 22);
        voiceRowLabels[(size_t) voice] = std::move(label);

        auto stereo = std::make_unique<MacroSixPushButton>("Stereo");
        auto alt = std::make_unique<MacroSixPushButton>(channelName);
        setupSegment(*stereo, "Stereo", 0, 2, 9.0f);
        setupSegment(*alt, channelName, 1, 2, 9.0f);
        routing->addAndMakeVisible(*stereo);
        routing->addAndMakeVisible(*alt);
        stereo->setBounds(88, y, 70, 22);
        alt->setBounds(158, y, 70, 22);

        auto* stereoPtr = stereo.get();
        auto* altPtr = alt.get();
        if (auto* param = apvts.getParameter(id))
        {
            voiceOutAttachments[(size_t) voice] = std::make_unique<ParameterAttachment>(
                *param,
                [stereoPtr, altPtr](float v)
                {
                    const bool own = v > 0.5f;
                    stereoPtr->setToggleState(! own, dontSendNotification);
                    altPtr->setToggleState(own, dontSendNotification);
                    stereoPtr->repaint();
                    altPtr->repaint();
                },
                nullptr);
            voiceOutAttachments[(size_t) voice]->sendInitialUpdate();
            stereoPtr->onClick = [param, id]
            {
                param->setValueNotifyingHost(param->convertTo0to1(0.0f));
                schlag::writeGuiStateProperty(id, 0);
            };
            altPtr->onClick = [param, id]
            {
                param->setValueNotifyingHost(param->convertTo0to1(1.0f));
                schlag::writeGuiStateProperty(id, 1);
            };
        }
        voiceStereoButtons[(size_t) voice] = std::move(stereo);
        voiceAltButtons[(size_t) voice] = std::move(alt);
    }

    // MIDI input card: channel 1 pad start note and pad key layout.
    auto* midiCard = addCard("MIDI INPUT", 0, 250, 704, 138);

    setupSectionLabel(midiStartLabel, "START NOTE");
    midiCard->addAndMakeVisible(midiStartLabel);
    midiStartLabel.setBounds(12, 42, 240, 16);

    std::array<MacroSixPushButton*, 4> startButtons {
        &startC1Button, &startC2Button, &startC3Button, &startC4Button
    };
    for (int i = 0; i < 4; ++i)
    {
        setupSegment(*startButtons[(size_t) i], startButtons[(size_t) i]->getButtonText(),
                     i, 4);
        midiCard->addAndMakeVisible(*startButtons[(size_t) i]);
        startButtons[(size_t) i]->setBounds(12 + i * 46, 66, 46, 28);
    }

    setupSectionLabel(midiLayoutLabel, "PAD KEY LAYOUT");
    midiCard->addAndMakeVisible(midiLayoutLabel);
    midiLayoutLabel.setBounds(360, 42, 300, 16);

    setupSegment(whiteBlackButton, "White + Black", 0, 2, 10.0f);
    setupSegment(whiteOnlyButton, "White only", 1, 2, 10.0f);
    midiCard->addAndMakeVisible(whiteBlackButton);
    midiCard->addAndMakeVisible(whiteOnlyButton);
    // One contiguous two-cell segment toggle (no gap between the halves).
    whiteBlackButton.setBounds(360, 66, 112, 28);
    whiteOnlyButton.setBounds(472, 66, 112, 28);

    midiNote.setText("Channel 1 pads: DR1 DR2 DR3 SNR CYM HH CL HH OP   "
                     "White only: C D E F G A B",
                     dontSendNotification);
    midiNote.setFont(Font(klangfont::options(9.5f)));
    midiNote.setColour(Label::textColourId, color::text::mutedGray);
    midiNote.setJustificationType(Justification::centredLeft);
    midiNote.setInterceptsMouseClicks(false, false);
    midiCard->addAndMakeVisible(midiNote);
    midiNote.setBounds(12, 100, 680, 16);

    if (auto* param = apvts.getParameter("midiStartNote"))
    {
        startNoteAttachment = std::make_unique<ParameterAttachment>(
            *param,
            [startButtons] (float v)
            {
                const int index = jlimit(0, 3, roundToInt(v));
                for (int i = 0; i < 4; ++i)
                {
                    startButtons[(size_t) i]->setToggleState(i == index, dontSendNotification);
                    startButtons[(size_t) i]->repaint();
                }
            },
            nullptr);
        startNoteAttachment->sendInitialUpdate();
        for (int i = 0; i < 4; ++i)
            startButtons[(size_t) i]->onClick = [param, i]
            {
                param->setValueNotifyingHost(param->convertTo0to1((float) i));
                schlag::writeGuiStateProperty("midiStartNote", i);
            };
    }

    if (auto* param = apvts.getParameter("midiPadKeyLayout"))
    {
        padLayoutAttachment = std::make_unique<ParameterAttachment>(
            *param,
            [this] (float v)
            {
                const bool whiteOnly = v > 0.5f;
                whiteBlackButton.setToggleState(! whiteOnly, dontSendNotification);
                whiteOnlyButton.setToggleState(whiteOnly, dontSendNotification);
                whiteBlackButton.repaint();
                whiteOnlyButton.repaint();
            },
            nullptr);
        padLayoutAttachment->sendInitialUpdate();
        whiteBlackButton.onClick = [param]
        {
            param->setValueNotifyingHost(param->convertTo0to1(0.0f));
            schlag::writeGuiStateProperty("midiPadKeyLayout", 0);
        };
        whiteOnlyButton.onClick = [param]
        {
            param->setValueNotifyingHost(param->convertTo0to1(1.0f));
            schlag::writeGuiStateProperty("midiPadKeyLayout", 1);
        };
    }

    // Credits card, below MIDI INPUT (fits inside the page's kBodyHeight).
    auto* creditsCard = addCard("CREDITS", 0, 404, 704, 172);
    creditsCard->addAndMakeVisible(credits);
    credits.setBounds(12, 36, 680, 132);

    setThemeIndex(initialTheme);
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
                                int index, int count, float maxFont)
{
    b.setButtonText(text);
    b.setV05MaxFontHeight(maxFont);
    b.setClickingTogglesState(false);
    b.setV05SegmentGroup(index, count, false);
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

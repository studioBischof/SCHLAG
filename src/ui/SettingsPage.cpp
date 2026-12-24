#include "SettingsPage.h"

#include "model/GuiState.h"

using namespace juce;
using namespace klangtheme;
using namespace polyui;
using namespace schlagui;

namespace
{
// Single "ON" latch for the MIDI Output switch. The explicit ON label keeps
// the control compact in the single-column MIDI card; the active look shows
// the current state. Clicks remember the value in gui-state.json.
class SettingOnButton : public polyui::MacroSixPushButton
{
public:
    SettingOnButton (juce::AudioProcessorValueTreeState& state,
                     const juce::String& paramId)
        : polyui::MacroSixPushButton ("ON"),
          apvts (state), id (paramId)
    {
        setClickingTogglesState (false);
        setDrawsBox (true);
        setCalmText (false);
        setV05MaxFontHeight (10.0f);
        setTooltip ("Send sequencer notes as host MIDI output");

        if (auto* param = apvts.getParameter (id))
        {
            attachment = std::make_unique<juce::ParameterAttachment> (
                *param,
                [this] (float value)
                {
                    setToggleState (value > 0.5f, juce::dontSendNotification);
                    repaint();
                },
                nullptr);
            attachment->sendInitialUpdate();
        }

        onClick = [this]
        {
            if (auto* param = apvts.getParameter (id))
            {
                const int next = getToggleState() ? 0 : 1;
                param->setValueNotifyingHost (param->convertTo0to1 ((float) next));
                schlag::writeGuiStateProperty (id, next);
            }
        };
    }

private:
    juce::AudioProcessorValueTreeState& apvts;
    juce::String id;
    std::unique_ptr<juce::ParameterAttachment> attachment;
};
} // namespace

CreditsText::CreditsText()
{
    lines = {
        "SCHLAG v1.0",
        " ",
        "",
        "THANKS TO THE OPEN SOURCE FROM",
        "Erica Synths - LXR-02 firmware (GPL-3.0)",
        "Brendan Clarke - LXR Catalyst Edition firmware",
        "ELABS RLX / EntropiaLabs - original LXR-02 port",
        "CLATTER - random kit archetype recipes (GPL-3.0)",
        juce::String (juce::CharPointer_UTF8 (
            "Bj\xC3\xB6rn Fogelberg - TR-707/808/909 patches + samples"))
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

    // Clickable project link in the credits (replaces the plain URL line).
    githubLink.setText("https://github.com/studioBischof/SCHLAG", dontSendNotification);
    githubLink.setFont(Font(klangfont::options(10.5f, Font::plain)));
    githubLink.setColour(Label::textColourId, polytheme::accent);
    githubLink.setBorderSize(BorderSize<int>(0));
    githubLink.setJustificationType(Justification::centredLeft);
    githubLink.setTooltip("Open SCHLAG on GitHub");
    githubLink.onClick = []
    {
        URL("https://github.com/studioBischof/SCHLAG").launchInDefaultBrowser();
    };
    addAndMakeVisible(githubLink);
    githubLink.setBounds(0, 17, 332, 16);
}

void CreditsText::paint(Graphics& g)
{
    const auto paintColumn = [&g](const StringArray& text, int x, int width,
                                  int lineStep)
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
            y += line.isEmpty() ? 8 : lineStep;
        }
    };

    // The left column has one more line (Björn's credit); 15 px line steps
    // keep the heading clear of the clickable GitHub link while all six
    // credits still fit inside the card.
    paintColumn(lines, 0, 332, 15);
    paintColumn(licenseLines, 348, 332, 17);
}

SettingsPage::SettingsPage(AudioProcessorValueTreeState& state,
                           std::function<void(int)> onThemeSelected,
                           int initialTheme,
                           int initialAnimationMode,
                           std::function<void(int)> onAnimationModeSelected,
                           std::function<void()> onRescanFolder,
                           std::function<void()> onImportPresetIn,
                           std::function<void()> onImportFolderIn,
                           std::function<void()> onImportLxr01In,
                           std::function<void()> onScanSamplesIn)
    : apvts(state),
      onTheme(std::move(onThemeSelected)),
      onAnimation(std::move(onAnimationModeSelected)),
      onRescan(std::move(onRescanFolder)),
      onImportPreset(std::move(onImportPresetIn)),
      onImportFolder(std::move(onImportFolderIn)),
      onImportLxr01(std::move(onImportLxr01In)),
      onScanSamples(std::move(onScanSamplesIn))
{
    // GENERAL runs the full left column so the new ANIMATIONS switch and the
    // import blocks have breathing room. OUTPUT ROUTING and the single-column
    // MIDI card stack in the right column; CREDITS stays full width below.
    auto* general = addCard("GENERAL", 0, 0, 344, 476);

    setupSectionLabel(themeLabel, "THEME");
    general->addAndMakeVisible(themeLabel);
    themeLabel.setBounds(12, 38, 230, 14);

    // Display order like KLANG: Dark, Mid-Dark, Cream (slots 0, 2, 1).
    setupSegment(darkButton, "DARK", 0);
    setupSegment(midDarkButton, "MID-DARK", 1);
    setupSegment(creamButton, "CREAM", 2);
    general->addAndMakeVisible(darkButton);
    general->addAndMakeVisible(midDarkButton);
    general->addAndMakeVisible(creamButton);
    darkButton.setBounds(12, 56, 76, 28);
    midDarkButton.setBounds(88, 56, 76, 28);
    creamButton.setBounds(164, 56, 76, 28);
    darkButton.onClick = [this] { if (onTheme) onTheme(0); };
    midDarkButton.onClick = [this] { if (onTheme) onTheme(2); };
    creamButton.onClick = [this] { if (onTheme) onTheme(1); };

    // Live graph animations (AEG playhead + filter spectrum): Off hides them,
    // On always shows them, Icon reveals the per-graph hover toggle.
    setupSectionLabel(animationsLabel, "ANIMATIONS");
    general->addAndMakeVisible(animationsLabel);
    animationsLabel.setBounds(12, 112, 240, 14);

    setupSegment(animOffButton, "Off", 0, 3, 10.0f);
    setupSegment(animOnButton, "On", 1, 3, 10.0f);
    setupSegment(animIconButton, "Icon", 2, 3, 10.0f);
    general->addAndMakeVisible(animOffButton);
    general->addAndMakeVisible(animOnButton);
    general->addAndMakeVisible(animIconButton);
    animOffButton.setBounds(12, 130, 76, 28);
    animOnButton.setBounds(88, 130, 76, 28);
    animIconButton.setBounds(164, 130, 76, 28);
    animOffButton.setTooltip("Hide live graph animations completely");
    animOnButton.setTooltip(
        "Always show live graph animations (learning aid for beginners)");
    animIconButton.setTooltip(
        "Show a hover icon in each graph to toggle its animation");
    animOffButton.onClick = [this]
    {
        setAnimationMode(0);
        if (onAnimation) onAnimation(0);
    };
    animOnButton.onClick = [this]
    {
        setAnimationMode(1);
        if (onAnimation) onAnimation(1);
    };
    animIconButton.onClick = [this]
    {
        setAnimationMode(2);
        if (onAnimation) onAnimation(2);
    };

    setupSectionLabel(folderLabel, "USER FOLDER");
    general->addAndMakeVisible(folderLabel);
    folderLabel.setBounds(12, 188, 240, 14);

    const auto folder = File::getSpecialLocation(
        File::userDocumentsDirectory).getChildFile("SCHLAG");

    setupSmall(openFolderButton, "OPEN FOLDER");
    setupSmall(rescanButton, "RESCAN FOLDER");
    general->addAndMakeVisible(rescanButton);
    general->addAndMakeVisible(openFolderButton);
    rescanButton.setBounds(12, 206, 154, 28);
    openFolderButton.setBounds(178, 206, 154, 28);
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

    // Two separate import blocks keep preset import and WAV sample import
    // visually apart (no shared button row). The page uses the full body
    // height (no extra SETTINGS heading above the cards).
    setupSectionLabel(importPresetsLabel, "IMPORT PRESETS");
    general->addAndMakeVisible(importPresetsLabel);
    importPresetsLabel.setBounds(12, 264, 240, 14);

    setupSectionLabel(sampleImportLabel, "SAMPLE IMPORT");
    general->addAndMakeVisible(sampleImportLabel);
    sampleImportLabel.setBounds(12, 336, 240, 14);

    setupSmall(importPresetButton, "IMPORT PRESET");
    setupSmall(importFolderButton, "IMPORT FOLDER");
    setupSmall(importLxr01Button, "IMPORT LXR-01");
    general->addAndMakeVisible(importPresetButton);
    general->addAndMakeVisible(importFolderButton);
    general->addAndMakeVisible(importLxr01Button);
    importPresetButton.setBounds(12, 282, 102, 28);
    importFolderButton.setBounds(121, 282, 102, 28);
    importLxr01Button.setBounds(230, 282, 102, 28);
    importPresetButton.onClick = [this]
    {
        importPresetButton.flashFor(120);
        if (onImportPreset)
            onImportPreset();
    };
    importFolderButton.onClick = [this]
    {
        importFolderButton.flashFor(120);
        if (onImportFolder)
            onImportFolder();
    };
    importLxr01Button.onClick = [this]
    {
        importLxr01Button.flashFor(120);
        if (onImportLxr01)
            onImportLxr01();
    };

    // Samples live in Documents/SCHLAG/samples (created and scanned
    // automatically at plugin start). The button only rescans that folder.
    setupSmall(scanSamplesButton, "SCAN SAMPLE FOLDER");
    scanSamplesButton.setTooltip("Rescan Documents/SCHLAG/samples for WAV files.");
    general->addAndMakeVisible(scanSamplesButton);
    scanSamplesButton.setBounds(12, 354, 154, 28);
    scanSamplesButton.onClick = [this]
    {
        scanSamplesButton.flashFor(120);
        if (onScanSamples)
            onScanSamples();
    };
    importNote.setText("Import: .xml/.snd, folders, LXR-01 - WAVs: SCHLAG/samples",
                       dontSendNotification);
    importNote.setFont(Font(klangfont::options(9.0f)));
    importNote.setColour(Label::textColourId, color::text::mutedGray);
    importNote.setJustificationType(Justification::centredLeft);
    importNote.setInterceptsMouseClicks(false, false);
    general->addAndMakeVisible(importNote);
    importNote.setBounds(12, 394, 320, 14);

    // Output routing card: each voice goes to Stereo or its own output
    // channel Ch3..Ch8 (voice 1 = Ch3 ... voice 6 = Ch8).
    auto* routing = addCard("OUTPUT ROUTING", 360, 0, 344, 220);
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

    // MIDI card: single column in the right stack, directly under OUTPUT
    // ROUTING. MIDI OUTPUT sits in the top-right corner beside the start-note
    // selector (which is narrower to make room); the freed height makes the
    // card roomy without cramping the rows.
    auto* midiCard = addCard("MIDI", 360, 236, 344, 240);

    setupSectionLabel(midiStartLabel, "INPUT START NOTE");
    midiCard->addAndMakeVisible(midiStartLabel);
    midiStartLabel.setBounds(12, 36, 150, 14);

    std::array<MacroSixPushButton*, 4> startButtons {
        &startC1Button, &startC2Button, &startC3Button, &startC4Button
    };
    for (int i = 0; i < 4; ++i)
    {
        setupSegment(*startButtons[(size_t) i], startButtons[(size_t) i]->getButtonText(),
                     i, 4, 10.0f);
        startButtons[(size_t) i]->setV05MaxFontHeight(10.0f);
        midiCard->addAndMakeVisible(*startButtons[(size_t) i]);
        startButtons[(size_t) i]->setBounds(12 + i * 38, 56, 38, 28);
    }

    // MIDI output latch in the top-right corner next to the start-note toggle.
    setupSectionLabel(midiOutLabel, "MIDI OUTPUT");
    midiCard->addAndMakeVisible(midiOutLabel);
    midiOutLabel.setBounds(216, 36, 116, 14);

    midiOutToggle = std::make_unique<SettingOnButton>(apvts, "midiOut");
    midiCard->addAndMakeVisible(*midiOutToggle);
    midiOutToggle->setBounds(216, 56, 116, 28);

    midiNote.setText("Channel 1 pads: DR1 DR2 DR3 SNR CYM HH CL HH OP",
                     dontSendNotification);
    midiNote.setFont(Font(klangfont::options(9.0f)));
    midiNote.setColour(Label::textColourId, color::text::mutedGray);
    midiNote.setJustificationType(Justification::centredLeft);
    midiNote.setInterceptsMouseClicks(false, false);
    midiCard->addAndMakeVisible(midiNote);
    midiNote.setBounds(12, 96, 320, 14);

    setupSectionLabel(midiLayoutLabel, "INPUT PAD LAYOUT");
    midiCard->addAndMakeVisible(midiLayoutLabel);
    midiLayoutLabel.setBounds(12, 128, 300, 14);

    setupSegment(whiteBlackButton, "White + Black", 0, 2, 10.0f);
    setupSegment(whiteOnlyButton, "White only", 1, 2, 10.0f);
    midiCard->addAndMakeVisible(whiteBlackButton);
    midiCard->addAndMakeVisible(whiteOnlyButton);
    // One contiguous two-cell segment toggle (no gap between the halves).
    whiteBlackButton.setBounds(12, 148, 112, 28);
    whiteOnlyButton.setBounds(124, 148, 112, 28);

    // White-key note mapping belongs directly under the pad key layout toggle.
    midiLayoutNote.setText("White only: C D E F G A B", dontSendNotification);
    midiLayoutNote.setFont(Font(klangfont::options(9.0f)));
    midiLayoutNote.setColour(Label::textColourId, color::text::mutedGray);
    midiLayoutNote.setJustificationType(Justification::centredLeft);
    midiLayoutNote.setInterceptsMouseClicks(false, false);
    midiCard->addAndMakeVisible(midiLayoutNote);
    midiLayoutNote.setBounds(12, 188, 320, 14);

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

    // Credits card below MIDI, flush with the bottom of the page body.
    auto* creditsCard = addCard("CREDITS", 0, 492, 704, 172);
    creditsCard->addAndMakeVisible(credits);
    credits.setBounds(12, 36, 680, 132);

    setThemeIndex(initialTheme);
    setAnimationMode(initialAnimationMode);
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

void SettingsPage::setAnimationMode(int mode)
{
    mode = juce::jlimit(0, 2, mode);
    animOffButton.setToggleState(mode == 0, dontSendNotification);
    animOnButton.setToggleState(mode == 1, dontSendNotification);
    animIconButton.setToggleState(mode == 2, dontSendNotification);
    animOffButton.repaint();
    animOnButton.repaint();
    animIconButton.repaint();
}

void SettingsPage::paint(Graphics& g)
{
    g.fillAll(color::bg::saturnBlack);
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

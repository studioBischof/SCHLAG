#include "SettingsPage.h"

#include "SchlagTexts.h"
#include "model/GuiState.h"

#include <cmath>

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
        // On/off toggle: hover arrows flip the switch.
        getProperties().set ("arrowToggleSelf", true);
        schlag::tooltips::apply (*this, "midiOut");
        setTitle ("MIDI output");
        setDescription ("Send sequencer notes as host MIDI output");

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

void CreditsText::reloadCredits()
{
   #if defined (SCHLAG_VERSION_STRING)
    const juce::String versionLine =
        juce::String ("SCHLAG v") + SCHLAG_VERSION_STRING;
   #else
    const juce::String versionLine = "SCHLAG v1.1.4";
   #endif

    const auto data = schlag::credits::load();

    lines = { versionLine, " ", "", data.heading };
    for (const auto& line : data.credits)
        lines.add (line);

    licenseLines = { data.licenseHeading };
    for (const auto& line : data.license)
        licenseLines.add (line);

    resized();
    repaint();
}

CreditsText::CreditsText()
{
    // Clickable project link in the credits (replaces the plain URL line).
    githubLink.setText("https://studiobischof.github.io/SCHLAG/", dontSendNotification);
    githubLink.setFont(Font(klangfont::options(10.5f, Font::plain)));
    githubLink.setColour(Label::textColourId, polytheme::accent);
    githubLink.setBorderSize(BorderSize<int>(0));
    githubLink.setJustificationType(Justification::centredLeft);
    schlag::tooltips::apply(githubLink, "githubLink");
    githubLink.onClick = []
    {
        URL("https://studiobischof.github.io/SCHLAG/").launchInDefaultBrowser();
    };
    addAndMakeVisible(githubLink);
    githubLink.setBounds(0, 17, 332, 16);

    // GitHub update notice shown next to the version line when a newer
    // release is available. Plain status text, not a link (the landing-page
    // URL line underneath stays clickable).
    updateLabel.setFont(Font(klangfont::options(10.5f, Font::plain)));
    updateLabel.setColour(Label::textColourId, polytheme::accent);
    updateLabel.setBorderSize(BorderSize<int>(0));
    updateLabel.setJustificationType(Justification::centredLeft);
    updateLabel.setInterceptsMouseClicks(false, false);
    updateLabel.setVisible(false);
    addAndMakeVisible(updateLabel);
    updateLabel.setVisible(false);
    reloadCredits();

    {
        juce::Component::SafePointer<CreditsText> safeThis(this);
        updateChecker.check(
            "studioBischof/SCHLAG",
            lines[0].fromFirstOccurrenceOf("v", false, false),
            [safeThis](const juce::String& latestTag)
            {
                if (safeThis == nullptr)
                    return;

                safeThis->updateLabel.setText(
                    juce::String(juce::CharPointer_UTF8(
                        "\xE2\x80\x93 an update is available on GitHub: "))
                        + latestTag,
                    dontSendNotification);
                safeThis->updateLabel.setVisible(true);
                safeThis->resized();
                safeThis->repaint();
            });
    }
}

void CreditsText::resized()
{
    const int w = getWidth();
    const Font versionFont(klangfont::options(11.5f, Font::bold));
    const int versionWidth = (int) std::ceil(
        GlyphArrangement::getStringWidth(versionFont, lines[0]));

    if (updateLabel.isVisible() && updateLabel.getText().isNotEmpty())
    {
        const int updateWidth = jmin(
            jmax(0, w - versionWidth - 8),
            (int) std::ceil(GlyphArrangement::getStringWidth(
                updateLabel.getFont(), updateLabel.getText()))
                + 4);
        updateLabel.setBounds(versionWidth + 8, 0, updateWidth, 16);
    }
    else
    {
        updateLabel.setBounds(0, 0, 0, 0);
    }

    if (w >= 630)
        githubLink.setBounds(0, 17, 332, 16);
    else if (w >= 360)
        githubLink.setBounds(0, 17, (w - 8) / 2, 16);
    else
        githubLink.setBounds(0, 17, w, 16);
}

void CreditsText::paint(Graphics& g)
{
    const auto paintColumn = [&g](const StringArray& text, int x, int width,
                                  int lineStep, int startY,
                                  float baseSize, int startIndex = 0)
    {
        int y = startY;
        for (int i = startIndex; i < text.size(); ++i)
        {
            const auto& line = text[i];
            const bool heading = line.isNotEmpty() && line == line.toUpperCase();
            g.setFont(Font(klangfont::options(baseSize,
                                              heading ? Font::bold
                                                      : Font::plain)));
            g.setColour(heading ? color::text::labelGray
                                : color::text::mutedGray);
            g.drawText(line, x, y, width, 16,
                       Justification::centredLeft, false);
            y += line.isEmpty() ? 8 : lineStep;
        }
    };

    // Version line spans the full card width so the optional update notice can
    // sit right next to it without colliding with the license column.
    const Font versionFont(klangfont::options(11.5f, Font::bold));
    g.setFont(versionFont);
    g.setColour(color::text::primaryWhite);
    g.drawText(lines[0], 0, 0, getWidth(), 16,
               Justification::centredLeft, false);

    const int w = getWidth();
    if (w < 360)
    {
        // Narrow single-column card: stack both blocks with a smaller size.
        paintColumn(lines, 0, w, 15, 18, 9.0f, 1);
        paintColumn(licenseLines, 0, w, 17, 150, 9.0f);
        return;
    }

    if (w < 630)
    {
        // Medium two-column card (CREDITS under GENERAL/IMPORT): two equal
        // columns with the smaller 9 pt size so every line fits.
        const int colW = (w - 8) / 2;
        paintColumn(lines, 0, colW, 15, 18, 9.0f, 1);
        paintColumn(licenseLines, colW + 8, colW, 17, 18, 9.0f);
        return;
    }

    // The left column has one more line (Björn's credit); 15 px line steps
    // keep the heading clear of the clickable GitHub link while all six
    // credits still fit inside the card.
    paintColumn(lines, 0, 332, 15, 18, 10.5f, 1);
    paintColumn(licenseLines, 348, 332, 17, 18, 10.5f);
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
                           std::function<void()> onScanSamplesIn,
                           bool initialVoiceViewFollow,
                           std::function<void(bool)> onVoiceViewFollowSelected,
                           bool initialMcpEnabled,
                           std::function<juce::String(bool)> onMcpEnabledSelected)
    : apvts(state),
      onTheme(std::move(onThemeSelected)),
      onAnimation(std::move(onAnimationModeSelected)),
      onRescan(std::move(onRescanFolder)),
      onImportPreset(std::move(onImportPresetIn)),
      onImportFolder(std::move(onImportFolderIn)),
      onImportLxr01(std::move(onImportLxr01In)),
      onScanSamples(std::move(onScanSamplesIn)),
      onVoiceViewFollow(std::move(onVoiceViewFollowSelected)),
      onMcpEnabled(std::move(onMcpEnabledSelected))
{
    // Four-column settings layout (224 px columns): GENERAL, IMPORT,
    // OUTPUT ROUTING and MIDI across the top row; CREDITS sits below
    // GENERAL/IMPORT spanning columns 1-2 with two text columns.
    auto* general = addCard("GENERAL", 0, 0, 224, 232);
    auto* importCard = addCard("IMPORT", 240, 0, 224, 244);

    setupSectionLabel(themeLabel, "THEME");
    general->addAndMakeVisible(themeLabel);
    themeLabel.setBounds(12, 38, 200, 14);

    // Display order like KLANG: Dark, Mid-Dark, Cream (slots 0, 2, 1).
    setupSegment(darkButton, "DARK", 0);
    setupSegment(midDarkButton, "MID-DARK", 1);
    setupSegment(creamButton, "CREAM", 2);
    schlag::tooltips::apply(darkButton, "themeDark");
    schlag::tooltips::apply(midDarkButton, "themeMidDark");
    schlag::tooltips::apply(creamButton, "themeCream");
    general->addAndMakeVisible(darkButton);
    general->addAndMakeVisible(midDarkButton);
    general->addAndMakeVisible(creamButton);
    // Contiguous three-cell toggle (no gaps between the cells).
    darkButton.setBounds(12, 56, 66, 28);
    midDarkButton.setBounds(78, 56, 67, 28);
    creamButton.setBounds(145, 56, 67, 28);
    darkButton.onClick = [this] { if (onTheme) onTheme(0); };
    midDarkButton.onClick = [this] { if (onTheme) onTheme(2); };
    creamButton.onClick = [this] { if (onTheme) onTheme(1); };

    // Live graph animations (AEG playhead + filter spectrum): Off hides them,
    // On always shows them, Icon reveals the per-graph hover toggle.
    setupSectionLabel(animationsLabel, "ANIMATIONS");
    general->addAndMakeVisible(animationsLabel);
    animationsLabel.setBounds(12, 104, 200, 14);

    setupSegment(animOffButton, "Off", 0, 3, 10.0f);
    setupSegment(animOnButton, "On", 1, 3, 10.0f);
    setupSegment(animIconButton, "Icon", 2, 3, 10.0f);
    general->addAndMakeVisible(animOffButton);
    general->addAndMakeVisible(animOnButton);
    general->addAndMakeVisible(animIconButton);
    // Contiguous three-cell toggle (no gaps between the cells).
    animOffButton.setBounds(12, 122, 66, 28);
    animOnButton.setBounds(78, 122, 67, 28);
    animIconButton.setBounds(145, 122, 67, 28);
    schlag::tooltips::apply(animOffButton, "animOff");
    schlag::tooltips::apply(animOnButton, "animOn");
    schlag::tooltips::apply(animIconButton, "animIcon");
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
    folderLabel.setBounds(12, 170, 200, 14);

    const auto folder = File::getSpecialLocation(
        File::userDocumentsDirectory).getChildFile("SCHLAG");

    setupSmall(openFolderButton, "OPEN FOLDER");
    setupSmall(rescanButton, "RESCAN FOLDER");
    schlag::tooltips::apply(openFolderButton, "openFolder");
    schlag::tooltips::apply(rescanButton, "rescanFolder");
    general->addAndMakeVisible(rescanButton);
    general->addAndMakeVisible(openFolderButton);
    rescanButton.setBounds(12, 188, 96, 28);
    openFolderButton.setBounds(116, 188, 96, 28);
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
    importCard->addAndMakeVisible(importPresetsLabel);
    importPresetsLabel.setBounds(12, 38, 200, 14);

    setupSectionLabel(sampleImportLabel, "SAMPLE IMPORT");
    importCard->addAndMakeVisible(sampleImportLabel);
    sampleImportLabel.setBounds(12, 136, 200, 14);

    setupSmall(importPresetButton, "IMPORT PRESET");
    setupSmall(importFolderButton, "IMPORT FOLDER");
    setupSmall(importLxr01Button, "IMPORT LXR-01");
    schlag::tooltips::apply(importPresetButton, "importPreset");
    schlag::tooltips::apply(importFolderButton, "importFolder");
    schlag::tooltips::apply(importLxr01Button, "importLxr01");
    importCard->addAndMakeVisible(importPresetButton);
    importCard->addAndMakeVisible(importFolderButton);
    importCard->addAndMakeVisible(importLxr01Button);
    importPresetButton.setBounds(12, 56, 96, 28);
    importFolderButton.setBounds(116, 56, 96, 28);
    importLxr01Button.setBounds(12, 90, 200, 28);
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
    schlag::tooltips::apply(scanSamplesButton, "scanSamples");
    importCard->addAndMakeVisible(scanSamplesButton);
    scanSamplesButton.setBounds(12, 154, 200, 28);
    scanSamplesButton.onClick = [this]
    {
        scanSamplesButton.flashFor(120);
        if (onScanSamples)
            onScanSamples();
    };
    importNote.setText("Import: .xml/.snd, folders, LXR-01\n"
                       "WAVs: Documents/SCHLAG/samples",
                       dontSendNotification);
    importNote.setFont(Font(klangfont::options(9.0f)));
    importNote.setColour(Label::textColourId, color::text::mutedGray);
    importNote.setJustificationType(Justification::centredLeft);
    importNote.setInterceptsMouseClicks(false, false);
    importCard->addAndMakeVisible(importNote);
    importNote.setBounds(12, 196, 200, 28);

    // Output routing card: each voice goes to Stereo or its own output
    // channel Ch3..Ch8 (voice 1 = Ch3 ... voice 6 = Ch8).
    auto* routing = addCard("OUTPUT ROUTING", 720, 0, 224, 190);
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
        label->setBounds(12, y, 44, 22);
        voiceRowLabels[(size_t) voice] = std::move(label);

        auto stereo = std::make_unique<MacroSixPushButton>("Stereo");
        auto alt = std::make_unique<MacroSixPushButton>(channelName);
        setupSegment(*stereo, "Stereo", 0, 2, 9.0f);
        setupSegment(*alt, channelName, 1, 2, 9.0f);
        schlag::tooltips::apply(*stereo, id);
        schlag::tooltips::apply(*alt, id);
        routing->addAndMakeVisible(*stereo);
        routing->addAndMakeVisible(*alt);
        // Contiguous two-cell toggle, narrower than the section width and
        // sitting directly next to the voice label on the left.
        stereo->setBounds(58, y, 62, 22);
        alt->setBounds(120, y, 62, 22);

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
    auto* midiCard = addCard("MIDI", 480, 0, 224, 320);

    setupSectionLabel(midiStartLabel, "INPUT START NOTE");
    midiCard->addAndMakeVisible(midiStartLabel);
    midiStartLabel.setBounds(12, 34, 200, 14);

    std::array<MacroSixPushButton*, 4> startButtons {
        &startC1Button, &startC2Button, &startC3Button, &startC4Button
    };
    for (int i = 0; i < 4; ++i)
    {
        setupSegment(*startButtons[(size_t) i], startButtons[(size_t) i]->getButtonText(),
                     i, 4, 10.0f);
        startButtons[(size_t) i]->setV05MaxFontHeight(10.0f);
        schlag::tooltips::apply(*startButtons[(size_t) i], "midiStartNote");
        midiCard->addAndMakeVisible(*startButtons[(size_t) i]);
        // Contiguous four-cell toggle (C1..C4, no gaps between the cells).
        startButtons[(size_t) i]->setBounds(12 + i * 50, 54, 50, 28);
    }

    // MIDI output latch below the start-note block in the narrow column.
    setupSectionLabel(midiOutLabel, "MIDI OUTPUT");
    midiCard->addAndMakeVisible(midiOutLabel);
    midiOutLabel.setBounds(12, 134, 200, 14);

    midiOutToggle = std::make_unique<SettingOnButton>(apvts, "midiOut");
    midiCard->addAndMakeVisible(*midiOutToggle);
    midiOutToggle->setBounds(12, 152, 116, 28);

    midiNote.setText("Channel 1 pads:\nDR1 DR2 DR3 SNR CYM HH CL HH OP",
                     dontSendNotification);
    midiNote.setFont(Font(klangfont::options(9.0f)));
    midiNote.setColour(Label::textColourId, color::text::mutedGray);
    midiNote.setJustificationType(Justification::centredLeft);
    midiNote.setInterceptsMouseClicks(false, false);
    midiCard->addAndMakeVisible(midiNote);
    midiNote.setBounds(12, 92, 200, 28);

    setupSectionLabel(midiLayoutLabel, "INPUT LAYOUT");
    midiCard->addAndMakeVisible(midiLayoutLabel);
    midiLayoutLabel.setBounds(12, 196, 200, 14);

    setupSegment(whiteBlackButton, "White + Black", 0, 2, 10.0f);
    setupSegment(whiteOnlyButton, "White only", 1, 2, 10.0f);
    schlag::tooltips::apply(whiteBlackButton, "midiPadKeyLayout");
    schlag::tooltips::apply(whiteOnlyButton, "midiPadKeyLayout");
    midiCard->addAndMakeVisible(whiteBlackButton);
    midiCard->addAndMakeVisible(whiteOnlyButton);
    // Contiguous two-cell toggle, narrower than the section width.
    whiteBlackButton.setBounds(12, 214, 88, 28);
    whiteOnlyButton.setBounds(100, 214, 88, 28);

    // White-key note mapping belongs directly under the pad key layout toggle.
    midiLayoutNote.setText("White only: C D E F G A B", dontSendNotification);
    midiLayoutNote.setFont(Font(klangfont::options(9.0f)));
    midiLayoutNote.setColour(Label::textColourId, color::text::mutedGray);
    midiLayoutNote.setJustificationType(Justification::centredLeft);
    midiLayoutNote.setInterceptsMouseClicks(false, false);
    midiCard->addAndMakeVisible(midiLayoutNote);
    midiLayoutNote.setBounds(12, 258, 200, 14);

    // Voice View follows incoming MIDI notes and external controller changes.
    setupSmall(voiceFollowButton, "Voice View follows MIDI+CTRL");
    voiceFollowButton.setV05MaxFontHeight(9.5f);
    voiceFollowButton.setClickingTogglesState(false);
    voiceFollowButton.getProperties().set("arrowToggleSelf", true);
    schlag::tooltips::apply(voiceFollowButton, "voiceFollow");
    voiceFollowButton.setToggleState(initialVoiceViewFollow, dontSendNotification);
    midiCard->addAndMakeVisible(voiceFollowButton);
    voiceFollowButton.setBounds(12, 280, 200, 28);
    voiceFollowButton.onClick = [this]
    {
        const bool next = ! voiceFollowButton.getToggleState();
        setVoiceViewFollow(next);
        if (onVoiceViewFollow)
            onVoiceViewFollow(next);
    };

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

    // Own MCP SERVER section directly below the MIDI card. Local HTTP
    // endpoint for AI control with Off/On switch, Copy URL and status line.
    auto* mcpCard = addCard("MCP SERVER", 480, 336, 224, 164);
    setupSegment(mcpOffButton, "Off", 0, 2, 10.0f);
    setupSegment(mcpOnButton, "On", 1, 2, 10.0f);
    setupSmall(mcpCopyButton, "Copy URL");
    mcpCard->addAndMakeVisible(mcpOffButton);
    mcpCard->addAndMakeVisible(mcpOnButton);
    mcpCard->addAndMakeVisible(mcpCopyButton);
    mcpOffButton.setBounds(12, 42, 56, 28);
    mcpOnButton.setBounds(68, 42, 56, 28);
    mcpCopyButton.setBounds(132, 42, 80, 28);
    schlag::tooltips::apply(mcpCopyButton, "mcpCopy");
    schlag::tooltips::apply(mcpOffButton, "mcpOff");
    schlag::tooltips::apply(mcpOnButton, "mcpOn");
    mcpCopyButton.onClick = [this]
    {
        if (mcpCopyUrl.isNotEmpty())
            SystemClipboard::copyTextToClipboard(mcpCopyUrl);

        mcpCopyButton.flashFor(120);
    };
    mcpOffButton.onClick = [this]
    {
        if (onMcpEnabled)
            onMcpEnabled(false);
        else
            setMcpState(false, {});
    };
    mcpOnButton.onClick = [this]
    {
        if (onMcpEnabled)
            onMcpEnabled(true);
        else
            setMcpState(false, {});
    };

    mcpStatusLabel.setFont(Font(klangfont::options(8.5f)));
    mcpStatusLabel.setColour(Label::textColourId, color::text::mutedGray);
    mcpStatusLabel.setJustificationType(Justification::centredLeft);
    mcpStatusLabel.setInterceptsMouseClicks(false, false);
    mcpCard->addAndMakeVisible(mcpStatusLabel);
    mcpStatusLabel.setBounds(12, 80, 200, 16);

    mcpHintLabel.setText("Local HTTP endpoint for AI control.\nCopy the URL into your MCP client.",
                         dontSendNotification);
    mcpHintLabel.setFont(Font(klangfont::options(9.0f)));
    mcpHintLabel.setColour(Label::textColourId, color::text::mutedGray);
    mcpHintLabel.setJustificationType(Justification::centredLeft);
    mcpHintLabel.setInterceptsMouseClicks(false, false);
    mcpCard->addAndMakeVisible(mcpHintLabel);
    mcpHintLabel.setBounds(12, 104, 200, 32);
    setMcpState(initialMcpEnabled, {});

    // Credits below GENERAL/IMPORT, spanning columns 1-2 (two text columns).
    auto* creditsCard = addCard("CREDITS", 0, 260, 464, 240);
    creditsCard->addAndMakeVisible(credits);
    credits.setBounds(12, 36, 440, 190);

    setThemeIndex(initialTheme);
    setAnimationMode(initialAnimationMode);
}

void SettingsPage::reloadTexts()
{
    credits.reloadCredits();
    repaint();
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

void SettingsPage::setVoiceViewFollow(bool enabled)
{
    voiceFollowButton.setToggleState(enabled, dontSendNotification);
    voiceFollowButton.repaint();
}

void SettingsPage::setMcpState(bool enabled, const juce::String& statusText,
                               const juce::String& copyUrl)
{
    if (copyUrl.isNotEmpty())
        mcpCopyUrl = copyUrl;

    mcpOffButton.setToggleState(! enabled, dontSendNotification);
    mcpOnButton.setToggleState(enabled, dontSendNotification);
    mcpOffButton.repaint();
    mcpOnButton.repaint();
    mcpStatusLabel.setText(statusText, dontSendNotification);
    mcpStatusLabel.setColour(Label::textColourId,
                             enabled ? polytheme::accent
                                     : color::text::mutedGray);
    mcpStatusLabel.repaint();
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

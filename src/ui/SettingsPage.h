#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <array>
#include <functional>
#include <memory>
#include <vector>

#include "PolyWidgets.h"
#include "SchlagLayout.h"
#include "GithubUpdateCheck.h"

class CreditsText : public juce::Component
{
public:
    CreditsText();

    // Reloads Documents/SCHLAG/Credits.json (template created when missing,
    // built-in defaults as fallback).
    void reloadCredits();

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    juce::StringArray lines;
    juce::StringArray licenseLines;
    polyui::MacroSixLinkLabel githubLink;
    juce::Label updateLabel;
    klangupdate::GithubUpdateChecker updateChecker;
};

// Settings page: theme switch, per-voice output routing, MIDI input mapping,
// user folder actions and open-source credits.
class SettingsPage : public juce::Component
{
public:
    SettingsPage(juce::AudioProcessorValueTreeState& apvts,
                 std::function<void(int)> onThemeSelected, int initialTheme,
                 int initialAnimationMode,
                 std::function<void(int)> onAnimationModeSelected,
                 std::function<void()> onRescanFolder = {},
                 std::function<void()> onImportPresetIn = {},
                 std::function<void()> onImportFolderIn = {},
                 std::function<void()> onImportLxr01In = {},
                 std::function<void()> onScanSamplesIn = {},
                 bool initialVoiceViewFollow = false,
                 std::function<void(bool)> onVoiceViewFollowSelected = {},
                 bool initialMcpEnabled = false,
                 std::function<juce::String(bool)> onMcpEnabledSelected = {});

    void setThemeIndex(int index);
    void setAnimationMode(int mode);
    void setVoiceViewFollow(bool enabled);
    void setMcpState(bool enabled, const juce::String& statusText,
                     const juce::String& copyUrl = {});
    // Reloads editable texts (Credits.json) after Rescan Folder.
    void reloadTexts();
    void paint(juce::Graphics& g) override;

private:
    polyui::MacroSixSectionFrame* addCard(const juce::String& title, int x, int y,
                                          int w, int h);
    void setupSegment(polyui::MacroSixPushButton& b, const juce::String& text,
                      int index, int count = 3, float maxFont = 11.0f);
    void setupSmall(polyui::MacroSixPushButton& b, const juce::String& text);
    void setupSectionLabel(juce::Label& label, const juce::String& text);

    juce::AudioProcessorValueTreeState& apvts;
    std::function<void(int)> onTheme;
    std::function<void(int)> onAnimation;
    std::function<void()> onRescan;
    std::function<void()> onImportPreset;
    std::function<void()> onImportFolder;
    std::function<void()> onImportLxr01;
    std::function<void()> onScanSamples;
    std::function<void(bool)> onVoiceViewFollow;
    std::function<juce::String(bool)> onMcpEnabled;
    juce::String mcpCopyUrl { "http://127.0.0.1:61171/mcp" };
    polyui::MacroSixPushButton darkButton { "DARK" };
    polyui::MacroSixPushButton midDarkButton { "MID-DARK" };
    polyui::MacroSixPushButton creamButton { "CREAM" };
    polyui::MacroSixPushButton animOffButton { "Off" };
    polyui::MacroSixPushButton animOnButton { "On" };
    polyui::MacroSixPushButton animIconButton { "Icon" };
    polyui::MacroSixPushButton openFolderButton { "OPEN FOLDER" };
    polyui::MacroSixPushButton rescanButton { "RESCAN FOLDER" };
    polyui::MacroSixPushButton importPresetButton { "IMPORT PRESET" };
    polyui::MacroSixPushButton importFolderButton { "IMPORT FOLDER" };
    polyui::MacroSixPushButton importLxr01Button { "IMPORT LXR-01" };
    polyui::MacroSixPushButton scanSamplesButton { "SCAN SAMPLE FOLDER" };
    polyui::MacroSixPushButton mcpOffButton { "Off" };
    polyui::MacroSixPushButton mcpOnButton { "On" };
    polyui::MacroSixPushButton mcpCopyButton { "Copy URL" };
    std::array<std::unique_ptr<polyui::MacroSixPushButton>, 6> voiceStereoButtons;
    std::array<std::unique_ptr<polyui::MacroSixPushButton>, 6> voiceAltButtons;
    std::array<std::unique_ptr<juce::Label>, 6> voiceRowLabels;
    std::array<std::unique_ptr<juce::ParameterAttachment>, 6> voiceOutAttachments;
    polyui::MacroSixPushButton startC1Button { "C1" };
    polyui::MacroSixPushButton startC2Button { "C2" };
    polyui::MacroSixPushButton startC3Button { "C3" };
    polyui::MacroSixPushButton startC4Button { "C4" };
    polyui::MacroSixPushButton whiteBlackButton { "White + Black" };
    polyui::MacroSixPushButton whiteOnlyButton { "White Notes Only" };
    polyui::MacroSixPushButton voiceFollowButton { "Voice View follows MIDI+CTRL" };
    juce::Label themeLabel, animationsLabel, folderLabel, importPresetsLabel,
        sampleImportLabel;
    juce::Label midiStartLabel, midiLayoutLabel, midiNote, midiLayoutNote;
    juce::Label midiOutLabel;
    juce::Label mcpStatusLabel, mcpHintLabel;
    std::unique_ptr<polyui::MacroSixPushButton> midiOutToggle;
    juce::Label importNote;
    std::unique_ptr<juce::ParameterAttachment> startNoteAttachment;
    std::unique_ptr<juce::ParameterAttachment> padLayoutAttachment;
    CreditsText credits;
    std::vector<std::unique_ptr<polyui::MacroSixSectionFrame>> cards;
};

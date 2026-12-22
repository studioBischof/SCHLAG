#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <array>
#include <functional>
#include <memory>
#include <vector>

#include "PolyWidgets.h"
#include "SchlagLayout.h"

class CreditsText : public juce::Component
{
public:
    CreditsText();

    void paint(juce::Graphics& g) override;

private:
    juce::StringArray lines;
    juce::StringArray licenseLines;
};

// Settings page: theme switch, per-voice output routing, MIDI input mapping,
// user folder actions and open-source credits.
class SettingsPage : public juce::Component
{
public:
    SettingsPage(juce::AudioProcessorValueTreeState& apvts,
                 std::function<void(int)> onThemeSelected, int initialTheme,
                 std::function<void()> onRescanFolder = {});

    void setThemeIndex(int index);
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
    std::function<void()> onRescan;
    polyui::MacroSixPushButton darkButton { "DARK" };
    polyui::MacroSixPushButton midDarkButton { "MID-DARK" };
    polyui::MacroSixPushButton creamButton { "CREAM" };
    polyui::MacroSixPushButton openFolderButton { "OPEN FOLDER" };
    polyui::MacroSixPushButton rescanButton { "RESCAN FOLDER" };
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
    juce::Label themeLabel, folderLabel;
    juce::Label midiStartLabel, midiLayoutLabel, midiNote;
    std::unique_ptr<juce::ParameterAttachment> startNoteAttachment;
    std::unique_ptr<juce::ParameterAttachment> padLayoutAttachment;
    CreditsText credits;
    std::vector<std::unique_ptr<polyui::MacroSixSectionFrame>> cards;
};

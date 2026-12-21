#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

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
};

// Settings page: theme switch, user folder actions and open-source credits.
class SettingsPage : public juce::Component
{
public:
    SettingsPage(std::function<void(int)> onThemeSelected, int initialTheme,
                 std::function<void()> onRescanFolder = {});

    void setRoutingMode(int index);
    void setThemeIndex(int index);
    void paint(juce::Graphics& g) override;

private:
    polyui::MacroSixSectionFrame* addCard(const juce::String& title, int x, int y,
                                          int w, int h);
    void setupSegment(polyui::MacroSixPushButton& b, const juce::String& text,
                      int index);
    void setupSmall(polyui::MacroSixPushButton& b, const juce::String& text);
    void setupSectionLabel(juce::Label& label, const juce::String& text);

    std::function<void(int)> onTheme;
    std::function<void()> onRescan;
    polyui::MacroSixPushButton darkButton { "DARK" };
    polyui::MacroSixPushButton midDarkButton { "MID-DARK" };
    polyui::MacroSixPushButton creamButton { "CREAM" };
    polyui::MacroSixPushButton openFolderButton { "OPEN FOLDER" };
    polyui::MacroSixPushButton rescanButton { "RESCAN FOLDER" };
    polyui::MacroSixPushButton stereoButton { "STEREO OUT" };
    polyui::MacroSixPushButton multiButton { "MULTI OUT" };
    juce::Label themeLabel, folderLabel;
    juce::Label routingLabel, routingNote;
    int routingMode = 0;
    CreditsText credits;
    std::vector<std::unique_ptr<polyui::MacroSixSectionFrame>> cards;
};

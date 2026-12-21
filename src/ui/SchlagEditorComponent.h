#pragma once

// SCHLAG editor surface: header bar, page tabs, voice pages, voice mixer and
// the FX/SEQ/MORPH/SETTINGS pages. Hosted by the mockup app for now and by
// the plugin editor later. All controls bind to the APVTS only.

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <array>
#include <functional>
#include <memory>
#include <utility>
#include <vector>

#include "DesignTokens.h"
#include "KlangLookAndFeel.h"
#include "KlangTheme.h"
#include "PluginLookAndFeel.h"
#include "UiFont.h"
#include "UiTheme.h"
#include "PolyWidgets.h"
#include "SchlagLayout.h"
#include "SchlagController.h"
#include "FxPage.h"
#include "SeqPage.h"
#include "MorphPage.h"
#include "SettingsPage.h"

namespace polyui { class BrowserPopup; } // ui/BrowserPopup.h (KLANG preset browser)

class HeaderMeter : public juce::Component
{
public:
    void paint(juce::Graphics& g) override;
};

class SchlagController;

// Thin vertical level meter next to a voice-mixer fader: a short rail that
// fills from the bottom with the voice's current output level.
class VoiceLevelMeter : public juce::Component, private juce::Timer
{
public:
    VoiceLevelMeter();
    ~VoiceLevelMeter() override;

    void setLevel(float newLevel);
    // With a controller the meter follows the real output level of the mixer voice
    // (0-2 Drum 1-3, 3 Snare, 4 Cymbal, 5 Hihat); without one it keeps the mock level.
    void setSource(SchlagController* controller, int voiceIndex);
    void paint(juce::Graphics& g) override;

private:
    void timerCallback() override;

    SchlagController* source = nullptr;
    int sourceVoice = 0;
    float level = 0.0f;
};

// Transparent overlay over the six Voice Mixer faders: click + drag paints a
// level curve across the faders.
class MixerCurveOverlay : public juce::Component
{
public:
    explicit MixerCurveOverlay(juce::AudioProcessorValueTreeState& state);

    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;
    void mouseUp(const juce::MouseEvent&) override;

private:
    void setFader(int index, float y);
    void apply(const juce::MouseEvent& e);

    juce::AudioProcessorValueTreeState& apvts;
    int lastIndex = -1;
};

// Caption above a two-state MacroSixToggle, matching the height and caption
// placement of MacroSixChoice (used for FM Mode and Velo > Vol).
class LabeledToggle : public juce::Component
{
public:
    LabeledToggle(juce::AudioProcessorValueTreeState& state,
                  const juce::String& paramId, const juce::String& labelText);

    void resized() override;

private:
    juce::Label label;
    std::unique_ptr<polyui::MacroSixToggle> toggle;
};

// Section frame whose title can act as a toggle (used for the Hi-Hat CL/OP
// super-group). In dual-title mode both state titles are drawn in the title
// row with the rule line between them.
class ClickableSectionFrame : public polyui::MacroSixSectionFrame
{
public:
    explicit ClickableSectionFrame(const juce::String& titleText);

    void setTitleClickable(bool shouldBeClickable);
    void setDualTitle(const juce::String& left, const juce::String& right,
                      bool openActive);
    void clearDualTitle();
    void mouseDown(const juce::MouseEvent& e) override;
    void paint(juce::Graphics& g) override;

    std::function<void(bool)> onStateClick;
    bool titleClickable = false;
    bool dualTitle = false;
    bool showSubTitles = false;
    bool rightActive = false;
    juce::String leftTitle, rightTitle;
};

// Short helper text above the voice Copy/Paste buttons.
class CopyHintComponent : public juce::Component
{
public:
    CopyHintComponent();

    void paint(juce::Graphics& g) override;
};

// Voice page tab (DRUM 1 .. HIHAT). Besides the normal tab look it can show a
// short signal highlight while its voice is producing output (plugin mode).
class VoiceTabButton : public polyui::MacroSixPushButton
{
public:
    explicit VoiceTabButton(const juce::String& text);

    // 0..1 highlight strength; 0 = normal tab look.
    void setSignalLevel(float newLevel);
    void paintButton(juce::Graphics& g, bool highlighted, bool down) override;

private:
    float signalLevel = 0.0f;
};

class SchlagEditorComponent : public juce::Component, private juce::Timer
{
public:
    explicit SchlagEditorComponent(juce::AudioProcessorValueTreeState& apvts,
                                   int initialTheme = polytheme::themeMidDark,
                                   SchlagController* controller = nullptr);

    ~SchlagEditorComponent() override;

    void setTheme(int themeIndex);
    int getTheme() const noexcept;
    void setVoice(int voice);
    void setPage(int page);

    // Called after setTheme (not from the constructor); the plugin editor uses
    // it to persist the theme in Documents/SCHLAG/ui/gui-state.json.
    std::function<void(int)> onThemeChanged;

    void updateTabs();
    void updatePageVisibility();
    void paint(juce::Graphics& g) override;
    void mouseDown(const juce::MouseEvent& e) override;
    void toggleTheme();
    void resized() override;

private:
    void timerCallback() override;
    void applyTheme(int themeIndex, bool restyleChildren);

    // Preset browser (plugin mode only; mock mode keeps the static factory list).
    schlag::PresetManager* presetManager() const;
    void refreshPresetList();
    void loadPresetAt(int index);
    void stepPreset(int delta);
    void showPresetMenu();
    void showPresetContextMenu(int entryId, juce::Point<int> screenPosition);
    void savePreset(bool askForName);
    void loadPatternSet(int project);
    int currentPresetIndex = 0;
    std::unique_ptr<juce::FileChooser> presetFileChooser;
    std::unique_ptr<polyui::BrowserPopup> presetBrowser;

    struct SlotControl
    {
        std::unique_ptr<juce::Component> comp;
        bool isChoice = false;
    };

    struct VoiceSection
    {
        juce::String title;
        int group = 0;
        int maxSlots = 0;
        int rowCount = 0;
        int height = 0;
        int x = 0;
        int y = 0;
        int width = designtokens::columnWidth;
        int column = 0;
        int splitCount = 0;
        bool visible = true;
        std::unique_ptr<polyui::MacroSixSectionFrame> frame;
        std::vector<SlotControl> controls;
    };

    void setupHeaderButton(polyui::MacroSixPushButton& button,
                           const juce::String& text, int maxFont = 12);
    void buildHeader();
    void buildSections();
    void buildMixer();
    void layoutMixer();
    std::unique_ptr<juce::Component> makeKnob(const juce::String& id,
                                              const juce::String& caption);
    void rebuildVoiceControls();
    void layoutSectionControls(VoiceSection& s);

    juce::AudioProcessorValueTreeState& apvts;
    SchlagController* controller = nullptr;
    int currentVoice = 0;
    int currentPage = 0;
    int currentTheme = 0;

    std::vector<std::unique_ptr<polyui::MacroSixPushButton>> allTabs;
    std::array<polyui::MacroSixPushButton*, 6> voiceTabs { nullptr };
    std::array<VoiceTabButton*, 6> voiceSignalTabs { nullptr };
    std::array<float, 6> voiceTabSignal {};
    polyui::MacroSixPushButton* fxTab = nullptr;
    polyui::MacroSixPushButton* seqTab = nullptr;
    polyui::MacroSixPushButton* morphTab = nullptr;
    polyui::MacroSixPushButton* settingsTab = nullptr;
    std::array<std::unique_ptr<PowerToggle>, 3> pageToggles;

    polyui::MacroSixPushButton undoButton { "<" };
    polyui::MacroSixPushButton redoButton { ">" };
    polyui::PresetComboBox presetBox;
    polyui::MacroSixPushButton prevPresetButton { "<" };
    polyui::MacroSixPushButton nextPresetButton { ">" };
    polyui::MacroSixPushButton saveButton { "Save" };
    polyui::MacroSixPushButton saveAsButton { "Save As" };
    polyui::MacroSixPushButton copyButton { "Copy" };
    polyui::MacroSixPushButton pasteButton { "Paste" };
    CopyHintComponent copyHint;
    ClickableSectionFrame* oscFrame = nullptr;
    bool hiHatOpen = false;
    std::unique_ptr<polyui::MacroSixKnob> masterTuneKnob;
    std::unique_ptr<polyui::MacroSixKnob> morphKnob;
    std::unique_ptr<polyui::MacroSixKnob> sampleRateKnob;
    std::unique_ptr<polyui::MacroSixKnob> masterVolumeKnob;
    std::array<juce::String, 4> headerKnobDragText;
    HeaderMeter headerMeter;

    std::vector<VoiceSection> sections;

    std::unique_ptr<polyui::MacroSixSectionFrame> mixerFrame;
    std::vector<std::unique_ptr<juce::Component>> mixerControls;
    std::array<std::unique_ptr<VoiceLevelMeter>, 6> mixerLevelMeters;
    std::vector<std::unique_ptr<juce::Label>> mixerCaptionLabels;
    std::unique_ptr<MixerCurveOverlay> mixerCurveOverlay;

    std::unique_ptr<FxOverlay> fxOverlay;
    std::unique_ptr<PatternPage> seqPage;
    std::unique_ptr<MorphPage> morphPage;
    std::unique_ptr<SettingsPage> settingsPage;
};

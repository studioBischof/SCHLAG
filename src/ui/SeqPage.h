#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

#include "PolyWidgets.h"
#include "SchlagLayout.h"

#include <optional>
#include "SchlagController.h"
#include "model/PatternModel.h"
#include "model/PresetManager.h"

// Sequencer pattern page (7 tracks x 64 steps + per-track detail lane).
class PatternPage : public juce::Component, private juce::Timer
{
public:
    explicit PatternPage(juce::AudioProcessorValueTreeState& state,
                         SchlagController* controllerIn = nullptr);

    ~PatternPage() override { stopTimer(); }

    void paint(juce::Graphics& g) override;
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;
    void mouseUp(const juce::MouseEvent& e) override;
    void mouseMove(const juce::MouseEvent& e) override;
    void mouseExit(const juce::MouseEvent& e) override;

    // Call after PresetManager::loadProjectPatterns replaced the 64 slots:
    // reloads the cache (does not change the current kit).
    void patternSetLoaded();

    // Shows one pattern slot in the editor and requests it on the engine.
    // Loading/switching patterns in SEQ never changes the current kit.
    void showPattern (int nr);

    // Updates voice-dependent labels (sequencer lanes + lock target chooser)
    // to the engines currently assigned to the six voice slots.
    void refreshVoiceEngines();

    // A kit preset can belong to several patterns across the project sets.
    // The SEQ page shows a selector button when there is more than one; a
    // click cycles through them (loading the matching project set if needed).
    void setPresetPatternChoices (const std::vector<schlag::PresetManager::PatternLocation>& choices,
                                 int selected = 0);
    void clearPresetPatternChoices();

    // Pattern undo/redo, also used by the header UNDO/REDO buttons.
    bool undoEdit();
    bool redoEdit();

    // Re-applies editable tooltip texts (Documents/SCHLAG/Tooltips.json)
    // after Rescan Folder.
    void reloadTexts();

    // Load button: opens the preset browser to load a pattern set/preset
    // pattern. Save button: stores the current 64 patterns as a user pattern.
    std::function<void()> onLoadPattern;
    std::function<void()> onSavePattern;
    juce::Component& getLoadPatternButton() { return loadPatternButton; }

    // Keyboard/a11y focus target for the 7x64 step grid: arrows move the
    // keyboard cursor (selected track + step), Enter/Space toggles the step.
    bool activateWithKey(const juce::KeyPress& key);
    bool arrowStep(const juce::KeyPress& key);
    void setGridKeyboardFocus(bool focused);
    juce::Rectangle<int> gridFocusBounds() const;
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;

private:
    enum class DragMode { None, Step, StepInvert, Detail, Length };

    static constexpr int gridX = 112;
    static constexpr int gridW = schlagui::kContentWidth - gridX - 4;
    // The top option row holds SEQ ON/OFF, PRESETS CHANGE KITS and PRESETS
    // SET NOTES; the pattern row and everything below it sit below that row
    // with extra breathing room under the OFF/ON buttons.
    static constexpr int rowShift = 36;
    static constexpr int lanesY = 52 + rowShift;
    // Bottom edge shared by the detail lane; the detail area grows upward
    // depending on the square step height.
    static constexpr int detailBottom = 232 + rowShift + 168;

    int laneHeightPx() const;
    int detailTopPx() const;
    int detailHeightPx() const;
    void updateStepLayout();

    juce::String trackLabelFor(int track) const;
    void rebuildLockChooserLabels();

    int trackAt(int y) const;
    int stepAt(int x) const;
    int visibleSteps() const;
    int defaultTrackLength(int track) const;
    bool isOn(int track, int step) const;
    void applyStep(int track, int step);
    void setDetailAt(int track, int step, int y);
    float detailValue(int track, int step) const;
    void updatePatternLabel();
    void updateLockChooser();
    void ensureGestureUndo();
    void loadPatternLocation (const schlag::PresetManager::PatternLocation& location);
    void updatePresetPatternButton();
    void timerCallback() override;

    schlag::PatternModel* activeModel() const;
    void refreshFromModel();
    int lengthAt(int track) const;
    uint8_t velocityAt(int track, int step) const;
    void updateModelMutes();

    juce::AudioProcessorValueTreeState& apvts;
    SchlagController* controller = nullptr;
    juce::ComboBox patternBox;
    polyui::MacroSixPushButton prevButton { "<" };
    polyui::MacroSixPushButton nextButton { ">" };
    polyui::MacroSixPushButton loadPatternButton { "LOAD" };
    polyui::MacroSixPushButton savePatternButton { "SAVE" };
    polyui::MacroSixPushButton copyPatternButton { "COPY" };
    polyui::MacroSixPushButton pastePatternButton { "PASTE" };
    polyui::MacroSixPushButton duplicateButton { "DUPLICATE x2" };
    polyui::MacroSixPushButton halveButton { "HALVE /2" };
    polyui::MacroSixPushButton playButton { "PLAY" };
    polyui::MacroSixPushButton recButton { "REC" };
    polyui::MacroSixPushButton syncButton { "SYNC" };
    polyui::MacroSixPushButton resetButton { "RESET" };
    polyui::MacroSixPushButton presetPatternButton { "PRESET PATTERN" };
    std::vector<std::unique_ptr<polyui::MacroSixPushButton>> detailTabs;
    std::unique_ptr<polyui::MacroSixChoice> lock1Choice;
    std::unique_ptr<polyui::MacroSixChoice> lock2Choice;

    // PRESETS CHANGE KITS / PRESETS SET NOTES (OFF / ON segment pairs at the
    // top of the page).
    std::array<std::unique_ptr<polyui::MacroSixPushButton>, 4> seqOptionButtons;
    std::unique_ptr<juce::ParameterAttachment> kitFollowAttachment;
    std::unique_ptr<juce::ParameterAttachment> noteLockAttachment;
    std::unique_ptr<juce::ParameterAttachment> syncAttachment;
    std::vector<schlag::PresetManager::PatternLocation> presetPatternChoices;
    int presetPatternChoice = 0;
    std::optional<schlag::PatternBytes> patternClipboard;

    int laidOutSteps = 0;
    int patternIndex = 0;
    int pendingPatternSelection = -1; // dropdown/request shown until engine confirms
    int selectedTrack = 0;
    int detailTab = 0;
    int activeLock = 0;
    int keyboardStep = 0;
    bool gridKeyboardFocus = false;
    std::array<int, 7> playheads {};
    int paintValue = -1;
    bool playing = false;
    bool recording = false;

    DragMode dragMode = DragMode::None;
    bool gestureUndoPushed = false;
    int lengthDragTrack = -1;
    int lengthDragStartX = 0;
    int lengthDragStartValue = 16;
    int detailDragTrack = -1;
    int detailDragLastStep = -1;
    int invertDragTrack = -1;
    bool invertFromRight = false;
    int invertDragLastStep = -1;
    uint64_t invertDragVisited = 0;

    // Cursor policy by hovered region: clickable buttons/steps/areas = hand,
    // sliders and everything else = standard arrow.
    void updateCursorAt(juce::Point<float> position);

    schlag::PatternBytes cached {};

    std::array<uint64_t, 7> stepBits {};
    std::array<uint8_t, 7> trackLength { 16, 16, 16, 16, 16, 16, 16 };
    std::array<bool, 7> mutes {};
    std::array<bool, 7> solos {};
    std::array<std::array<uint8_t, 64>, 7> velocities {};
};

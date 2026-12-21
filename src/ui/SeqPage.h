#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <array>
#include <cstdint>
#include <memory>
#include <vector>

#include "PolyWidgets.h"
#include "SchlagLayout.h"
#include "SchlagController.h"
#include "model/PatternModel.h"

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
    void mouseUp(const juce::MouseEvent&) override;

private:
    static constexpr int gridX = 112;
    static constexpr int gridW = 588;
    static constexpr int lanesY = 52;
    static constexpr int laneH = 24;
    static constexpr int detailY = 232;
    static constexpr int detailH = 168;

    static constexpr const char* trackNames[7] = {
        "DRUM1", "DRUM2", "DRUM3", "SNARE", "CLP/CYM", "CL HH", "OP HH"
    };

    int trackAt(int y) const;
    int stepAt(int x) const;
    bool isOn(int track, int step) const;
    void applyStep(int track, int step);
    float detailValue(int track, int step) const;
    void updatePatternLabel();
    void updateLockChooser();
    void timerCallback() override;

    schlag::PatternModel* activeModel() const;
    void refreshFromModel();
    int lengthAt(int track) const;
    uint8_t velocityAt(int track, int step) const;
    void updateModelMutes();

    juce::AudioProcessorValueTreeState& apvts;
    SchlagController* controller = nullptr;
    std::unique_ptr<polyui::MacroSixToggle> onToggle;
    juce::Label patternLabel;
    polyui::MacroSixPushButton prevButton { "<" };
    polyui::MacroSixPushButton nextButton { ">" };
    polyui::MacroSixPushButton duplicateButton { "DUPLICATE x2" };
    polyui::MacroSixPushButton halveButton { "HALVE /2" };
    polyui::MacroSixPushButton undoButton { "UNDO" };
    polyui::MacroSixPushButton redoButton { "REDO" };
    polyui::MacroSixPushButton playButton { "PLAY" };
    polyui::MacroSixPushButton recButton { "REC" };
    polyui::MacroSixPushButton resetButton { "RESET" };
    std::vector<std::unique_ptr<polyui::MacroSixPushButton>> detailTabs;
    std::unique_ptr<polyui::MacroSixChoice> lock1Choice;
    std::unique_ptr<polyui::MacroSixChoice> lock2Choice;

    int patternIndex = 0;
    int selectedTrack = 0;
    int detailTab = 0;
    int activeLock = 0;
    int playhead = 0;
    int paintValue = -1;
    bool playing = false;
    bool recording = false;

    schlag::PatternBytes cached {};

    std::array<uint64_t, 7> stepBits {};
    std::array<uint8_t, 7> trackLength { 16, 16, 16, 16, 16, 16, 16 };
    std::array<bool, 7> mutes {};
    std::array<bool, 7> solos {};
    std::array<std::array<uint8_t, 64>, 7> velocities {};
};

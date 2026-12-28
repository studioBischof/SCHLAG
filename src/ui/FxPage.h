#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <array>
#include <atomic>
#include <functional>
#include <initializer_list>
#include <memory>
#include <utility>
#include <vector>

#include "PolyWidgets.h"
#include "SchlagLayout.h"

class SendMatrixComponent : public juce::Component
{
public:
    explicit SendMatrixComponent(juce::AudioProcessorValueTreeState& apvtsIn);

    void paint(juce::Graphics& g) override;
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;
    void mouseUp(const juce::MouseEvent& e) override;
    void mouseDoubleClick(const juce::MouseEvent& e) override;

    void refreshVoiceEngines() { repaint(); }

    // Keyboard/a11y: one focus target over the 3x6 send matrix. Arrow keys
    // select a cell, Enter/Space steps its value.
    bool activateWithKey(const juce::KeyPress& key);
    bool arrowStep(const juce::KeyPress& key);
    void resetKeyboardSelection();
    void clearKeyboardSelection();
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;

private:
    static juce::String paramId(int bus, int voice);
    bool cellAt(const juce::MouseEvent& e, int& bus, int& voice) const;
    int valueAt(int bus, int voice) const;
    void applyDrag(const juce::MouseEvent& e);
    void endGesture();

    juce::AudioProcessorValueTreeState& apvts;
    std::array<std::atomic<float>*, 18> rawValues {};
    std::array<juce::RangedAudioParameter*, 18> parameters {};
    std::vector<std::unique_ptr<juce::ParameterAttachment>> attachments;
    int activeBus = -1;
    int activeVoice = -1;
};

class FxOverlay : public juce::Component
{
public:
    FxOverlay(juce::AudioProcessorValueTreeState& apvts,
              std::function<void()> onCloseIn);

    void paint(juce::Graphics& g) override;
    void paintOverChildren(juce::Graphics& g) override;
    void refreshVoiceEngines();

private:
    static constexpr int kPageWidth = schlagui::kContentWidth;

    polyui::MacroSixSectionFrame* addCard(const juce::String& title, int x, int y,
                                          int w = 224, int h = 216,
                                          juce::Component* parent = nullptr);
    polyui::MacroSixSectionFrame* card(int index);

    void addChoice(polyui::MacroSixSectionFrame* frame, const juce::String& id,
                   const juce::String& caption, int x, int y, int w);
    polyui::MacroSixKnob* addKnob(polyui::MacroSixSectionFrame* frame,
                                  const juce::String& id,
                                  const juce::String& caption, int x, int y,
                                  int w, int h);
    void addKnobRow(polyui::MacroSixSectionFrame* frame,
                    std::initializer_list<std::pair<const char*, const char*>> row,
                    int y);
    void updateSyncUi();

    juce::AudioProcessorValueTreeState& apvts;
    std::function<void()> onClose;
    juce::Component panel;
    std::vector<std::unique_ptr<polyui::MacroSixSectionFrame>> cards;
    std::vector<std::unique_ptr<juce::Component>> controls;
    std::unique_ptr<juce::Component> ownedSendMatrix;
    std::unique_ptr<polyui::MacroSixSectionFrame> ownedMasterInserts;
    juce::Component* delayTimeControl = nullptr;
    juce::Component* delayRangeControl = nullptr;
    juce::Component* delayBeatsControl = nullptr;
    juce::Component* ringLfoRateControl = nullptr;
    juce::Component* ringBeatsControl = nullptr;
    class LfoSyncToggle* delaySyncToggle = nullptr;
    class LfoSyncToggle* ringSyncToggle = nullptr;
};

class PowerToggle : public juce::Component
{
public:
    PowerToggle(juce::AudioProcessorValueTreeState& state,
                const juce::String& paramId);

    void paint(juce::Graphics& g) override;
    void mouseDown(const juce::MouseEvent&) override;

    void toggle();
    bool activateWithKey(const juce::KeyPress& key);
    bool arrowStep(int delta);
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;

private:
    juce::AudioProcessorValueTreeState& apvts;
    juce::String paramId;
    std::unique_ptr<juce::ParameterAttachment> attachment;
    bool on = true;
};

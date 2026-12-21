#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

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
    void paint(juce::Graphics& g) override;
};

class FxOverlay : public juce::Component
{
public:
    FxOverlay(juce::AudioProcessorValueTreeState& apvts,
              std::function<void()> onCloseIn);

    void paint(juce::Graphics& g) override;
    void paintOverChildren(juce::Graphics&) override {}

private:
    static constexpr int kPageWidth = 704;

    polyui::MacroSixSectionFrame* addCard(const juce::String& title, int x, int y,
                                          int w = 224, int h = 216,
                                          juce::Component* parent = nullptr);
    polyui::MacroSixSectionFrame* card(int index);

    void addChoice(polyui::MacroSixSectionFrame* frame, const juce::String& id,
                   const juce::String& caption, int x, int y, int w);
    void addKnob(polyui::MacroSixSectionFrame* frame, const juce::String& id,
                 const juce::String& caption, int x, int y, int w, int h);
    void addKnobRow(polyui::MacroSixSectionFrame* frame,
                    std::initializer_list<std::pair<const char*, const char*>> row,
                    int y);

    juce::AudioProcessorValueTreeState& apvts;
    std::function<void()> onClose;
    juce::Component panel;
    juce::Label titleLabel;
    std::vector<std::unique_ptr<polyui::MacroSixSectionFrame>> cards;
    std::vector<std::unique_ptr<juce::Component>> controls;
    std::unique_ptr<juce::Component> ownedSendMatrix;
    std::unique_ptr<polyui::MacroSixSectionFrame> ownedMasterInserts;
};

class PowerToggle : public juce::Component
{
public:
    PowerToggle(juce::AudioProcessorValueTreeState& state,
                const juce::String& paramId);

    void paint(juce::Graphics& g) override;
    void mouseDown(const juce::MouseEvent&) override;

private:
    std::unique_ptr<juce::ParameterAttachment> attachment;
    bool on = true;
};

#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <memory>
#include <vector>

#include "PolyWidgets.h"
#include "SchlagLayout.h"

// Morph page: Kit A, Kit B and the Morph amount, each preset selectable via
// knob, dropdown and prev/next buttons.
class MorphPage : public juce::Component
{
public:
    explicit MorphPage(juce::AudioProcessorValueTreeState& state);

    void paint(juce::Graphics& g) override;

private:
    polyui::MacroSixSectionFrame* addCard(const juce::String& title, int x);
    void setupSmallButton(polyui::MacroSixPushButton& b, const juce::String& text);
    void stepPreset(const juce::String& paramId, int delta);
    void addKitCard(int index, const juce::String& title,
                    const juce::String& paramId,
                    const juce::StringArray& presets);
    void addMorphCard();

    juce::AudioProcessorValueTreeState& apvts;
    std::unique_ptr<polyui::MacroSixToggle> onToggle;
    polyui::MacroSixPushButton saveMorphButton { "SAVE MORPH AS NEW PRESET" };
    std::vector<std::unique_ptr<polyui::MacroSixSectionFrame>> cards;
    std::vector<std::unique_ptr<juce::Component>> controls;
};

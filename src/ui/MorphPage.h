#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <array>
#include <functional>
#include <memory>
#include <vector>

#include "PolyWidgets.h"
#include "SchlagLayout.h"

class SchlagController;

// Morph page: Kit A, Kit B and the Morph amount, each preset selectable via
// knob, dropdown and prev/next buttons.
class MorphPage : public juce::Component
{
public:
    explicit MorphPage(juce::AudioProcessorValueTreeState& state,
                       SchlagController* controller = nullptr,
                       std::function<void()> onPresetsChanged = {},
                       std::function<void()> onRandomPreset = {});

    void paint(juce::Graphics& g) override;
    void paintOverChildren(juce::Graphics& g) override;

    // Shown over the KIT A preset selector after a dice roll ("RANDOM") or
    // after Save Morph to Kit A ("Saved Morph Kit").
    void showKitAOverlay (const juce::String& text);
    void clearKitAOverlay();
    // Updates the voice morph knob and RANDOM toggle captions to the engines
    // currently assigned to the six voice slots.
    void refreshVoiceLabels();

private:
    polyui::MacroSixSectionFrame* addCard(const juce::String& title, int x,
                                          int y = 0);
    void setupSmallButton(polyui::MacroSixPushButton& b, const juce::String& text);
    void stepPreset(const juce::String& paramId, int delta);
    void addKitCard(int index, const juce::String& title,
                    const juce::String& paramId,
                    const juce::StringArray& presets);
    void addRandomCard();
    void addVoiceMorphCard();
    void applyRandomVoice (int voiceIndex, bool on, juce::Button* button);
    void endRandomVoiceGesture();

    juce::AudioProcessorValueTreeState& apvts;
    SchlagController* controller = nullptr;
    std::function<void()> onPresetsChanged;
    std::function<void()> onRandomPreset;
    polyui::MacroSixPushButton saveMorphButton { "SAVE MORPH TO KIT A" };
    polyui::MacroSixSectionFrame* morphCard = nullptr;
    std::vector<std::unique_ptr<polyui::MacroSixSectionFrame>> cards;
    std::vector<polyui::MacroSixSectionFrame*> highlightedCards;
    std::vector<std::unique_ptr<juce::Component>> controls;
    std::array<std::unique_ptr<juce::ParameterAttachment>, 6> voiceAttachments;
    std::array<polyui::MacroSixKnob*, 6> voiceMorphKnobs {};
    std::array<juce::Button*, 6> randomVoiceButtons {};
    std::unique_ptr<juce::ParameterAttachment> morphKitAAttachment;
    juce::Component* kitAOverlay = nullptr;
    bool randomVoiceGestureActive = false;
};

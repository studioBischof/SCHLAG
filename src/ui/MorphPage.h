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

    // Shown over the KIT A preset selector after a dice roll ("RANDOM") or
    // after Save Morph to Kit A ("Saved Morph Kit").
    void showKitAOverlay (const juce::String& text);
    void clearKitAOverlay();

private:
    polyui::MacroSixSectionFrame* addCard(const juce::String& title, int x);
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
    std::unique_ptr<polyui::MacroSixToggle> onToggle;
    polyui::MacroSixPushButton saveMorphButton { "SAVE MORPH TO KIT A" };
    std::vector<std::unique_ptr<polyui::MacroSixSectionFrame>> cards;
    std::vector<std::unique_ptr<juce::Component>> controls;
    std::array<std::unique_ptr<juce::ParameterAttachment>, 6> voiceAttachments;
    std::unique_ptr<juce::ParameterAttachment> morphKitAAttachment;
    std::unique_ptr<juce::ParameterAttachment> morphOnAttachment;
    juce::Component* kitAOverlay = nullptr;
    juce::Button* diceButton = nullptr;
    bool randomVoiceGestureActive = false;
};

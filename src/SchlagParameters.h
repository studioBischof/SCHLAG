#pragma once

// The SCHLAG APVTS parameter layout. Shared by the mockup processor
// (SCHLAGMockup) and the real plugin processor (SCHLAG), so the UI keeps
// binding to the same parameter ids.

#include <juce_audio_processors/juce_audio_processors.h>

namespace schlag
{
// Display names of the embedded preset kits for the morph dropdowns:
// "Init Kit" + schlagpreset::kKitName[0..kKitCount-1] (same order as
// PresetManager::getPresets() for the embedded kits).
juce::StringArray morphPresetNames();

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
}

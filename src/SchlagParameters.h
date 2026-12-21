#pragma once

// The SCHLAG APVTS parameter layout. Shared by the mockup processor
// (SCHLAGMockup) and the real plugin processor (SCHLAG), so the UI keeps
// binding to the same parameter ids.

#include <juce_audio_processors/juce_audio_processors.h>

namespace schlag
{
juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
}

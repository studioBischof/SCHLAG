#pragma once

// Output routing helpers. The old firmware per-voice output parameters
// p215..p220 (Stereo 1 / Stereo 2 / L1 / R1 / L2 / R2 / FX) are retired:
// SCHLAG now routes each voice in the Settings page via voiceOut1..voiceOut6
// to the main stereo mix (Stereo) or to one dedicated mono output channel
// (Ch3..Ch8). Legacy values (including Stereo 2 = 1) map to Stereo 1 = 0.

#include <juce_audio_processors/juce_audio_processors.h>

#include <cmath>

namespace schlag
{
inline bool isLegacyOutputParam (int index) noexcept
{
    return index >= 215 && index <= 220;
}

inline constexpr int legacyOutputStereo = 0;

inline int normalizedLegacyOutputValue (int) noexcept
{
    return legacyOutputStereo;
}

inline int voiceOutputChannel (int voice, bool ownChannel) noexcept
{
    // voice 0..5 -> output channel index 2..7 (Ch3..Ch8); Stereo = 0/1.
    return ownChannel ? 2 + voice : 0;
}

inline void normalizeLegacyOutputs (juce::AudioProcessorValueTreeState& apvts)
{
    for (int index = 215; index <= 220; ++index)
    {
        auto* param = apvts.getParameter ("p" + juce::String (index));
        if (param == nullptr)
            continue;
        const float target = param->convertTo0to1 ((float) legacyOutputStereo);
        if (std::abs (param->getValue() - target) > 1e-6f)
            param->setValueNotifyingHost (target);
    }
}
} // namespace schlag

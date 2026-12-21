#pragma once

// Morph helpers: the firmware's kit interpolation (presetManager.c interpolate,
// LXR-02 src/lib.rs morph_value) and the embedded kit lookup. Header-only so
// the mockup, the plugin processor and PresetManager share the same logic.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>

#include <juce_audio_processors/juce_audio_processors.h>

#include "PresetData.h"
#include "SchlagData.h"
#include "VoiceGroups.h"

namespace schlag
{
// a towards b by x/256, rounded up from 0x7f (exact firmware / Rust port).
inline uint8_t morphValue (uint8_t a, uint8_t b, uint8_t x)
{
    const int fixed = (int) a * 256 + ((int) b - (int) a) * (int) x;
    const int result = fixed / 256;
    const int frac = fixed & 0xff;
    return (uint8_t) (frac < 0x7f ? result : result + 1);
}

// Morph percent 0..100 -> 0..255 (clamped).
inline int morphAmount255 (int morphPercent)
{
    const int p = std::clamp (morphPercent, 0, 100);
    return (p * 255 + 50) / 100;
}

// Embedded preset kit data: 0 = Init Kit, 1..kKitCount = kKitData entries
// (same order as PresetManager::getPresets() for the embedded kits).
inline const uint8_t* embeddedPresetKitData (int presetIndex)
{
    if (presetIndex == 0)
        return schlagpreset::kInitKit;
    if (presetIndex >= 1 && presetIndex <= schlagpreset::kKitCount)
        return schlagpreset::kKitData
               + (size_t) (presetIndex - 1) * (size_t) schlagpreset::kKitSize;
    return nullptr;
}

// Parameters the morph moves: not the modulation destinations, not the LFO
// params (161..166) and not the mod amounts (215..220), like LXR-02 lib.rs.
inline bool morphsParam (const MockParamDef& p)
{
    return p.kind != 3
           && ! (p.index >= 161 && p.index <= 166)
           && ! (p.index >= 215 && p.index <= 220);
}

// Effective voice selection mask: all OFF (0) means "all voices" like all ON
// (0x3f), so morph never silently becomes a no-op.
inline uint8_t effectiveMorphVoiceMask (uint8_t voiceMask)
{
    return (voiceMask == 0 || voiceMask == 0x3f) ? (uint8_t) 0x3f : voiceMask;
}

// Engine value for one kit parameter: base (kit A / current value) towards the
// kit B value at morphPercent. kitB == nullptr / morphPercent <= 0 / not
// morphed -> base unchanged. voiceMask selects which voices morph (bit v =
// voice v, default 0x3f = all: previous behaviour, including non-voice
// parameters like p114 master sample rate); with a partial mask only
// parameters of selected voices morph. voiceMask == 0 is treated like 0x3f.
inline int morphedEngineValue (int baseEngine, const MockParamDef& p,
                               const uint8_t* kitB, int morphPercent,
                               uint8_t voiceMask = 0x3f)
{
    if (kitB == nullptr || morphPercent <= 0 || ! morphsParam (p))
        return baseEngine;
    const uint8_t mask = effectiveMorphVoiceMask (voiceMask);
    if (mask != 0x3f)
    {
        const int voice = voiceOfParam (p.index);
        if (voice < 0 || (mask & (1u << voice)) == 0)
            return baseEngine;
    }
    if (p.index < 0 || p.index >= schlagpreset::kKitSize)
        return baseEngine;

    int target = (int) kitB[p.index];
    if (p.kind == 3 && target >= (int) p.choices.size())
        target = 0; // invalid modulation destination -> off, like applyKit
    target = std::clamp (target, p.minValue, p.maxValue);

    const uint8_t a = (uint8_t) std::clamp (baseEngine, 0, 127);
    const uint8_t b = (uint8_t) std::clamp (target, 0, 127);
    return (int) morphValue (a, b, (uint8_t) morphAmount255 (morphPercent));
}

// "Save Morph to Kit A": bake the currently heard morph (Kit A -> Kit B at
// the Morph amount, respecting the selected voices) into the base p<idx>
// parameters (Kit A), reset the morph amount and switch Morph off.
inline void bakeMorphIntoKitA (juce::AudioProcessorValueTreeState& apvts)
{
    const auto* morphOnValue = apvts.getRawParameterValue ("morphOn");
    const auto* morphValue = apvts.getRawParameterValue ("morph");
    const bool morphOn = morphOnValue != nullptr && morphOnValue->load() > 0.5f;
    const int morphPercent = morphValue != nullptr
                                 ? (int) std::lround ((double) morphValue->load())
                                 : 0;

    const uint8_t* kitB = nullptr;
    if (morphOn && morphPercent > 0)
        if (const auto* kitBValue = apvts.getRawParameterValue ("morphKitB"))
            kitB = embeddedPresetKitData ((int) std::lround ((double) kitBValue->load()));

    if (morphOn && morphPercent > 0 && kitB != nullptr)
    {
        uint8_t voiceMask = 0;
        for (int i = 0; i < 6; ++i)
            if (const auto* v = apvts.getRawParameterValue ("morphVoice" + juce::String (i + 1)))
                if (v->load() > 0.5f)
                    voiceMask |= (uint8_t) (1u << i);
        voiceMask = effectiveMorphVoiceMask (voiceMask);

        for (const auto& p : mockParams())
        {
            const auto id = "p" + juce::String (p.index);
            const auto* raw = apvts.getRawParameterValue (id);
            if (raw == nullptr)
                continue;
            const int offset = (p.kind == 1) ? p.offset : 0;
            const int base = juce::jlimit (0, 127, (int) std::lround ((double) raw->load()) + offset);
            const int v = morphedEngineValue (base, p, kitB, morphPercent, voiceMask);
            if (v == base)
                continue;
            if (auto* param = apvts.getParameter (id))
                param->setValueNotifyingHost (param->convertTo0to1 ((float) (v - offset)));
        }
    }

    if (auto* morphParam = apvts.getParameter ("morph"))
        morphParam->setValueNotifyingHost (morphParam->convertTo0to1 (0.0f));
    if (auto* morphOnParam = apvts.getParameter ("morphOn"))
        morphOnParam->setValueNotifyingHost (morphOnParam->convertTo0to1 (0.0f));
}
} // namespace schlag

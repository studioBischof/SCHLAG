#pragma once

// Morph helpers: the firmware's kit interpolation (presetManager.c interpolate,
// LXR-02 src/lib.rs morph_value) and the embedded kit lookup. Header-only so
// the mockup, the plugin processor and PresetManager share the same logic.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>

#include <juce_audio_processors/juce_audio_processors.h>

#include "PresetData.h"
#include "SchlagData.h"
#include "VoiceGroups.h"

namespace schlag
{
// Own morph target of a preset (Catalyst Edition: parameters2[] block in
// .ALL/.PRF v4/5). Stored as APVTS state property "morphTarget" (base64 of
// 220 parameter bytes), so presets/host state round-trip it automatically.
inline constexpr int kMorphTargetSize = 220;

inline juce::String encodeMorphTarget (const uint8_t* params)
{
    juce::MemoryBlock block (params, (size_t) kMorphTargetSize);
    return block.toBase64Encoding();
}

inline bool decodeMorphTarget (const juce::String& text,
                               std::array<uint8_t, kMorphTargetSize>& out)
{
    juce::MemoryBlock block;
    if (text.isEmpty() || ! block.fromBase64Encoding (text.toStdString()))
        return false;
    if (block.getSize() != (size_t) kMorphTargetSize)
        return false;
    std::memcpy (out.data(), block.getData(), out.size());
    return true;
}

inline bool presetMorphTarget (const juce::ValueTree& state,
                               std::array<uint8_t, kMorphTargetSize>& out)
{
    if (! state.isValid())
        return false;
    return decodeMorphTarget (state.getProperty ("morphTarget").toString(), out);
}

inline void setPresetMorphTarget (juce::ValueTree& state, const uint8_t* params)
{
    if (! state.isValid())
        return;
    if (params == nullptr)
        state.removeProperty ("morphTarget", nullptr);
    else
        state.setProperty ("morphTarget", encodeMorphTarget (params), nullptr);
}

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

// Per-voice morph setup: every voice morphs towards embedded Kit B. The
// voiceMorphN parameters are the per-voice amounts (0..100 %); the Morph
// page's Master knob moves all six together, individual knobs can deviate.
// Non-voice/shared parameters follow the global `morph` amount.
struct MorphContext
{
    const uint8_t* kitB = nullptr;          // embedded Kit B (may be null)
    const uint8_t* presetTarget = nullptr;  // optional preset target (API only)
    std::array<uint8_t, 6> targetPreset {}; // 1 = presetTarget, 0 = Kit B
    std::array<uint8_t, 6> voiceAmount {};  // 0..255 per voice
    uint8_t globalAmount = 0;               // 0..255 for shared params
    uint8_t voiceMask = 0x3f;               // bit v = voice morphs (always all)
};

// True when any voice or shared parameter actually morphs.
inline bool morphContextActive (const MorphContext& ctx)
{
    if (ctx.kitB == nullptr && ctx.presetTarget == nullptr)
        return false;
    if (ctx.globalAmount > 0)
        return true;
    for (const auto amount : ctx.voiceAmount)
        if (amount > 0)
            return true;
    return false;
}

// Engine value for one kit parameter using the per-voice morph setup.
inline int morphContextValue (int baseEngine, const MockParamDef& p,
                              const MorphContext& ctx)
{
    if (! morphsParam (p) || p.index < 0 || p.index >= schlagpreset::kKitSize)
        return baseEngine;

    const uint8_t* target = nullptr;
    int amount = 0;
    const int voice = voiceOfParam (p.index);
    if (voice >= 0)
    {
        if ((ctx.voiceMask & (1u << voice)) == 0)
            return baseEngine;
        target = (ctx.targetPreset[(size_t) voice] != 0 && ctx.presetTarget != nullptr)
                     ? ctx.presetTarget
                     : ctx.kitB;
        amount = (int) ctx.voiceAmount[(size_t) voice];
    }
    else
    {
        target = ctx.presetTarget != nullptr ? ctx.presetTarget : ctx.kitB;
        amount = (int) ctx.globalAmount;
    }
    if (target == nullptr || amount <= 0)
        return baseEngine;

    int targetValue = (int) target[p.index];
    if (p.kind == 3 && targetValue >= (int) p.choices.size())
        targetValue = 0;
    targetValue = std::clamp (targetValue, p.minValue, p.maxValue);

    const uint8_t a = (uint8_t) std::clamp (baseEngine, 0, 127);
    const uint8_t b = (uint8_t) std::clamp (targetValue, 0, 127);
    return (int) morphValue (a, b, (uint8_t) std::clamp (amount, 0, 255));
}

// Builds the morph setup from the APVTS parameters. voiceDepthRaw optionally
// overrides the per-voice amount (0..127 raw, e.g. engine step locks on the
// voice morph parameters); otherwise the voiceMorphN parameters (0..100 %)
// are used. morphVoiceN only selects voices for the "I feel lucky" dice and
// no longer filters morphing.
inline MorphContext morphContextFromApvts (juce::AudioProcessorValueTreeState& apvts,
                                           const std::array<int, 6>* voiceDepthRaw = nullptr)
{
    MorphContext ctx;
    auto raw = [&apvts] (const juce::String& id) -> float
    {
        const auto* v = apvts.getRawParameterValue (id);
        return v != nullptr ? v->load() : 0.0f;
    };

    const bool morphOn = raw ("morphOn") > 0.5f;
    if (! morphOn)
        return ctx;

    ctx.kitB = embeddedPresetKitData ((int) std::lround ((double) raw ("morphKitB")));

    const int morphPercent = (int) std::lround ((double) raw ("morph"));
    ctx.globalAmount = (uint8_t) morphAmount255 (morphPercent);
    for (int i = 0; i < 6; ++i)
    {
        const int depthRaw = voiceDepthRaw != nullptr
                                 ? std::clamp ((*voiceDepthRaw)[(size_t) i], 0, 127)
                                 : std::clamp (
                                       (int) std::lround ((double) raw ("voiceMorph" + juce::String (i + 1)) * 127.0 / 100.0),
                                       0, 127);
        ctx.voiceAmount[(size_t) i] =
            (uint8_t) std::clamp ((depthRaw * 255 + 63) / 127, 0, 255);
        // Voice morph always targets the selected embedded Kit B.
        ctx.targetPreset[(size_t) i] = 0;
    }
    ctx.voiceMask = 0x3f;
    return ctx;
}

// Resets the Morph page amounts to their fresh start (Master and all voice
// amounts to 0); optionally switches morphOn off as well.
inline void resetMorphAmounts (juce::AudioProcessorValueTreeState& apvts,
                               bool switchOff)
{
    if (auto* morphParam = apvts.getParameter ("morph"))
        morphParam->setValueNotifyingHost (morphParam->convertTo0to1 (0.0f));
    for (int i = 1; i <= 6; ++i)
        if (auto* voiceParam = apvts.getParameter ("voiceMorph" + juce::String (i)))
            voiceParam->setValueNotifyingHost (voiceParam->convertTo0to1 (0.0f));
    if (switchOff)
        if (auto* morphOnParam = apvts.getParameter ("morphOn"))
            morphOnParam->setValueNotifyingHost (morphOnParam->convertTo0to1 (0.0f));
}

// "Save Morph to Kit A": bake the currently heard morph (Kit A -> Kit B at
// the per-voice/global Morph amounts) into the base p<idx> parameters (Kit A),
// reset all Morph amounts to 0 and switch Morph off.
inline void bakeMorphIntoKitA (juce::AudioProcessorValueTreeState& apvts)
{
    const auto ctx = morphContextFromApvts (apvts);
    if (morphContextActive (ctx))
    {
        for (const auto& p : mockParams())
        {
            const auto id = "p" + juce::String (p.index);
            const auto* raw = apvts.getRawParameterValue (id);
            if (raw == nullptr)
                continue;
            const int offset = (p.kind == 1) ? p.offset : 0;
            const int base = juce::jlimit (0, 127, (int) std::lround ((double) raw->load()) + offset);
            const int v = morphContextValue (base, p, ctx);
            if (v == base)
                continue;
            if (auto* param = apvts.getParameter (id))
                param->setValueNotifyingHost (param->convertTo0to1 ((float) (v - offset)));
        }
    }

    resetMorphAmounts (apvts, true);
}
} // namespace schlag

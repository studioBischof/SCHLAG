#pragma once

// Per-slot voice engines (OpenElixir/Clarke-style): each of the six voice
// slots can run one of four engines (drum, snare, cymbal, hi-hat). The engine
// value is stored per kit in the APVTS (voiceEngine1..6, so presets and host
// state save it automatically). Engine-specific parameters live in seven
// "roles" per slot: stock engines use the slot's original p<role> parameters,
// non-stock engines use compact alternate parameters (voiceRole...), which
// are mapped onto the slot's engine role parameters on the audio thread.

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <cmath>
#include <vector>

#include "SchlagData.h"

namespace schlag
{
inline constexpr int kNumVoiceEngines = 4;

enum VoiceEngine
{
    voiceEngineDrum = 0,
    voiceEngineSnare = 1,
    voiceEngineCymbal = 2,
    voiceEngineHiHat = 3,
};

enum class VoiceRoleKind
{
    None,
    Wave,       // waveform choice (0..253)
    Continuous, // 0..127 integer
    Mode,       // FM / Mix (drum role 6)
};

inline int stockVoiceEngine (int slot)
{
    switch (slot)
    {
        case 3: return voiceEngineSnare;
        case 4: return voiceEngineCymbal;
        case 5: return voiceEngineHiHat;
        default: return voiceEngineDrum;
    }
}

inline int voiceEngineTemplateSlot (int engine)
{
    switch (engine)
    {
        case voiceEngineSnare: return 3;
        case voiceEngineCymbal: return 4;
        case voiceEngineHiHat: return 5;
        default: return 0;
    }
}

inline const char* voiceEngineName (int engine)
{
    switch (engine)
    {
        case voiceEngineSnare: return "Snare";
        case voiceEngineCymbal: return "Cymbal";
        case voiceEngineHiHat: return "Hi-Hat";
        default: return "Drum";
    }
}

inline const char* voiceEngineChoices()
{
    return "Drum|Snare|Cymbal|Hi-Hat";
}

inline const char* voiceEngineShortName (int engine)
{
    switch (engine)
    {
        case voiceEngineSnare: return "SNR";
        case voiceEngineCymbal: return "CYM";
        case voiceEngineHiHat: return "HAT";
        default: return "DRM";
    }
}

// Mixer caption: stock slots keep their numbered labels (DR1/DR2/DR3), a
// reassigned slot shows the assigned engine's short name.
inline const char* voiceEngineMixerCaption (int slot, int engine)
{
    if (engine == stockVoiceEngine (slot))
    {
        static const char* const stock[6] = { "DR1", "DR2", "DR3",
                                              "SNR", "CYM", "HAT" };
        return stock[juce::jlimit (0, 5, slot)];
    }
    return voiceEngineShortName (engine);
}

// Compact labels for the Morph page (voice morph knobs and RANDOM toggles).
inline const char* voiceEngineMorphLabel (int slot, int engine)
{
    return voiceEngineMixerCaption (slot, engine);
}

// Two-character labels for the FX sends matrix columns.
inline const char* voiceEngineSendLabel (int slot, int engine)
{
    if (engine == stockVoiceEngine (slot))
    {
        static const char* const stock[6] = { "D1", "D2", "D3", "SN", "CY", "HH" };
        return stock[juce::jlimit (0, 5, slot)];
    }
    switch (engine)
    {
        case voiceEngineSnare: return "SN";
        case voiceEngineCymbal: return "CY";
        case voiceEngineHiHat: return "HH";
        default: return "DR";
    }
}

// Sequencer lane labels for tracks 0..5 (one per voice slot).
inline const char* voiceEngineLaneCaption (int slot, int engine)
{
    if (engine == stockVoiceEngine (slot))
    {
        static const char* const stock[6] = { "DRUM1", "DRUM2", "DRUM3",
                                              "SNARE", "CYM", "CL HH" };
        return stock[juce::jlimit (0, 5, slot)];
    }
    switch (engine)
    {
        case voiceEngineSnare: return "SNARE";
        case voiceEngineCymbal: return "CYM";
        case voiceEngineHiHat: return "HIHAT";
        default: return "DRUM";
    }
}

inline const char* voiceEngineTabTitle (int slot, int engine)
{
    if (engine == stockVoiceEngine (slot))
    {
        static const char* const stock[6] = { "DRUM 1", "DRUM 2", "DRUM 3",
                                              "SNARE", "CYMBAL", "HIHAT" };
        return stock[juce::jlimit (0, 5, slot)];
    }
    switch (engine)
    {
        case voiceEngineSnare: return "SNARE";
        case voiceEngineCymbal: return "CYMBAL";
        case voiceEngineHiHat: return "HIHAT";
        default: return "DRUM";
    }
}

inline juce::String voiceEngineParamId (int slot)
{
    return "voiceEngine" + juce::String (slot + 1);
}

inline juce::String voiceRoleWaveId (int slot, int role)
{
    return "voiceRole" + juce::String (slot + 1) + "Wave" + juce::String (role);
}

inline juce::String voiceRoleIntId (int slot, int role)
{
    return "voiceRole" + juce::String (slot + 1) + "Int" + juce::String (role);
}

inline juce::String voiceRoleModeId (int slot)
{
    return "voiceRole" + juce::String (slot + 1) + "Mode6";
}

// Seven engine-specific role parameters per slot (same table as the engine's
// slot_rolePar and OpenElixir's kit format).
inline constexpr std::array<std::array<int, 7>, 6> kVoiceSlotRoleParams { {
    { 20, 70, 74, 78, 82, 83, 134 },
    { 21, 71, 75, 79, 84, 85, 135 },
    { 22, 72, 76, 80, 86, 87, 136 },
    { 223, 73, 77, 81, 28, 27, 68 },
    { 23, 24, 30, 32, 31, 29, 69 },
    { 25, 26, 34, 36, 35, 33, 224 },
} };

inline int slotRoleParamIndex (int slot, int role)
{
    return kVoiceSlotRoleParams[(size_t) juce::jlimit (0, 5, slot)]
                               [(size_t) juce::jlimit (0, 6, role)];
}

inline VoiceRoleKind voiceRoleKind (int engine, int role)
{
    switch (engine)
    {
        case voiceEngineDrum:
            if (role == 0) return VoiceRoleKind::Wave;
            if (role == 6) return VoiceRoleKind::Mode;
            return VoiceRoleKind::Continuous;
        case voiceEngineSnare:
            if (role == 0) return VoiceRoleKind::None;
            return VoiceRoleKind::Continuous;
        case voiceEngineCymbal:
            if (role <= 1) return VoiceRoleKind::Wave;
            return VoiceRoleKind::Continuous;
        case voiceEngineHiHat:
            if (role <= 1) return VoiceRoleKind::Wave;
            if (role == 6) return VoiceRoleKind::None;
            return VoiceRoleKind::Continuous;
        default:
            return VoiceRoleKind::None;
    }
}

inline juce::String voiceRoleParamId (int slot, int engine, int role)
{
    if (engine == stockVoiceEngine (slot))
        return "p" + juce::String (slotRoleParamIndex (slot, role));
    switch (voiceRoleKind (engine, role))
    {
        case VoiceRoleKind::Wave: return voiceRoleWaveId (slot, role);
        case VoiceRoleKind::Continuous: return voiceRoleIntId (slot, role);
        case VoiceRoleKind::Mode: return voiceRoleModeId (slot);
        default: return {};
    }
}

inline const MockParamDef* findMockParamDefByIndex (int index)
{
    for (const auto& def : mockParams())
        if (def.index == index)
            return &def;
    return nullptr;
}

// Raw engine default (0..127 or choice index) of one role for an engine.
inline int voiceRoleDefaultRaw (int engine, int role)
{
    if (voiceRoleKind (engine, role) == VoiceRoleKind::None)
        return 0;
    const int stockSlot = voiceEngineTemplateSlot (engine);
    const int p = slotRoleParamIndex (stockSlot, role);
    const auto* def = findMockParamDefByIndex (p);
    return def != nullptr ? def->initValue : 0;
}

// Parameter groups whose entries share the same function in every slot (index
// by slot 0..5). Used to copy common sound defaults from an engine's stock
// slot to another slot and to map voice parameters between slots.
inline const std::vector<std::array<int, 6>>& commonSlotParamFamilies()
{
    static const std::vector<std::array<int, 6>> families = {
        { 1, 2, 3, 4, 6, 7 },           // osc wave
        { 8, 10, 12, 14, 16, 18 },      // coarse
        { 9, 11, 13, 15, 17, 19 },      // fine
        { 37, 38, 39, 40, 41, 42 },     // filter freq
        { 43, 44, 45, 46, 47, 48 },     // resonance
        { 49, 51, 53, 55, 57, 59 },     // amp attack
        { 50, 52, 54, 56, 58, 60 },     // amp decay A
        { 62, 63, 64, 65, 66, 67 },     // amp slope
        { 88, 89, 90, 91, 92, 93 },     // volume
        { 94, 95, 96, 99, 100, 101 },   // pan
        { 102, 103, 104, 105, 106, 107 }, // drive
        { 108, 109, 110, 111, 112, 113 }, // sample rate
        { 115, 116, 117, 118, 119, 120 }, // LFO freq
        { 121, 122, 123, 124, 125, 126 }, // LFO amount
        { 128, 129, 130, 131, 132, 133 }, // filter drive
        { 137, 138, 139, 140, 141, 142 }, // velocity to volume
        { 143, 144, 145, 146, 147, 148 }, // velocity mod amount
        { 149, 150, 151, 152, 153, 154 }, // velocity destination
        { 155, 156, 157, 158, 159, 160 }, // LFO wave
        { 161, 162, 163, 164, 165, 166 }, // LFO voice
        { 167, 168, 169, 170, 171, 172 }, // LFO destination
        { 173, 174, 175, 176, 177, 178 }, // LFO retrigger
        { 179, 180, 181, 182, 183, 184 }, // LFO sync
        { 185, 186, 187, 188, 189, 190 }, // LFO phase
        { 191, 192, 193, 194, 195, 196 }, // filter type
        { 197, 198, 199, 200, 201, 202 }, // transient volume
        { 203, 204, 205, 206, 207, 208 }, // transient wave
        { 209, 210, 211, 212, 213, 214 }, // transient freq
        { 215, 216, 217, 218, 219, 220 }, // legacy output
        { 228, 229, 230, 231, 232, 233 }, // PWM
        { 273, 274, 275, 276, 277, 278 }, // MIDI channel
        { 294, 295, 296, 297, 298, 299 }, // MIDI note
    };
    return families;
}

// Role index (0..6) of one of the slot's stock role parameters, or -1.
inline int roleOfSlotParam (int slot, int paramIndex)
{
    for (int role = 0; role < 7; ++role)
        if (slotRoleParamIndex (slot, role) == paramIndex)
            return role;
    return -1;
}

// Slot owning a stock role parameter index, or -1.
inline int roleOwnerSlotOfParam (int paramIndex)
{
    for (int slot = 0; slot < 6; ++slot)
        if (roleOfSlotParam (slot, paramIndex) >= 0)
            return slot;
    return -1;
}

inline void setApvtsParamRaw (juce::AudioProcessorValueTreeState& apvts,
                              int index, int rawEngineValue)
{
    const juce::String id = "p" + juce::String (index);
    auto* param = apvts.getParameter (id);
    if (param == nullptr)
        return;
    const auto* def = findMockParamDefByIndex (index);
    const int offset = (def != nullptr && def->kind == 1) ? def->offset : 0;
    const int stored = (def != nullptr && def->kind == 3)
                           ? juce::jlimit (0, juce::jmax (0, (int) def->choices.size() - 1),
                                           rawEngineValue)
                           : rawEngineValue - offset;
    param->setValueNotifyingHost (param->convertTo0to1 ((float) stored));
}

// Resets all sound parameters of a slot to the defaults of the new engine.
// Role parameters use the slot's stock p parameters for a stock engine and
// the compact alternate parameters for a non-stock engine.
inline void resetVoiceSlotToEngineDefaults (juce::AudioProcessorValueTreeState& apvts,
                                            int slot, int engine)
{
    if (slot < 0 || slot >= 6 || engine < 0 || engine >= kNumVoiceEngines)
        return;
    const int templateSlot = voiceEngineTemplateSlot (engine);

    for (const auto& family : commonSlotParamFamilies())
    {
        const int source = family[(size_t) templateSlot];
        const int target = family[(size_t) slot];
        const auto* def = findMockParamDefByIndex (source);
        if (def == nullptr)
            continue;
        setApvtsParamRaw (apvts, target, def->initValue);
    }
    // Slot 6 open decay (p61) only exists for the hi-hat stock slot; other
    // engines use their decay A there.
    if (slot == 5)
    {
        const int source = (engine == voiceEngineHiHat) ? 61 : 50;
        // Use the template slot's decay A for non-hi-hat engines.
        const int decaySource = (engine == voiceEngineHiHat)
                                    ? 61
                                    : commonSlotParamFamilies()[6][(size_t) templateSlot];
        juce::ignoreUnused (source);
        if (const auto* def = findMockParamDefByIndex (decaySource))
            setApvtsParamRaw (apvts, 61, def->initValue);
    }

    for (int role = 0; role < 7; ++role)
    {
        const auto kind = voiceRoleKind (engine, role);
        const int raw = voiceRoleDefaultRaw (engine, role);
        if (engine == stockVoiceEngine (slot))
        {
            setApvtsParamRaw (apvts, slotRoleParamIndex (slot, role), raw);
            continue;
        }
        if (kind == VoiceRoleKind::None)
            continue;
        const juce::String id = voiceRoleParamId (slot, engine, role);
        if (auto* p = apvts.getParameter (id))
            p->setValueNotifyingHost (p->convertTo0to1 ((float) raw));
    }
}

// Convenience for UI: current engine of a slot from the APVTS.
inline int voiceEngineForSlot (const juce::AudioProcessorValueTreeState& apvts, int slot)
{
    if (const auto* raw = apvts.getRawParameterValue (voiceEngineParamId (slot)))
        return juce::jlimit (0, kNumVoiceEngines - 1,
                             (int) std::lround ((double) raw->load()));
    return stockVoiceEngine (slot);
}

// Reads all six engine assignments from the APVTS.
inline std::array<int, 6> voiceEnginesFromApvts (
    const juce::AudioProcessorValueTreeState& apvts)
{
    std::array<int, 6> engines {};
    for (int slot = 0; slot < 6; ++slot)
        engines[(size_t) slot] = voiceEngineForSlot (apvts, slot);
    return engines;
}

// Sequencer lane caption for all seven tracks. Track 6 is the open/second
// trigger of slot 5: "OP HH" while slot 5 runs the hi-hat engine, otherwise a
// short second-trigger label of that slot's engine.
inline juce::String voiceEngineTrackCaption (int track,
                                             const std::array<int, 6>& engines)
{
    if (track >= 0 && track < 6)
        return voiceEngineLaneCaption (track, engines[(size_t) track]);
    if (track == 6)
    {
        const int engine = engines[5];
        if (engine == voiceEngineHiHat)
            return "OP HH";
        return juce::String (voiceEngineShortName (engine)) + " 2";
    }
    return {};
}

// True when the parameter is one of the slot's stock role parameters.
inline bool isStockRoleParamOfSlot (int slot, int paramIndex)
{
    return roleOfSlotParam (slot, paramIndex) >= 0;
}

inline int readVoiceRoleRaw (juce::AudioProcessorValueTreeState& apvts,
                             int slot, int engine, int role)
{
    if (voiceRoleKind (engine, role) == VoiceRoleKind::None)
        return 0;
    if (engine == stockVoiceEngine (slot))
    {
        const int index = slotRoleParamIndex (slot, role);
        const auto* raw = apvts.getRawParameterValue ("p" + juce::String (index));
        const auto* def = findMockParamDefByIndex (index);
        if (raw == nullptr)
            return 0;
        const int offset = (def != nullptr && def->kind == 1) ? def->offset : 0;
        return juce::jlimit (0, 127, (int) std::lround ((double) raw->load()) + offset);
    }
    const auto id = voiceRoleParamId (slot, engine, role);
    const auto* raw = apvts.getRawParameterValue (id);
    if (raw == nullptr)
        return 0;
    const int maxValue = voiceRoleKind (engine, role) == VoiceRoleKind::Wave ? 253
                           : (voiceRoleKind (engine, role) == VoiceRoleKind::Mode ? 1 : 127);
    return juce::jlimit (0, maxValue, (int) std::lround ((double) raw->load()));
}

inline void writeVoiceRoleRaw (juce::AudioProcessorValueTreeState& apvts,
                               int slot, int engine, int role, int raw)
{
    if (voiceRoleKind (engine, role) == VoiceRoleKind::None)
        return;
    if (engine == stockVoiceEngine (slot))
    {
        setApvtsParamRaw (apvts, slotRoleParamIndex (slot, role), raw);
        return;
    }
    const auto id = voiceRoleParamId (slot, engine, role);
    if (auto* param = apvts.getParameter (id))
        param->setValueNotifyingHost (param->convertTo0to1 ((float) raw));
}

inline void resetVoiceEngineChoicesToStock (juce::AudioProcessorValueTreeState& apvts)
{
    for (int slot = 0; slot < 6; ++slot)
        if (auto* param = apvts.getParameter (voiceEngineParamId (slot)))
            param->setValueNotifyingHost (param->convertTo0to1 (
                (float) stockVoiceEngine (slot)));
}

inline bool stateHasVoiceEngineChoices (const juce::ValueTree& paramsTree)
{
    if (! paramsTree.isValid())
        return false;
    for (int c = 0; c < paramsTree.getNumChildren(); ++c)
        if (paramsTree.getChild (c).getProperty ("id").toString() == "voiceEngine1")
            return true;
    return false;
}

// Adds one sample-ref candidate id to a list when it is an alternate role wave.
inline bool isVoiceRoleWaveParamId (const juce::String& id)
{
    return id.startsWith ("voiceRole") && id.contains ("Wave");
}
} // namespace schlag

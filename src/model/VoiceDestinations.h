#pragma once

// Engine-aware presentation of the per-voice modulation/lock destinations.
//
// The firmware keeps one fixed modTargets / lock-target table (indexed by
// firmware parameter number). Per-slot voice engines reuse the same slot
// parameter addresses for their seven roles, so the parameter mapping stays
// unchanged while the visible labels and menu grouping depend on the engine
// currently assigned to each slot.

#include <array>
#include <cmath>
#include <vector>

#include "LockTargets.h"
#include "SchlagData.h"
#include "VoiceEngines.h"

namespace schlag
{
using juce::String;

struct VoiceDestinationEntry
{
    juce::String section;
    juce::String label;
    int param = -1;
    const char* compactLabel = nullptr;
};

inline const char* voiceRoleCompactLabel (int engine, int role)
{
    switch (engine)
    {
        case voiceEngineDrum:
            switch (role)
            {
                case 0: return "FMWav";
                case 1: return "P.Dec";
                case 2: return "P.Amt";
                case 3: return "P.Slp";
                case 4: return "FMAmt";
                case 5: return "FMFrq";
                case 6: return "FMMod";
                default: return nullptr;
            }
        case voiceEngineSnare:
            switch (role)
            {
                case 1: return "P.Dec";
                case 2: return "P.Amt";
                case 3: return "P.Slp";
                case 4: return "N.Mix";
                case 5: return "N.Frq";
                case 6: return "Rept";
                default: return nullptr;
            }
        case voiceEngineCymbal:
            switch (role)
            {
                case 0: return "O1Wav";
                case 1: return "O2Wav";
                case 2: return "Freq2";
                case 3: return "Gain2";
                case 4: return "Gain1";
                case 5: return "Freq1";
                case 6: return "Rept";
                default: return nullptr;
            }
        case voiceEngineHiHat:
            switch (role)
            {
                case 0: return "O1Wav";
                case 1: return "O2Wav";
                case 2: return "Freq2";
                case 3: return "Gain2";
                case 4: return "Gain1";
                case 5: return "Freq1";
                default: return nullptr;
            }
        default:
            return nullptr;
    }
}

// ---- modTargets (LFO / velocity destination choice parameters) ------------

// Hardware table indices 0..228 are unchanged. Two SCHLAG engine-role targets
// are appended at indices 229/230 so every engine role of every slot can be
// modulated (slot 4 role 0 = PAR_UNUSED_3, slot 6 role 6 = PAR_UNUSED_4).
inline constexpr int kModTargetChoiceCount = 231;
inline constexpr int kSlot4Role0Choice = 229;
inline constexpr int kSlot6Role6Choice = 230;

inline int destinationBlockStart (int slot)
{
    static const int starts[6] = { 2, 40, 78, 116, 153, 191 };
    return starts[(size_t) juce::jlimit (0, 5, slot)];
}

inline int destinationBlockCount (int slot)
{
    static const int counts[6] = { 38, 38, 38, 37, 38, 38 };
    return counts[(size_t) juce::jlimit (0, 5, slot)];
}

inline int modTargetParamAtPosition (int slot, int pos)
{
    if (slot < 0 || slot > 5)
        return -1;
    if (slot <= 2)
    {
        const int s = slot;
        switch (pos)
        {
            case 0:  return 8 + 2 * s;
            case 1:  return 9 + 2 * s;
            case 2:  return 1 + s;
            case 3:  return 228 + s;
            case 4:  return 49 + 2 * s;
            case 5:  return 50 + 2 * s;
            case 6:  return 62 + s;
            case 7:  return 70 + s;
            case 8:  return 78 + s;
            case 9:  return 74 + s;
            case 10: return 149 + s;
            case 11: return 143 + s;
            case 12: return 137 + s;
            case 13: return 82 + 2 * s;
            case 14: return 83 + 2 * s;
            case 15: return 20 + s;
            case 16: return 134 + s;
            case 17: return 203 + s;
            case 18: return 197 + s;
            case 19: return 209 + s;
            case 20: return 37 + s;
            case 21: return 43 + s;
            case 22: return 191 + s;
            case 23: return 128 + s;
            case 24: return 115 + s;
            case 25: return 179 + s;
            case 26: return 121 + s;
            case 27: return 155 + s;
            case 28: return 173 + s;
            case 29: return 185 + s;
            case 30: return 88 + s;
            case 31: return 94 + s;
            case 32: return 108 + s;
            case 33: return 102 + s;
            case 34: return 238;
            case 35: return 239;
            case 36: return 240;
            case 37: return 241;
            default: return -1;
        }
    }
    static const int snare[37] = {
        14, 15, 27, 28, 4, 231, 55, 56, 68, 65, 73, 81, 77,
        152, 146, 140, 206, 200, 212, 40, 46, 194, 131,
        118, 182, 124, 158, 176, 188, 91, 99, 111, 105,
        238, 239, 240, 241
    };
    static const int cymbal[38] = {
        16, 17, 6, 232, 57, 58, 69, 66, 153, 147, 141,
        29, 30, 31, 32, 23, 24, 207, 201, 213, 41, 47, 195, 132,
        119, 183, 125, 159, 177, 189, 92, 100, 112, 106,
        238, 239, 240, 241
    };
    static const int hihat[38] = {
        18, 19, 7, 233, 59, 60, 61, 67, 154, 148, 142,
        33, 34, 35, 36, 25, 26, 208, 202, 214, 42, 48, 196, 133,
        120, 184, 126, 160, 178, 190, 93, 101, 113, 107,
        238, 239, 240, 241
    };
    const int* table = slot == 3 ? snare : (slot == 4 ? cymbal : hihat);
    const int count = destinationBlockCount (slot);
    return pos >= 0 && pos < count ? table[pos] : -1;
}

inline int modTargetChoiceForParam (int slot, int param)
{
    if (slot < 0 || slot > 5)
        return -1;
    if (slot == 3 && param == slotRoleParamIndex (3, 0))
        return kSlot4Role0Choice;
    if (slot == 5 && param == slotRoleParamIndex (5, 6))
        return kSlot6Role6Choice;
    const int base = destinationBlockStart (slot);
    const int count = destinationBlockCount (slot);
    for (int pos = 0; pos < count; ++pos)
        if (modTargetParamAtPosition (slot, pos) == param)
            return base + pos;
    return -1;
}

inline bool modTargetChoiceInfo (int choice, int& slotOut, int& paramOut)
{
    slotOut = -1;
    paramOut = -1;
    if (choice == 0)
        return false;
    if (choice == 1)
    {
        paramOut = 114; // Sample Rate (All)
        return false;
    }
    if (choice == kSlot4Role0Choice)
    {
        slotOut = 3;
        paramOut = slotRoleParamIndex (3, 0);
        return true;
    }
    if (choice == kSlot6Role6Choice)
    {
        slotOut = 5;
        paramOut = slotRoleParamIndex (5, 6);
        return true;
    }
    for (int slot = 0; slot < 6; ++slot)
    {
        const int base = destinationBlockStart (slot);
        const int count = destinationBlockCount (slot);
        if (choice >= base && choice < base + count)
        {
            slotOut = slot;
            paramOut = modTargetParamAtPosition (slot, choice - base);
            return true;
        }
    }
    return false;
}

// ---- lock targets (pattern LOCK 1 / LOCK 2 choice parameters) -------------

inline int lockVoiceBlockStart (int slot)
{
    static const int starts[6] = { 2, 42, 78, 114, 149, 185 };
    return starts[(size_t) juce::jlimit (0, 5, slot)];
}

inline int lockVoiceBlockCount (int slot)
{
    static const int counts[6] = { 36, 36, 36, 35, 36, 36 };
    return counts[(size_t) juce::jlimit (0, 5, slot)];
}

// Pattern locks for the two appended engine-role targets use dedicated pseudo
// parameter ids (227 / 246) that the engine bridge translates to the real
// firmware parameters 223 / 224 on pattern read/write. This keeps the stored
// per-voice morph locks 221..226 untouched.
inline constexpr int kSlot4Role0LockPseudo = 227;
inline constexpr int kSlot6Role6LockPseudo = 246;
inline constexpr int kSlot4Role0LockChoice = 227;
inline constexpr int kSlot6Role6LockChoice = 228;

inline int lockChoiceForVoiceParam (int slot, int param)
{
    if (slot < 0 || slot > 5)
        return -1;
    if (slot == 3 && param == slotRoleParamIndex (3, 0))
        return kSlot4Role0LockChoice;
    if (slot == 5 && param == slotRoleParamIndex (5, 6))
        return kSlot6Role6LockChoice;
    const int start = lockVoiceBlockStart (slot);
    const int count = lockVoiceBlockCount (slot);
    for (int i = start; i < start + count; ++i)
        if (kLockTargets[(size_t) i].param == param)
            return i;
    return -1;
}

inline bool lockChoiceInfo (int choice, int& slotOut, int& paramOut)
{
    slotOut = -1;
    paramOut = (choice >= 0 && choice < kLockTargetCount)
                   ? kLockTargets[(size_t) choice].param
                   : -1;
    if (choice == kSlot4Role0LockChoice)
    {
        slotOut = 3;
        paramOut = slotRoleParamIndex (3, 0);
        return true;
    }
    if (choice == kSlot6Role6LockChoice)
    {
        slotOut = 5;
        paramOut = slotRoleParamIndex (5, 6);
        return true;
    }
    if (choice < 2)
        return false;
    for (int slot = 0; slot < 6; ++slot)
    {
        const int start = lockVoiceBlockStart (slot);
        if (choice >= start && choice < start + lockVoiceBlockCount (slot))
        {
            slotOut = slot;
            return true;
        }
    }
    return false;
}

// ---- Engine-aware semantic destinations -----------------------------------

inline const char* voiceRoleDestinationLabel (int engine, int role)
{
    switch (engine)
    {
        case voiceEngineDrum:
            switch (role)
            {
                case 0: return "FM Wave";
                case 1: return "Pitch Dec";
                case 2: return "Pitch Amt";
                case 3: return "Pitch Slp";
                case 4: return "FM Amt";
                case 5: return "FM Freq";
                case 6: return "FM Mode";
                default: return {};
            }
        case voiceEngineSnare:
            switch (role)
            {
                case 1: return "Pitch Dec";
                case 2: return "Pitch Amt";
                case 3: return "Pitch Slp";
                case 4: return "Noise Mix";
                case 5: return "Noise Frq";
                case 6: return "Repeat";
                default: return {};
            }
        case voiceEngineCymbal:
            switch (role)
            {
                case 0: return "Osc1 Wave";
                case 1: return "Osc2 Wave";
                case 2: return "Freq 2";
                case 3: return "Gain 2";
                case 4: return "Gain 1";
                case 5: return "Freq 1";
                case 6: return "Repeat";
                default: return {};
            }
        case voiceEngineHiHat:
            switch (role)
            {
                case 0: return "Osc1 Wave";
                case 1: return "Osc2 Wave";
                case 2: return "Freq 2";
                case 3: return "Gain 2";
                case 4: return "Gain 1";
                case 5: return "Freq 1";
                default: return {};
            }
        default:
            return {};
    }
}

inline const char* voiceRoleDestinationSection (int engine, int role)
{
    switch (engine)
    {
        case voiceEngineDrum:
            return (role == 1 || role == 2 || role == 3) ? "Modulation" : "FM";
        case voiceEngineSnare:
            if (role == 4 || role == 5)
                return "Oscillator";
            if (role == 6)
                return "Amp EG";
            return "Modulation";
        case voiceEngineCymbal:
            return role == 6 ? "Amp EG" : "FM";
        case voiceEngineHiHat:
            return "FM";
        default:
            return {};
    }
}

inline const char* voiceDestinationStockName (int slot)
{
    static const char* const stockNames[6] = {
        "Drum 1", "Drum 2", "Drum 3", "Snare", "Cymbal", "Hi-Hat"
    };
    return stockNames[(size_t) juce::jlimit (0, 5, slot)];
}

inline juce::String voiceDestinationFolderLabel (int slot, int engine)
{
    const juce::String base (voiceDestinationStockName (slot));
    if (engine == stockVoiceEngine (slot))
        return base;
    return base + " (" + String (voiceEngineName (engine)) + ")";
}

inline juce::String voiceLockPrefix (int slot, int engine)
{
    if (engine == stockVoiceEngine (slot))
    {
        static const char* const stock[6] = {
            "D1", "D2", "D3", "Snare", "Cym", "Hat"
        };
        return stock[(size_t) juce::jlimit (0, 5, slot)];
    }
    return "V" + String (slot + 1) + " " + String (voiceEngineName (engine));
}

// Builds the engine-aware destination list of one slot.
// forLock == true also adds the LFO Voice/Target helper entries and omits
// the FX entries (the lock menu lists FX params as top-level leaves).
inline std::vector<VoiceDestinationEntry> voiceDestinationEntries (int slot,
                                                                   int engine,
                                                                   bool forLock)
{
    std::vector<VoiceDestinationEntry> out;
    if (slot < 0 || slot > 5)
        return out;
    auto add = [&out] (const char* section, const char* label, int param)
    {
        if (param >= 0)
            out.push_back ({ String (section), String (label), param });
    };

    if (slot <= 2)
    {
        const int s = slot;
        add ("Oscillator", "Coarse", 8 + 2 * s);
        add ("Oscillator", "Fine", 9 + 2 * s);
        add ("Oscillator", "Osc Wave", 1 + s);
        add ("Oscillator", "PWM", 228 + s);
        add ("Amp EG", "Attack", 49 + 2 * s);
        add ("Amp EG", "Decay", 50 + 2 * s);
        add ("Amp EG", "Slope", 62 + s);
        add ("Modulation", "Vel Dest", 149 + s);
        add ("Modulation", "Vel Amt", 143 + s);
        add ("Modulation", "Vel Mod Vol", 137 + s);
        add ("Transient", "Trans Wave", 203 + s);
        add ("Transient", "Trans Vol", 197 + s);
        add ("Transient", "Trans Freq", 209 + s);
        add ("Filter", "Filter Freq", 37 + s);
        add ("Filter", "Resonance", 43 + s);
        add ("Filter", "Filter Type", 191 + s);
        add ("Filter", "Filter Drive", 128 + s);
        add ("LFO", "LFO Freq", 115 + s);
        add ("LFO", "LFO Sync", 179 + s);
        add ("LFO", "LFO Amt", 121 + s);
        add ("LFO", "LFO Wave", 155 + s);
        add ("LFO", "LFO Retrig", 173 + s);
        add ("LFO", "LFO Offset", 185 + s);
        if (forLock)
        {
            add ("LFO", "LFO Voice", 161 + s);
            add ("LFO", "LFO Target", 167 + s);
        }
        add ("Mix", "Volume", 88 + s);
        add ("Mix", "Pan", 94 + s);
        add ("Mix", "Sample Rate", 108 + s);
        add ("Mix", "Drive", 102 + s);
        if (! forLock)
        {
            add ("FX", "FX Param 1", 238);
            add ("FX", "FX Param 2", 239);
            add ("FX", "FX Param 3", 240);
            add ("FX", "FX Param 4", 241);
        }
    }
    else if (slot == 3)
    {
        add ("Oscillator", "Coarse", 14);
        add ("Oscillator", "Fine", 15);
        add ("Oscillator", "Osc Wave", 4);
        add ("Oscillator", "PWM", 231);
        add ("Amp EG", "Attack", 55);
        add ("Amp EG", "Decay", 56);
        add ("Amp EG", "Slope", 65);
        add ("Modulation", "Vel Dest", 152);
        add ("Modulation", "Vel Amt", 146);
        add ("Modulation", "Vel Mod Vol", 140);
        add ("Transient", "Trans Wave", 206);
        add ("Transient", "Trans Vol", 200);
        add ("Transient", "Trans Freq", 212);
        add ("Filter", "Filter Freq", 40);
        add ("Filter", "Resonance", 46);
        add ("Filter", "Filter Type", 194);
        add ("Filter", "Filter Drive", 131);
        add ("LFO", "LFO Freq", 118);
        add ("LFO", "LFO Sync", 182);
        add ("LFO", "LFO Amt", 124);
        add ("LFO", "LFO Wave", 158);
        add ("LFO", "LFO Retrig", 176);
        add ("LFO", "LFO Offset", 188);
        if (forLock)
        {
            add ("LFO", "LFO Voice", 164);
            add ("LFO", "LFO Target", 170);
        }
        add ("Mix", "Volume", 91);
        add ("Mix", "Pan", 99);
        add ("Mix", "Sample Rate", 111);
        add ("Mix", "Drive", 105);
        if (! forLock)
        {
            add ("FX", "FX Param 1", 238);
            add ("FX", "FX Param 2", 239);
            add ("FX", "FX Param 3", 240);
            add ("FX", "FX Param 4", 241);
        }
    }
    else if (slot == 4)
    {
        add ("Oscillator", "Coarse", 16);
        add ("Oscillator", "Fine", 17);
        add ("Oscillator", "Osc Wave", 6);
        add ("Oscillator", "PWM", 232);
        add ("Amp EG", "Attack", 57);
        add ("Amp EG", "Decay", 58);
        add ("Amp EG", "Slope", 66);
        add ("Modulation", "Vel Dest", 153);
        add ("Modulation", "Vel Amt", 147);
        add ("Modulation", "Vel Mod Vol", 141);
        add ("Transient", "Trans Wave", 207);
        add ("Transient", "Trans Vol", 201);
        add ("Transient", "Trans Freq", 213);
        add ("Filter", "Filter Freq", 41);
        add ("Filter", "Resonance", 47);
        add ("Filter", "Filter Type", 195);
        add ("Filter", "Filter Drive", 132);
        add ("LFO", "LFO Freq", 119);
        add ("LFO", "LFO Sync", 183);
        add ("LFO", "LFO Amt", 125);
        add ("LFO", "LFO Wave", 159);
        add ("LFO", "LFO Retrig", 177);
        add ("LFO", "LFO Offset", 189);
        if (forLock)
        {
            add ("LFO", "LFO Voice", 165);
            add ("LFO", "LFO Target", 171);
        }
        add ("Mix", "Volume", 92);
        add ("Mix", "Pan", 100);
        add ("Mix", "Sample Rate", 112);
        add ("Mix", "Drive", 106);
        if (! forLock)
        {
            add ("FX", "FX Param 1", 238);
            add ("FX", "FX Param 2", 239);
            add ("FX", "FX Param 3", 240);
            add ("FX", "FX Param 4", 241);
        }
    }
    else
    {
        add ("Oscillator", "Coarse", 18);
        add ("Oscillator", "Fine", 19);
        add ("Oscillator", "Osc Wave", 7);
        add ("Oscillator", "PWM", 233);
        add ("Amp EG", "Attack", 59);
        add ("Amp EG",
             engine == voiceEngineHiHat ? "Dec Cl" : "Decay", 60);
        add ("Amp EG", "Slope", 67);
        if (engine == voiceEngineHiHat)
        {
            add ("Amp EG", "Dec Op", 61);
            out.back().compactLabel = "DecOp";
        }
        add ("Modulation", "Vel Dest", 154);
        add ("Modulation", "Vel Amt", 148);
        add ("Modulation", "Vel Mod Vol", 142);
        add ("Transient", "Trans Wave", 208);
        add ("Transient", "Trans Vol", 202);
        add ("Transient", "Trans Freq", 214);
        add ("Filter", "Filter Freq", 42);
        add ("Filter", "Resonance", 48);
        add ("Filter", "Filter Type", 196);
        add ("Filter", "Filter Drive", 133);
        add ("LFO", "LFO Freq", 120);
        add ("LFO", "LFO Sync", 184);
        add ("LFO", "LFO Amt", 126);
        add ("LFO", "LFO Wave", 160);
        add ("LFO", "LFO Retrig", 178);
        add ("LFO", "LFO Offset", 190);
        if (forLock)
        {
            add ("LFO", "LFO Voice", 166);
            add ("LFO", "LFO Target", 172);
        }
        add ("Mix", "Volume", 93);
        add ("Mix", "Pan", 101);
        add ("Mix", "Sample Rate", 113);
        add ("Mix", "Drive", 107);
        if (! forLock)
        {
            add ("FX", "FX Param 1", 238);
            add ("FX", "FX Param 2", 239);
            add ("FX", "FX Param 3", 240);
            add ("FX", "FX Param 4", 241);
        }
    }

    for (int role = 0; role < 7; ++role)
    {
        if (voiceRoleKind (engine, role) == VoiceRoleKind::None)
            continue;
        const int param = slotRoleParamIndex (slot, role);
        if (forLock)
        {
            if (lockChoiceForVoiceParam (slot, param) < 0)
                continue;
        }
        else if (modTargetChoiceForParam (slot, param) < 0)
            continue;
        const char* label = voiceRoleDestinationLabel (engine, role);
        const char* section = voiceRoleDestinationSection (engine, role);
        if (label != nullptr && label[0] != 0 && section != nullptr)
            out.push_back ({ String (section), String (label), param,
                             voiceRoleCompactLabel (engine, role) });
    }
    return out;
}

inline juce::String destinationChoiceDisplayLabel (
    int choice, const MockParamDef* def, const std::array<int, 6>& engines)
{
    const auto fallback = [def, choice]
    {
        if (def != nullptr && choice >= 0 && choice < (int) def->choices.size())
            return String (def->choices[(size_t) choice]);
        return String();
    };
    if (choice == 0)
        return "Off";
    if (choice == 1)
        return fallback();
    int slot = -1;
    int param = -1;
    if (! modTargetChoiceInfo (choice, slot, param))
        return fallback();
    if (slot < 0 || slot > 5)
        return fallback();
    const int engine = engines[(size_t) slot];
    for (const auto& entry : voiceDestinationEntries (slot, engine, false))
        if (entry.param == param)
            return entry.compactLabel != nullptr ? String (entry.compactLabel)
                                                 : fallback();
    return "Unused";
}

inline juce::String lockTargetDisplayLabel (
    int choice, const std::array<int, 6>& engines)
{
    if (choice < 0 || choice >= kLockTargetCount)
        return {};
    if (choice <= 1 || (choice >= 38 && choice <= 41))
        return String (kLockTargets[(size_t) choice].label);
    if (choice >= 221 && choice <= 226)
    {
        const int slot = choice - 221;
        return voiceLockPrefix (slot, engines[(size_t) slot]) + " Morph";
    }
    int slot = -1;
    int param = -1;
    if (! lockChoiceInfo (choice, slot, param))
        return String (kLockTargets[(size_t) choice].label);
    if (slot < 0 || slot > 5)
        return String (kLockTargets[(size_t) choice].label);
    const int engine = engines[(size_t) slot];
    const String prefix = voiceLockPrefix (slot, engine);
    for (const auto& entry : voiceDestinationEntries (slot, engine, true))
        if (entry.param == param)
            return prefix + " " + entry.label;
    return prefix + " Unused";
}

// Clears Velo/LFO destination parameters that target the changed slot's
// role (or open-decay) parameters when the new engine no longer exposes them.
inline void clearInvalidDestinationsForEngine (
    juce::AudioProcessorValueTreeState& apvts, int changedSlot, int newEngine)
{
    if (changedSlot < 0 || changedSlot > 5)
        return;
    const auto entries = voiceDestinationEntries (changedSlot, newEngine, false);
    auto validParam = [&entries] (int param)
    {
        for (const auto& e : entries)
            if (e.param == param)
                return true;
        return false;
    };
    static constexpr int kVeloDestFirst = 149;
    static constexpr int kLfoDestFirst = 167;
    for (int v = 0; v < 6; ++v)
    {
        for (int first : { kVeloDestFirst, kLfoDestFirst })
        {
            const int index = first + v;
            const auto* raw = apvts.getRawParameterValue ("p" + String (index));
            if (raw == nullptr)
                continue;
            const int choice = juce::jlimit (
                0, kModTargetChoiceCount - 1,
                (int) std::lround ((double) raw->load()));
            int slot = -1;
            int param = -1;
            if (! modTargetChoiceInfo (choice, slot, param))
                continue;
            if (slot != changedSlot || validParam (param))
                continue;
            if (auto* paramObj = apvts.getParameter ("p" + String (index)))
                paramObj->setValueNotifyingHost (paramObj->convertTo0to1 (0.0f));
        }
    }
}

// Clears invalid destinations for every slot after a preset/state load.
inline void sanitizeDestinationsForAllEngines (
    juce::AudioProcessorValueTreeState& apvts)
{
    for (int slot = 0; slot < 6; ++slot)
        clearInvalidDestinationsForEngine (apvts, slot, voiceEngineForSlot (apvts, slot));
}
} // namespace schlag

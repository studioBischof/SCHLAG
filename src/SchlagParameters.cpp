#include "SchlagParameters.h"

#include "SchlagData.h"

#include <array>

namespace schlag
{
namespace
{
using namespace juce;

struct FactoryPreset
{
    const char* folder;
    const char* name;
};

const std::array<FactoryPreset, 6> kFactoryPresets = { {
    { "Drum Kits", "BOOM808" },
    { "Drum Kits", "LOFIDUST" },
    { "Factory", "Init Kit" },
    { "Factory", "Techno 01" },
    { "Factory", "Acid 02" },
    { "Factory", "Ambient 01" },
} };

StringArray factoryPresetNames()
{
    StringArray names;
    for (const auto& preset : kFactoryPresets)
        names.add (preset.name);
    return names;
}

void addIntParam (AudioProcessorValueTreeState::ParameterLayout& layout,
                  const String& id, const String& name, int lo, int hi, int def,
                  bool signedDisplay = false)
{
    auto attrs = AudioParameterIntAttributes();
    if (signedDisplay)
    {
        attrs = attrs.withStringFromValueFunction (
            [] (int v, int)
            {
                return v > 0 ? (String ("+") + String (v)) : String (v);
            });
    }
    layout.add (std::make_unique<AudioParameterInt> (
        ParameterID { id, 1 }, name, lo, hi, def, attrs));
}

void addChoiceParam (AudioProcessorValueTreeState::ParameterLayout& layout,
                     const String& id, const String& name,
                     const StringArray& choices, int def)
{
    layout.add (std::make_unique<AudioParameterChoice> (
        ParameterID { id, 1 }, name, choices, jlimit (0, jmax (0, choices.size() - 1), def)));
}
} // namespace

AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
{
    AudioProcessorValueTreeState::ParameterLayout layout;

    for (const auto& p : mockParams())
    {
        const String id = "p" + String (p.index);
        const String name = p.name;

        if (p.kind == 2 || p.kind == 3)
        {
            StringArray choices;
            for (auto* c : p.choices)
                choices.add (c);
            if (choices.isEmpty())
                choices.add ("Off");
            addChoiceParam (layout, id, name, choices, p.initValue);
        }
        else
        {
            const int offset = (p.kind == 1) ? p.offset : 0;
            addIntParam (layout, id, name,
                         p.minValue - offset, p.maxValue - offset,
                         p.initValue - offset);
        }
    }

    // The voice mixer faders bind directly to the kit's per-voice volume
    // parameters p88..p93 (Drum 1..3, Snare, Cymbal, Hihat).

    addIntParam (layout, "masterVolume", "Master Volume", 0, 100, 80);
    addIntParam (layout, "masterTune", "Master Tune", -24, 24, 0, true);
    addIntParam (layout, "morph", "Morph", 0, 100, 0);

    addChoiceParam (layout, "morphKitA", "Kit A", factoryPresetNames(), 0);
    addChoiceParam (layout, "morphKitB", "Kit B", factoryPresetNames(), 1);

    const StringArray lockTargets {
        "Off", "Coarse", "Fine", "Osc Wave", "PWM", "Attack", "Decay",
        "Amp Slope", "Click Vol", "Filter Freq", "Resonance", "Filter Type",
        "Filter Drive", "Drive", "Volume", "Pan", "Sample Rate"
    };
    addChoiceParam (layout, "lock1Dest", "Lock 1 Parameter", lockTargets, 0);
    addChoiceParam (layout, "lock2Dest", "Lock 2 Parameter", lockTargets, 0);

    // FX / page-state parameters.
    addChoiceParam (layout, "fxOn", "FX On",
                    { "OFF", "ON" }, 1);
    addChoiceParam (layout, "seqOn", "Sequencer On",
                    { "OFF", "ON" }, 1);
    addChoiceParam (layout, "morphOn", "Morph On",
                    { "OFF", "ON" }, 1);

    addChoiceParam (layout, "fxDelayType", "Delay Type",
                    { "DELAY", "PING-PONG" }, 0);
    addIntParam (layout, "fxDelayTime", "Delay Time", 0, 127, 62);
    addIntParam (layout, "fxDelayRange", "Delay Range", 0, 127, 44);
    addIntParam (layout, "fxDelayTone", "Delay Tone", 0, 127, 72);
    addIntParam (layout, "fxDelayFeedback", "Delay Feedback", 0, 127, 50);
    addIntParam (layout, "fxDelayReturn", "Delay Return", 0, 127, 84);

    addChoiceParam (layout, "fxVerbType", "Reverb Type",
                    { "HALL", "PLATE", "ROOM" }, 0);
    addIntParam (layout, "fxVerbSize", "Reverb Size", 0, 127, 82);
    addIntParam (layout, "fxVerbDecay", "Reverb Decay", 0, 127, 94);
    addIntParam (layout, "fxVerbTone", "Reverb Tone", 0, 127, 66);
    addIntParam (layout, "fxVerbVariation", "Reverb Variation", 0, 127, 40);
    addIntParam (layout, "fxVerbReturn", "Reverb Return", 0, 127, 72);

    addChoiceParam (layout, "fxRingWave", "Ring Wave",
                    { "SIN", "TRI", "SAW", "RECT" }, 0);
    addIntParam (layout, "fxRingFreq", "Ring Freq", 0, 127, 48);
    addIntParam (layout, "fxRingReturn", "Ring Return", 0, 127, 64);
    addIntParam (layout, "fxRingLfoRate", "LFO Rate", 0, 127, 40);
    addIntParam (layout, "fxRingLfoDepth", "LFO Depth", 0, 127, 30);
    addChoiceParam (layout, "fxRingLfoWave", "LFO Wave",
                    { "SINE", "TRI", "SAW", "SQUARE", "RANDOM" }, 0);
    addChoiceParam (layout, "fxRingLfoSync", "LFO Sync",
                    { "FREE", "4 BARS", "2 BARS", "1 BAR", "1/2 .",
                      "1/2", "1/4 .", "1/2 T", "1/4", "1/8 .", "1/4 T",
                      "1/8", "1/8 T", "1/16", "1/16 T", "1/32" }, 0);

    addChoiceParam (layout, "fxDriveType", "Drive Type",
                    { "TUBE", "FOLD", "RAT" }, 0);
    addIntParam (layout, "fxDriveAmount", "Drive", 0, 127, 52);
    addIntParam (layout, "fxDriveColor", "Color", 0, 127, 64);
    addIntParam (layout, "fxDriveTone", "Tone", 0, 127, 72);
    addIntParam (layout, "fxDriveLevel", "Level", 0, 127, 92);
    addIntParam (layout, "fxDriveMix", "Mix", 0, 127, 0);
    addIntParam (layout, "fxDriveBias", "Bias", 0, 127, 64);

    addChoiceParam (layout, "fxCompRatio", "Comp Ratio",
                    { "1:1", "2:1", "3:1", "4:1", "6:1", "8:1" }, 2);
    addIntParam (layout, "fxCompAttack", "Attack", 0, 127, 30);
    addIntParam (layout, "fxCompRelease", "Release", 0, 127, 52);
    addIntParam (layout, "fxCompThresh", "Threshold", 0, 127, 72);
    addIntParam (layout, "fxCompGain", "Gain", 0, 127, 42);
    addIntParam (layout, "fxCompMix", "Mix", 0, 127, 0);
    addIntParam (layout, "fxCompKnee", "Knee", 0, 127, 40);

    return layout;
}
} // namespace schlag

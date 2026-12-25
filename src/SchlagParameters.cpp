#include "SchlagParameters.h"

#include "SchlagData.h"
#include "PresetData.h"
#include "model/LockTargets.h"
#include "model/OscWaveParams.h"
#include "model/SampleLibrary.h"
#include "model/VoiceEngines.h"

#include <array>

namespace schlag
{
namespace
{
using namespace juce;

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

StringArray morphPresetNames()
{
    StringArray names;
    names.add ("Init Kit");
    for (int i = 0; i < schlagpreset::kKitCount; ++i)
        names.add (schlagpreset::kKitName[i]);
    return names;
}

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
            if (isOscWaveParamIndex (p.index))
            {
                choices = SampleLibrary::instance().waveChoiceNames();
                // User samples can be imported while the plugin stays loaded:
                // let hosts query the current sample names dynamically.
                auto attrs = AudioParameterChoiceAttributes().withStringFromValueFunction (
                    [] (int value, int)
                    {
                        const auto names = SampleLibrary::instance().waveChoiceNames();
                        return names[juce::jlimit (0, names.size() - 1, value)];
                    });
                layout.add (std::make_unique<AudioParameterChoice> (
                    ParameterID { id, 1 }, name, choices,
                    jlimit (0, jmax (0, choices.size() - 1), p.initValue), attrs));
                continue;
            }
            for (auto* c : p.choices)
                choices.add (c);
            if (choices.isEmpty())
                choices.add ("Off");
            addChoiceParam (layout, id, name, choices, p.initValue);
        }
        else
        {
            const int offset = (p.kind == 1) ? p.offset : 0;
            // Master Sample Rate (p114): 0 silences every voice; the knob starts at 1.
            const int minValue = (p.index == 114) ? jmax (1, p.minValue - offset)
                                                  : p.minValue - offset;
            addIntParam (layout, id, name, minValue, p.maxValue - offset,
                         p.initValue - offset);
        }
    }

    // The voice mixer faders bind directly to the kit's per-voice volume
    // parameters p88..p93 (Drum 1..3, Snare, Cymbal, Hihat).

    addIntParam (layout, "masterVolume", "Master Volume", 0, 100, 80);
    addIntParam (layout, "masterTune", "Master Tune", -24, 24, 0, true);
    addIntParam (layout, "morph", "Morph", 0, 100, 0);

    // MIDI input mapping for channel 1 pads (start note C1..C4) and pad key layout.
    addChoiceParam (layout, "midiStartNote", "MIDI Start Note",
                    { "C1", "C2", "C3", "C4" }, 0);
    addChoiceParam (layout, "midiPadKeyLayout", "MIDI Pad Key Layout",
                    { "White + Black", "White only" }, 0);
    addChoiceParam (layout, "midiOut", "MIDI Output",
                    { "OFF", "ON" }, 0);

    addChoiceParam (layout, "morphKitA", "Kit A", morphPresetNames(), 0);
    addChoiceParam (layout, "morphKitB", "Kit B", morphPresetNames(), 1);

    // Per-voice random selection for the "I feel lucky" dice: individual
    // OFF/ON buttons, default all OFF (pick voices to include). These no
    // longer affect morphing.
    for (int voice = 1; voice <= 6; ++voice)
        addChoiceParam (layout, "morphVoice" + String (voice),
                        "Random Voice " + String (voice), { "OFF", "ON" }, 0);

    // Per-voice morph amount (Catalyst params 230..235): 0 % = base Kit A,
    // 100 % = full target. Default 0; the Morph page's Master knob moves all
    // six together, individual knobs can then deviate.
    for (int voice = 1; voice <= 6; ++voice)
        addIntParam (layout, "voiceMorph" + String (voice),
                     "Voice Morph " + String (voice), 0, 100, 0);

    // Multi-Out: every voice goes to the main stereo mix by default or to its
    // own mono output channel Ch3..Ch8 (voice 1 = Ch3 ... voice 6 = Ch8).
    for (int voice = 1; voice <= 6; ++voice)
        addChoiceParam (layout, "voiceOut" + String (voice),
                        "Voice " + String (voice) + " Output",
                        { "Stereo", "Ch" + String (voice + 2) }, 0);

    StringArray lockTargets;
    for (const auto& target : schlag::kLockTargets)
        lockTargets.add (target.label);
    addChoiceParam (layout, "lock1Dest", "Lock 1 Parameter", lockTargets, 0);
    addChoiceParam (layout, "lock2Dest", "Lock 2 Parameter", lockTargets, 0);

    // Sequencer pattern -> kit association and note source toggles. The
    // main preset dropdown uses kitFollow to also swap pattern sets; the
    // pattern loader in SEQ never reloads the kit.
    addChoiceParam (layout, "kitFollow", "Presets Change Kits",
                    { "OFF", "ON" }, 1);
    addChoiceParam (layout, "noteLock", "Presets Set Notes",
                    { "OFF", "ON" }, 0);

    // FX / page-state parameters.
    addChoiceParam (layout, "fxOn", "FX On",
                    { "OFF", "ON" }, 1);
    addChoiceParam (layout, "seqOn", "Sequencer On",
                    { "OFF", "ON" }, 1);
    // Host/DAW transport sync for the sequencer: ON (default) follows the
    // DAW timeline/PPQ; OFF ignores host transport and runs only from SEQ PLAY.
    addChoiceParam (layout, "seqSync", "Sync to Host",
                    { "OFF", "ON" }, 1);

    addChoiceParam (layout, "fxDelayType", "Delay Type",
                    { "DELAY", "PING-PONG" }, 0);
    addChoiceParam (layout, "fxDelaySync", "Delay Sync",
                    { "OFF", "1/32", "1/16", "1/12", "1/8", "1/6",
                      "3/16", "1/4", "1/3", "3/8", "1/2" }, 0);
    addIntParam (layout, "fxDelayTime", "Delay Time", 0, 127, 62);
    addIntParam (layout, "fxDelayRange", "Delay Range", 0, 127, 44);
    addIntParam (layout, "fxDelayTone", "Delay Tone", 0, 127, 72);
    addIntParam (layout, "fxDelayFeedback", "Delay Feedback", 0, 127, 50);
    addIntParam (layout, "fxDelayReturn", "Delay Return", 0, 127, 84);

    addIntParam (layout, "fxVerbSize", "Reverb Size", 0, 127, 82);
    addIntParam (layout, "fxVerbDecay", "Reverb Decay", 0, 127, 94);
    addIntParam (layout, "fxVerbTone", "Reverb Tone", 0, 127, 66);
    addIntParam (layout, "fxVerbVariation", "Reverb Variation", 0, 127, 40);
    addIntParam (layout, "fxVerbReturn", "Reverb Return", 0, 127, 72);

    // Ring mod defaults follow the ENTROPIA reference: rect carrier, 0.3
    // frequency (264 Hz), full return, LFO rate 0.4 (0.33 Hz) and LFO depth 0,
    // i.e. a static classic ring modulator until the LFO is dialled in.
    addChoiceParam (layout, "fxRingWave", "Ring Wave",
                    { "SIN", "TRI", "SAW", "RECT" }, 3);
    addIntParam (layout, "fxRingFreq", "Ring Freq", 0, 127, 38);
    addIntParam (layout, "fxRingReturn", "Ring Return", 0, 127, 127);
    addIntParam (layout, "fxRingLfoRate", "LFO Rate", 0, 127, 51);
    addIntParam (layout, "fxRingLfoDepth", "LFO Depth", 0, 127, 0);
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

    addChoiceParam (layout, "fxCompRatio", "Comp Ratio",
                    { "1:1", "2:1", "3:1", "4:1", "6:1", "8:1" }, 2);
    addIntParam (layout, "fxCompAttack", "Attack", 0, 127, 30);
    addIntParam (layout, "fxCompRelease", "Release", 0, 127, 52);
    addIntParam (layout, "fxCompThresh", "Threshold", 0, 127, 72);
    addIntParam (layout, "fxCompGain", "Gain", 0, 127, 42);
    addIntParam (layout, "fxCompMix", "Mix", 0, 127, 0);

    // Master filter of the ENTROPIA chain (LP left of centre, HP right of it).
    // Stored 0..127 with 64 = neutral/open, displayed symmetrically -63..+63.
    {
        auto attrs = AudioParameterIntAttributes().withStringFromValueFunction (
            [] (int value, int)
            {
                const int v = jlimit (0, 127, value);
                const int sym = v >= 64
                                    ? v - 64
                                    : roundToInt ((double) (v - 64) * 63.0 / 64.0);
                return sym > 0 ? String ("+") + String (sym) : String (sym);
            });
        layout.add (std::make_unique<AudioParameterInt> (
            ParameterID { "fxFilter", 1 }, "Master Filter", 0, 127, 64, attrs));
    }
    addIntParam (layout, "fxFilterReso", "Filter Reso", 0, 127, 0);

    // Per-voice sends into the ENTROPIA MOD FX buses (Delay, Ring, Reverb x 6 voices).
    // Engine ids: LXR_FX_SEND + bus * 6 + voice; 0..127 raw, default 0.
    {
        const char* busIds[3] = { "sendDelay", "sendRing", "sendVerb" };
        const char* busNames[3] = { "Delay", "Ring", "Verb" };
        const char* voiceNames[6] = { "Drum 1", "Drum 2", "Drum 3", "Snare", "Cymbal", "Hihat" };
        for (int bus = 0; bus < 3; ++bus)
            for (int voice = 0; voice < 6; ++voice)
            {
                const String id = String (busIds[bus]) + String (voice + 1);
                const String name = String ("Send ") + busNames[bus] + " " + voiceNames[voice];
                addIntParam (layout, id, name, 0, 127, 0);
            }
    }

    // Per-slot voice engine (Drum / Snare / Cymbal / Hi-Hat), saved in kits,
    // user presets and host state. Alternate role parameters store the seven
    // engine-specific values for non-stock engines on a slot.
    auto addWaveParam = [&layout] (const String& id, const String& name, int def)
    {
        auto choices = SampleLibrary::instance().waveChoiceNames();
        auto attrs = AudioParameterChoiceAttributes().withStringFromValueFunction (
            [] (int value, int)
            {
                const auto names = SampleLibrary::instance().waveChoiceNames();
                return names[juce::jlimit (0, names.size() - 1, value)];
            });
        layout.add (std::make_unique<AudioParameterChoice> (
            ParameterID { id, 1 }, name, choices,
            jlimit (0, jmax (0, choices.size() - 1), def), attrs));
    };

    for (int slot = 0; slot < 6; ++slot)
    {
        const int number = slot + 1;
        addChoiceParam (layout, schlag::voiceEngineParamId (slot),
                        "Voice " + String (number) + " Engine",
                        { "Drum", "Snare", "Cymbal", "Hi-Hat" },
                        schlag::stockVoiceEngine (slot));
        addWaveParam (schlag::voiceRoleWaveId (slot, 0),
                      "Voice " + String (number) + " Role 0 Wave", 0);
        addWaveParam (schlag::voiceRoleWaveId (slot, 1),
                      "Voice " + String (number) + " Role 1 Wave", 0);
        for (int role = 1; role <= 6; ++role)
            addIntParam (layout, schlag::voiceRoleIntId (slot, role),
                         "Voice " + String (number) + " Role " + String (role),
                         0, 127, 0);
        addChoiceParam (layout, schlag::voiceRoleModeId (slot),
                        "Voice " + String (number) + " Role 6 Mode",
                        { "FM", "Mix" }, 0);
    }

    return layout;
}
} // namespace schlag

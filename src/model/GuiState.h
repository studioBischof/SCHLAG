#pragma once

// Persistent UI / Settings state in Documents/SCHLAG/ui/gui-state.json.
// The theme and the Settings-page choices (MIDI input mapping, per-voice
// output routing) are remembered across restarts; unknown properties in the
// file are preserved.

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_core/juce_core.h>
#include <juce_data_structures/juce_data_structures.h>

#include <cmath>

namespace schlag
{
inline juce::File guiStateFile()
{
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
        .getChildFile ("SCHLAG")
        .getChildFile ("ui")
        .getChildFile ("gui-state.json");
}

inline juce::var readGuiState()
{
    const auto file = guiStateFile();
    if (! file.existsAsFile())
        return {};
    return juce::JSON::parse (file.loadFileAsString());
}

inline int loadGuiStateInt (const juce::String& key, int fallback)
{
    const auto value = readGuiState();
    if (auto* obj = value.getDynamicObject())
    {
        const juce::Identifier keyId (key);
        if (obj->hasProperty (keyId))
            return (int) std::lround ((double) obj->getProperty (keyId));
    }
    return fallback;
}

inline void writeGuiStateProperty (const juce::String& key, const juce::var& value)
{
    const auto file = guiStateFile();
    file.getParentDirectory().createDirectory();

    juce::DynamicObject::Ptr obj = new juce::DynamicObject();
    if (file.existsAsFile())
    {
        const auto existing = juce::JSON::parse (file.loadFileAsString());
        if (auto* e = existing.getDynamicObject())
            for (const auto& prop : e->getProperties())
                obj->setProperty (prop.name, prop.value);
    }
    obj->setProperty (juce::Identifier (key), value);
    file.replaceWithText (juce::JSON::toString (juce::var (obj.get()), true));
}

inline const char* const* savedSettingIds()
{
    static const char* const ids[] = {
        "midiStartNote", "midiPadKeyLayout",
        "voiceOut1", "voiceOut2", "voiceOut3",
        "voiceOut4", "voiceOut5", "voiceOut6"
    };
    return ids;
}

inline int savedSettingCount()
{
    return 8;
}

// Applies the Settings-page choices remembered in gui-state.json to the APVTS.
// Called when the processor is constructed; a host restoring a saved project
// state afterwards still wins for that project.
inline void loadSavedSettings (juce::AudioProcessorValueTreeState& apvts)
{
    const auto value = readGuiState();
    auto* obj = value.getDynamicObject();
    if (obj == nullptr)
        return;

    for (int i = 0; i < savedSettingCount(); ++i)
    {
        const juce::String id (savedSettingIds()[i]);
        const juce::Identifier key (id);
        if (! obj->hasProperty (key))
            continue;
        auto* param = apvts.getParameter (id);
        if (param == nullptr)
            continue;
        const int saved = (int) std::lround ((double) obj->getProperty (key));
        const auto range = param->getNormalisableRange();
        const float actual = juce::jlimit (range.start, range.end, (float) saved);
        param->setValueNotifyingHost (param->convertTo0to1 (actual));
    }
}

// Stores the current actual value (e.g. choice index) of one Settings parameter.
inline void saveSetting (juce::AudioProcessorValueTreeState& apvts, const juce::String& id)
{
    const auto* raw = apvts.getRawParameterValue (id);
    if (raw == nullptr)
        return;
    writeGuiStateProperty (id, (int) std::lround ((double) raw->load()));
}
} // namespace schlag

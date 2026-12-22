#pragma once

// Persistent UI / Settings state in Documents/SCHLAG/ui/gui-state.json.
// The theme and the Settings-page choices (MIDI input mapping, per-voice
// output routing) are remembered across restarts; unknown properties in the
// file are preserved.

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_core/juce_core.h>
#include <juce_data_structures/juce_data_structures.h>

#include <cmath>
#include <mutex>

namespace schlag
{
inline juce::File guiStateFile()
{
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
        .getChildFile ("SCHLAG")
        .getChildFile ("ui")
        .getChildFile ("gui-state.json");
}

namespace detail
{
struct GuiStateCache
{
    std::mutex mutex;
    juce::String path;
    juce::int64 mtime = -1;
    juce::int64 size = -1;
    juce::var value;
    bool valid = false;
};

inline GuiStateCache& guiStateCache()
{
    static GuiStateCache cache;
    return cache;
}

inline bool cacheMatchesFile (const GuiStateCache& cache, const juce::File& file,
                              juce::int64& mtimeOut, juce::int64& sizeOut)
{
    if (! file.existsAsFile())
        return false;
    mtimeOut = file.getLastModificationTime().toMilliseconds();
    sizeOut = file.getSize();
    return cache.valid && cache.path == file.getFullPathName()
           && cache.mtime == mtimeOut && cache.size == sizeOut;
}
} // namespace detail

inline juce::var readGuiState()
{
    const auto file = guiStateFile();
    auto& cache = detail::guiStateCache();
    std::lock_guard<std::mutex> lock (cache.mutex);
    if (! file.existsAsFile())
        return {};

    const juce::int64 mtime = file.getLastModificationTime().toMilliseconds();
    const juce::int64 size = file.getSize();
    if (cache.valid && cache.path == file.getFullPathName()
        && cache.mtime == mtime && cache.size == size)
        return cache.value;

    auto parsed = juce::JSON::parse (file.loadFileAsString());
    cache.path = file.getFullPathName();
    cache.mtime = mtime;
    cache.size = size;
    cache.value = parsed;
    cache.valid = true;
    return parsed;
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
    auto& cache = detail::guiStateCache();
    std::lock_guard<std::mutex> lock (cache.mutex);

    juce::DynamicObject::Ptr obj = new juce::DynamicObject();
    const auto path = file.getFullPathName();
    juce::int64 mtime = 0, size = 0;
    if (detail::cacheMatchesFile (cache, file, mtime, size))
    {
        if (auto* e = cache.value.getDynamicObject())
            for (const auto& prop : e->getProperties())
                obj->setProperty (prop.name, prop.value);
    }
    else if (file.existsAsFile())
    {
        const auto existing = juce::JSON::parse (file.loadFileAsString());
        if (auto* e = existing.getDynamicObject())
            for (const auto& prop : e->getProperties())
                obj->setProperty (prop.name, prop.value);
    }
    obj->setProperty (juce::Identifier (key), value);

    auto newValue = juce::var (obj.get());
    const auto text = juce::JSON::toString (newValue, true);
    file.getParentDirectory().createDirectory();
    if (file.replaceWithText (text))
    {
        cache.path = path;
        cache.mtime = file.getLastModificationTime().toMilliseconds();
        cache.size = file.getSize();
        cache.value = newValue;
        cache.valid = true;
    }
    else
    {
        cache.valid = false;
    }
}

inline const char* const* savedSettingIds()
{
    static const char* const ids[] = {
        "midiStartNote", "midiPadKeyLayout", "midiOut",
        "voiceOut1", "voiceOut2", "voiceOut3",
        "voiceOut4", "voiceOut5", "voiceOut6"
    };
    return ids;
}

inline int savedSettingCount()
{
    return 9;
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

#pragma once

// Editable user texts for SCHLAG (analogous to KLANG's Tooltips.json and
// Credits.json):
//
//   Documents/SCHLAG/Tooltips.json  - hover tooltip / explanation texts
//   Documents/SCHLAG/Credits.json   - Settings credits and license block
//
// IMPORTANT: SCHLAG ships NO built-in tooltip texts. Tooltips are empty by
// default; a control only shows a hover explanation after the user enters a
// non-empty value for its key in Documents/SCHLAG/Tooltips.json. The template
// is created with every known key set to "" so the user can fill in any key
// without rebuilding the plugin.
//
// A missing template is created on first use. Existing user files are never
// overwritten: only missing keys (Tooltips.json) or a missing file
// (Credits.json) are added. Press "Rescan Folder" in Settings (or reopen the
// plugin window) to reload the files without rebuilding the plugin.
//
// Keys starting with '_' are ignored by the loader (they are documentation).
//
// Native JUCE tooltips are intentionally cleared for every bound control:
// the visible hover explanations come from polyui::HoverExplanationTipController
// in SchlagEditorComponent, which reads the current Tooltips.json value on
// demand. This avoids duplicate native tooltips if a TooltipWindow is added
// later.
//
// SCHLAGRender compiles with SCHLAG_DISABLE_SAVED_UI_SETTINGS=1: in that
// build no user files are read or written, so all tooltips stay empty and the
// headless checks stay deterministic.

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_core/juce_core.h>
#include <juce_data_structures/juce_data_structures.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <algorithm>
#include <functional>
#include <mutex>
#include <utility>
#include <vector>

namespace schlag::tooltips
{
inline juce::File userFolder()
{
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
        .getChildFile ("SCHLAG");
}

inline juce::File tooltipsFile()
{
    auto dir = userFolder();
    dir.createDirectory();
    return dir.getChildFile ("Tooltips.json");
}

inline juce::String utf8 (const char* text)
{
    return juce::String::fromUTF8 (text);
}

// Every key the template must contain (all values stay empty). Parameter
// controls use their APVTS parameter ID; these are the manual keys for UI
// controls that are not bound to a parameter (or share one).
inline const std::vector<juce::String>& knownKeys()
{
    static const std::vector<juce::String> keys = {
        // Header / editor.
        "copyVoice", "pasteVoice", "loadVoice", "missingSampleBox",
        "missingAssign", "missingCancel",
        "tabFx", "tabSeq", "tabMorph", "tabSettings",
        "voiceTab.0", "voiceTab.1", "voiceTab.2", "voiceTab.3",
        "voiceTab.4", "voiceTab.5",
        "midiSolo", "undo", "redo", "prevPreset", "nextPreset",
        "save", "saveAs", "mixerSolo", "mixerFaders", "presetBox",
        "aegGraph", "filterGraph", "scopeSection",

        // Sequencer page.
        "patternBox", "patternLabel", "patternLabelPending",
        "seqPrev", "seqNext", "seqLoad", "seqSave",
        "seqPlay", "seqRec", "seqSync", "seqReset",
        "seqDuplicate", "seqHalve",
        "copyPattern", "pastePattern",
        "seqTab.0", "seqTab.1", "seqTab.2", "seqTab.3",
        "seqTab.4", "seqTab.5", "seqTab.6",
        "presetsChangeKits", "presetsSetNotes",
        "presetPatternButton", "presetPatternInfo",

        // FX page.
        "sendMatrix",

        // Settings page.
        "midiOut", "themeDark", "themeMidDark", "themeCream",
        "animOff", "animOn", "animIcon",
        "openFolder", "rescanFolder",
        "importPreset", "importFolder", "importLxr01",
        "githubLink", "scanSamples", "voiceFollow",
        "mcpCopy", "mcpOff", "mcpOn",

        // Morph page.
        "luckyDice", "saveMorph",
        "morphKitAPrev", "morphKitANext",
        "morphKitBPrev", "morphKitBNext"
    };
    return keys;
}

namespace detail
{
struct Binding
{
    juce::Component::SafePointer<juce::Component> component;
    juce::String key;
    std::function<juce::String()> provider;
};

struct Store
{
    std::mutex mutex;
    std::vector<std::pair<juce::String, juce::String>> loadedTexts;
    std::vector<Binding> bindings;
};

inline Store& store()
{
    static Store instance;
    return instance;
}
} // namespace detail

inline void installTemplate (const juce::AudioProcessorValueTreeState& apvts)
{
   #if defined (SCHLAG_DISABLE_SAVED_UI_SETTINGS)
    juce::ignoreUnused (apvts);
    return;
   #else
    const auto file = tooltipsFile();
    const bool fileExists = file.existsAsFile();
    juce::var parsed;

    if (fileExists)
    {
        parsed = juce::JSON::parse (file.loadFileAsString());

        // Never overwrite an unreadable user file; load() then behaves as if
        // no text was set (all tooltips stay empty).
        if (parsed.getDynamicObject() == nullptr)
            return;
    }
    else
    {
        parsed = juce::var (new juce::DynamicObject());
    }

    auto* object = parsed.getDynamicObject();

    if (object == nullptr)
        return;

    bool changed = ! fileExists;

    const auto setIfMissing = [&] (const juce::String& key,
                                   const juce::String& value)
    {
        if (! object->hasProperty (key))
        {
            object->setProperty (key, value);
            changed = true;
        }
    };

    setIfMissing (
        "_readme",
        "SCHLAG tooltips (empty by default). Add text to any control or "
        "parameter key below; an empty value shows no tooltip. Keys starting "
        "with _ are ignored. Press Rescan Folder in Settings to reload this "
        "file without rebuilding the plugin.");
    setIfMissing (
        "_parameterKeys",
        "Parameter tooltip keys are the APVTS parameter IDs: p<number> for "
        "the voice parameters (for example p20, p82) plus named IDs such as "
        "masterVolume, masterTune, morph, midiOut, seqSync, kitFollow, "
        "noteLock, lock1Dest, lock2Dest, fxOn, seqOn, fxDelayTime, "
        "fxVerbSize, fxRingFreq, fxDriveAmount, fxCompRatio, fxFilter and "
        "the send/voice engine parameters. A non-empty entry shows as the "
        "hover tooltip of that control.");
    setIfMissing (
        "_dynamicKeys",
        "Some tooltip texts support placeholders: patternLabel ({active}), "
        "patternLabelPending ({active}, {pending}) and presetPatternInfo "
        "({project}, {slot}, {count}). If those are empty, patternBox / "
        "presetPatternButton are used as plain tooltips.");

    for (auto* parameter : apvts.processor.getParameters())
        if (auto* withId =
                dynamic_cast<juce::AudioProcessorParameterWithID*> (parameter))
            if (withId->paramID.isNotEmpty())
                setIfMissing (withId->paramID, juce::String());

    for (const auto& key : knownKeys())
        setIfMissing (key, juce::String());

    if (changed)
        file.replaceWithText (juce::JSON::toString (parsed, false));
   #endif
}

// Reads Documents/SCHLAG/Tooltips.json into the in-memory override map.
// Missing keys are added to the file template first; existing values are
// preserved. Only non-empty values are kept, so an empty/missing key always
// resolves to an empty tooltip.
inline void load (const juce::AudioProcessorValueTreeState& apvts)
{
    installTemplate (apvts);

    std::vector<std::pair<juce::String, juce::String>> loadedTexts;

   #if ! defined (SCHLAG_DISABLE_SAVED_UI_SETTINGS)
    const auto file = tooltipsFile();

    if (file.existsAsFile())
    {
        const auto parsed = juce::JSON::parse (file.loadFileAsString());

        if (auto* object = parsed.getDynamicObject())
            for (const auto& property : object->getProperties())
            {
                const auto key = property.name.toString().trim();

                if (key.isEmpty() || key.startsWithChar ('_'))
                    continue;

                const auto value = property.value.toString().trim();

                if (value.isNotEmpty())
                    loadedTexts.push_back ({ key, value });
            }
    }
   #endif

    auto& s = detail::store();
    std::lock_guard<std::mutex> lock (s.mutex);
    s.loadedTexts = std::move (loadedTexts);
}

// Returns the user-entered text for the key, or an empty string. There are
// deliberately no built-in tooltip defaults.
inline juce::String text (const juce::String& key)
{
    const auto trimmedKey = key.trim();

    if (trimmedKey.isEmpty() || trimmedKey.startsWithChar ('_'))
        return {};

    auto& s = detail::store();
    std::lock_guard<std::mutex> lock (s.mutex);
    for (const auto& entry : s.loadedTexts)
        if (entry.first == trimmedKey)
            return entry.second;

    return {};
}

// Binds a component to a tooltip key and clears its native JUCE tooltip.
// The hover explanation is shown by HoverExplanationTipController using
// componentText()/text().
inline void applyWithProvider (juce::Component& component,
                               const juce::String& key,
                               std::function<juce::String()> provider = {})
{
    component.getProperties().set ("tooltipKey", key);

    if (auto* client = dynamic_cast<juce::SettableTooltipClient*> (&component))
        client->setTooltip (juce::String());

    auto& s = detail::store();
    std::lock_guard<std::mutex> lock (s.mutex);

    for (auto& binding : s.bindings)
        if (binding.component.getComponent() == &component)
        {
            binding.key = key;
            binding.provider = std::move (provider);
            return;
        }

    s.bindings.push_back ({ juce::Component::SafePointer<juce::Component> (&component),
                            key, std::move (provider) });
}

inline void apply (juce::Component& component, const juce::String& key)
{
    applyWithProvider (component, key, {});
}

// Current tooltip text for a bound component: dynamic provider when one was
// registered, otherwise the Tooltips.json text for the component's key.
inline juce::String componentText (juce::Component& component)
{
    juce::String key;
    std::function<juce::String()> provider;

    {
        auto& s = detail::store();
        std::lock_guard<std::mutex> lock (s.mutex);

        for (const auto& binding : s.bindings)
            if (binding.component.getComponent() == &component)
            {
                key = binding.key;
                provider = binding.provider;
                break;
            }
    }

    if (provider)
        return provider();

    if (key.isEmpty())
        key = component.getProperties()["tooltipKey"].toString().trim();

    return text (key);
}

// Keeps bound controls free of native tooltip text and prunes dead bindings.
// Called after load() on Rescan Folder.
inline void applyBindings()
{
    std::vector<detail::Binding> snapshot;

    {
        auto& s = detail::store();
        std::lock_guard<std::mutex> lock (s.mutex);
        auto& bindings = s.bindings;
        bindings.erase (std::remove_if (bindings.begin(), bindings.end(),
                                        [] (const detail::Binding& b)
                                        {
                                            return b.component.getComponent() == nullptr;
                                        }),
                        bindings.end());
        snapshot = bindings;
    }

    for (const auto& binding : snapshot)
        if (auto* component = binding.component.getComponent())
            if (auto* client =
                    dynamic_cast<juce::SettableTooltipClient*> (component))
                client->setTooltip (juce::String());
}

inline void reload (const juce::AudioProcessorValueTreeState& apvts)
{
    load (apvts);
    applyBindings();
}
} // namespace schlag::tooltips

namespace schlag::credits
{
struct Data
{
    juce::String heading;
    juce::StringArray credits;
    juce::String licenseHeading;
    juce::StringArray license;
};

inline juce::File creditsFile()
{
    auto dir = tooltips::userFolder();
    dir.createDirectory();
    return dir.getChildFile ("Credits.json");
}

inline Data defaults()
{
    Data data;
    data.heading = "THANKS TO THE OPEN SOURCES FROM";
    data.credits = juce::StringArray {
        "Erica Synths - LXR-02 firmware (GPL-3.0)",
        "Brendan Clarke - LXR Catalyst Edition firmware",
        "ELABS RLX / EntropiaLabs - original LXR-02 port",
        "CLATTER - random kit archetype recipes (GPL-3.0)",
        tooltips::utf8 ("Bj\xC3\xB6rn Fogelberg - TR-707/808/909 patches + samples")
    };
    data.licenseHeading = "LICENSE";
    data.license = juce::StringArray {
        "AGPL-3.0 - free and open source",
        "Engine: GPL-3.0-only (Erica Synths terms)",
        "JUCE: AGPL-3.0 or commercial",
        "KLANG UI kit: AGPL-3.0",
        "",
        "Full terms: LICENSE + NOTICE.md in the repository"
    };
    return data;
}

inline void installTemplate()
{
   #if defined (SCHLAG_DISABLE_SAVED_UI_SETTINGS)
    return;
   #else
    const auto file = creditsFile();

    if (file.existsAsFile())
        return;

    const auto data = defaults();
    auto* object = new juce::DynamicObject();
    object->setProperty (
        "_readme",
        "SCHLAG Settings credits. Edit \"heading\", \"credits\", "
        "\"licenseHeading\" and \"license\" (string lists), then press "
        "Rescan Folder in Settings to reload this file without rebuilding "
        "the plugin.");
    object->setProperty ("heading", data.heading);

    juce::var creditsArray;
    for (const auto& line : data.credits)
        creditsArray.append (line);
    object->setProperty ("credits", creditsArray);

    object->setProperty ("licenseHeading", data.licenseHeading);

    juce::var licenseArray;
    for (const auto& line : data.license)
        licenseArray.append (line);
    object->setProperty ("license", licenseArray);

    file.replaceWithText (juce::JSON::toString (juce::var (object), false));
   #endif
}

inline Data load()
{
    auto data = defaults();
    installTemplate();

   #if ! defined (SCHLAG_DISABLE_SAVED_UI_SETTINGS)
    const auto parsed = juce::JSON::parse (creditsFile().loadFileAsString());

    if (auto* object = parsed.getDynamicObject())
    {
        const auto heading = object->getProperty ("heading").toString().trim();

        if (heading.isNotEmpty())
            data.heading = heading;

        const auto licenseHeading =
            object->getProperty ("licenseHeading").toString().trim();

        if (licenseHeading.isNotEmpty())
            data.licenseHeading = licenseHeading;

        const auto readLines = [] (const juce::var& value)
        {
            juce::StringArray result;

            if (auto* array = value.getArray())
                for (auto& entry : *array)
                    result.add (entry.toString().trim());

            return result;
        };

        const auto fileCredits = readLines (parsed["credits"]);
        const auto fileLicense = readLines (parsed["license"]);

        if (fileCredits.size() > 0)
            data.credits = fileCredits;

        if (fileLicense.size() > 0)
            data.license = fileLicense;
    }
   #endif

    return data;
}
} // namespace schlag::credits

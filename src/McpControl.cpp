#include "McpControl.h"

#include "PluginProcessor.h"

#include "McpParameterTools.h"
#include "model/GuiState.h"
#include "model/Morph.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace
{
klangmcp::Tool makeTool(const char* name, const char* description,
                        juce::var schema)
{
    return klangmcp::Tool { name, description, std::move(schema) };
}

juce::var stepToVar(const schlag::StepData& step, bool on)
{
    auto* obj = new juce::DynamicObject();
    obj->setProperty("on", on);
    obj->setProperty("velocity", (int) step.velocity);
    obj->setProperty("note", (int) step.note);
    obj->setProperty("prob", (int) step.prob);
    obj->setProperty("flam", (int) step.flam);
    obj->setProperty("shift", (int) step.shift);

    juce::Array<juce::var> dest;
    dest.add((int) step.dest[0]);
    dest.add((int) step.dest[1]);
    obj->setProperty("dest", dest);

    juce::Array<juce::var> value;
    value.add((int) step.value[0]);
    value.add((int) step.value[1]);
    obj->setProperty("value", value);
    return juce::var(obj);
}

juce::var patternSummary(const schlag::PatternBytes& pattern, int index,
                         int kitPreset, const juce::String& kitName)
{
    auto* obj = new juce::DynamicObject();
    obj->setProperty("index", index);
    obj->setProperty("isEmpty", schlag::isEmpty(pattern));
    obj->setProperty("kitNumber", schlag::kitNumber(pattern));
    obj->setProperty("kitPreset", kitPreset);

    if (kitName.isNotEmpty())
        obj->setProperty("kitName", kitName);

    obj->setProperty("shuffle", (int) schlag::shuffleOf(pattern));

    juce::Array<juce::var> tracks;

    for (int track = 0; track < schlag::kNumTracks; ++track)
    {
        auto* trackObj = new juce::DynamicObject();
        trackObj->setProperty("track", track);
        trackObj->setProperty("length", (int) schlag::trackLength(pattern, track));

        juce::Array<juce::var> onSteps;
        for (int step = 0; step < schlag::kSteps; ++step)
            if (schlag::stepOn(pattern, track, step))
                onSteps.add(step);

        trackObj->setProperty("onSteps", onSteps);
        tracks.add(juce::var(trackObj));
    }

    obj->setProperty("tracks", tracks);
    return juce::var(obj);
}

juce::var patternDetails(const schlag::PatternBytes& pattern, int index,
                         int kitPreset, const juce::String& kitName)
{
    auto summary = patternSummary(pattern, index, kitPreset, kitName);
    auto* obj = summary.getDynamicObject();
    juce::Array<juce::var> tracks;

    for (int track = 0; track < schlag::kNumTracks; ++track)
    {
        auto* trackObj = new juce::DynamicObject();
        trackObj->setProperty("track", track);
        trackObj->setProperty("length", (int) schlag::trackLength(pattern, track));
        juce::Array<juce::var> steps;

        for (int step = 0; step < schlag::kSteps; ++step)
            steps.add(stepToVar(schlag::getStep(pattern, track, step),
                                schlag::stepOn(pattern, track, step)));

        trackObj->setProperty("steps", steps);
        tracks.add(juce::var(trackObj));
    }

    obj->setProperty("tracks", tracks);
    return juce::var(obj);
}

int parsePatternArg(const juce::DynamicObject* args, const char* key,
                    int fallback, int maxValue, bool& ok)
{
    if (args == nullptr || ! args->hasProperty(key))
        return fallback;

    const auto value = args->getProperty(key);

    if (! value.isDouble() && ! value.isInt())
    {
        ok = false;
        return fallback;
    }

    const int n = (int) value;

    if (n < 0 || n > maxValue)
    {
        ok = false;
        return fallback;
    }

    return n;
}
} // namespace

SchlagMcp::SchlagMcp(SchlagAudioProcessor& processorIn)
    : processor(processorIn)
{
}

SchlagMcp::~SchlagMcp()
{
    server.stop();
}

bool SchlagMcp::setEnabled(bool enabled)
{
    if (! enabled)
    {
        server.stop();
        lastError.clear();
       #if ! defined (SCHLAG_DISABLE_SAVED_UI_SETTINGS)
        schlag::writeGuiStateProperty("mcpEnabled", 0);
       #endif
        return true;
    }

    if (server.isRunning())
        return true;

    klangmcp::ServerCallbacks callbacks;
    callbacks.serverName = "SCHLAG";
   #if defined (SCHLAG_VERSION_STRING)
    callbacks.serverVersion = SCHLAG_VERSION_STRING;
   #else
    callbacks.serverVersion = "1.1.4";
   #endif
    callbacks.listTools = [this] { return buildTools(); };
    callbacks.callTool = [this](const juce::String& name,
                                const juce::var& arguments)
    {
        return callTool(name, arguments);
    };

    if (! server.start(kDefaultPort, std::move(callbacks)))
    {
        lastError = "Port " + juce::String(kDefaultPort)
                    + " is already in use";
        return false;
    }

    lastError.clear();
   #if ! defined (SCHLAG_DISABLE_SAVED_UI_SETTINGS)
    schlag::writeGuiStateProperty("mcpEnabled", 1);
   #endif
    return true;
}

juce::String SchlagMcp::getStatusText() const
{
    if (server.isRunning())
        return server.getUrl();

    if (lastError.isNotEmpty())
        return lastError;

    return "http://127.0.0.1:" + juce::String(kDefaultPort) + "/mcp";
}

klangmcp::ToolResult SchlagMcp::handleToolForTests(
    const juce::String& name, const juce::var& arguments)
{
    return callToolOnMessageThread(name, arguments);
}

std::vector<klangmcp::Tool> SchlagMcp::buildTools() const
{
    using namespace klangmcp;
    std::vector<Tool> tools;

    tools.push_back(makeTool(
        "get_info",
        "Return SCHLAG status: version, transport, active pattern, mute mask, "
        "levels, preset/pattern counts and the MCP endpoint.",
        schemaObject({})));

    tools.push_back(makeTool(
        "list_parameters",
        "List SCHLAG parameters with id, name, value, range and choices. "
        "Includes p0..p255 kit parameters and global/FX parameters.",
        schemaObject({
            { "filter", schemaString("Optional id/name substring filter") },
            { "includeChoices", schemaBool("Include choice names (default true)") }
        })));

    tools.push_back(makeTool(
        "get_parameter",
        "Return one parameter's current value and metadata.",
        schemaObject({ { "id", schemaString("Parameter id, e.g. p88 or masterVolume") } },
                     { "id" })));

    tools.push_back(makeTool(
        "set_parameter",
        "Set one parameter by id. Choice parameters accept the choice name or "
        "index, bools accept true/false, numbers accept actual values.",
        schemaObject({
            { "id", schemaString("Parameter id") },
            { "value", schemaString("Value (number, choice name, or true/false)") }
        }, { "id", "value" })));

    tools.push_back(makeTool(
        "set_parameters",
        "Set multiple parameters in one call. \"parameters\" is an array of "
        "{id,value} or an object mapping ids to values.",
        schemaObject({
            { "parameters", schemaAnyObject("Array or object of id/value pairs") }
        }, { "parameters" })));

    tools.push_back(makeTool(
        "list_presets",
        "List SCHLAG kits/presets (factory, library and user XML).",
        schemaObject({
            { "filter", schemaString("Optional name/folder substring filter") }
        })));

    tools.push_back(makeTool(
        "load_preset",
        "Load a kit/preset by index (from list_presets) or name. Applies kit "
        "follow when enabled (loads the associated pattern set/slot).",
        schemaObject({
            { "index", schemaNumber("Preset index from list_presets") },
            { "name", schemaString("Preset name (case-insensitive)") }
        })));

    tools.push_back(makeTool(
        "save_preset",
        "Save the current APVTS kit state as a user preset XML.",
        schemaObject({
            { "name", schemaString("Preset name") },
            { "description", schemaString("Optional description") },
            { "folder", schemaString("Optional relative folder under presets/") }
        }, { "name" })));

    tools.push_back(makeTool(
        "list_pattern_projects",
        "List built-in and user pattern sets (projects) loadable into the 64 "
        "pattern slots.",
        schemaObject({})));

    tools.push_back(makeTool(
        "load_pattern_project",
        "Load a pattern set/project (0..projectCount-1) into the 64 slots.",
        schemaObject({
            { "index", schemaNumber("Project index from list_pattern_projects") }
        }, { "index" })));

    tools.push_back(makeTool(
        "list_patterns",
        "List the 64 pattern slots with kit number/mapping, lengths, shuffle "
        "and active steps per track.",
        schemaObject({})));

    tools.push_back(makeTool(
        "get_pattern",
        "Return full pattern data: all 7 tracks x 64 steps with on/velocity/"
        "note/prob/flam/shift/dest/value.",
        schemaObject({
            { "index", schemaNumber("Pattern slot 0..63") }
        }, { "index" })));

    tools.push_back(makeTool(
        "set_pattern_step",
        "Edit one step of a pattern. Only supplied fields change; \"on\" "
        "toggles the trigger. dest1/dest2 are firmware lock destinations "
        "(-1 = off), value1/value2 are 0..127.",
        schemaObject({
            { "pattern", schemaNumber("Pattern slot 0..63") },
            { "track", schemaNumber("Track 0..6 (DR1..HIHAT)") },
            { "step", schemaNumber("Step 0..63") },
            { "on", schemaBool("Trigger active") },
            { "velocity", schemaNumber("1..127") },
            { "note", schemaNumber("0..127") },
            { "prob", schemaNumber("0..100") },
            { "flam", schemaNumber("0..5") },
            { "shift", schemaNumber("-7..7") },
            { "dest1", schemaNumber("-1..254") },
            { "dest2", schemaNumber("-1..254") },
            { "value1", schemaNumber("0..127") },
            { "value2", schemaNumber("0..127") }
        }, { "pattern", "track", "step" })));

    tools.push_back(makeTool(
        "set_pattern_track",
        "Edit track-level settings of a pattern: length, Euclid generator "
        "({length,steps,rotation}) or clear the track.",
        schemaObject({
            { "pattern", schemaNumber("Pattern slot 0..63") },
            { "track", schemaNumber("Track 0..6") },
            { "length", schemaNumber("Track length 1..64") },
            { "clear", schemaBool("Clear all steps of the track") },
            { "euclid", schemaAnyObject("{length,steps,rotation}") }
        }, { "pattern", "track" })));

    tools.push_back(makeTool(
        "set_pattern",
        "Pattern-wide actions: action = clear, double, halve, transpose "
        "(semitones), shuffle (value 0..127), kitNumber (0..254), "
        "kitPreset (preset index or -1).",
        schemaObject({
            { "pattern", schemaNumber("Pattern slot 0..63") },
            { "action", schemaString("clear|double|halve|transpose|shuffle|kitNumber|kitPreset") },
            { "semitones", schemaNumber("-24..24 for transpose") },
            { "value", schemaNumber("Value for shuffle (0..127) or kitNumber (0..254)") },
            { "kitPreset", schemaNumber("Preset index or -1") }
        }, { "pattern", "action" })));

    tools.push_back(makeTool(
        "set_active_pattern",
        "Select the active pattern slot (0..63). immediate=true switches even "
        "while the sequencer is running.",
        schemaObject({
            { "index", schemaNumber("Pattern slot 0..63") },
            { "immediate", schemaBool("Switch immediately (default true)") }
        }, { "index" })));

    tools.push_back(makeTool(
        "get_mutes",
        "Return the 7 track mute bits and per-track states.",
        schemaObject({})));

    tools.push_back(makeTool(
        "set_track_mute",
        "Mute or unmute one track (0..6).",
        schemaObject({
            { "track", schemaNumber("Track 0..6") },
            { "muted", schemaBool("Mute state") }
        }, { "track", "muted" })));

    tools.push_back(makeTool(
        "save_pattern_set",
        "Save the current 64 pattern slots as a named user pattern set.",
        schemaObject({ { "name", schemaString("Pattern set name") } }, { "name" })));

    tools.push_back(makeTool(
        "trigger_voice",
        "Trigger a drum voice immediately (0..6 = DR1, DR2, DR3, SNR, CYM, "
        "CL HH, OP HH).",
        schemaObject({
            { "voice", schemaNumber("Voice 0..6") },
            { "velocity", schemaNumber("Velocity 1..127 (default 100)") }
        }, { "voice" })));

    tools.push_back(makeTool(
        "set_transport_playing",
        "Start or stop the internal sequencer transport (host transport wins "
        "while the DAW is playing).",
        schemaObject({ { "playing", schemaBool("Playing") } }, { "playing" })));

    tools.push_back(makeTool(
        "set_recording",
        "Enable or disable step recording into the active pattern.",
        schemaObject({ { "on", schemaBool("Recording enabled") } }, { "on" })));

    tools.push_back(makeTool(
        "note_on",
        "Send a MIDI note-on to SCHLAG (channel 1..16, note 0..127, velocity).",
        schemaObject({
            { "note", schemaNumber("MIDI note 0..127") },
            { "velocity", schemaNumber("Velocity 1..127 (default 100)") },
            { "channel", schemaNumber("MIDI channel 1..16 (default 1)") }
        }, { "note" })));

    tools.push_back(makeTool(
        "note_off",
        "Send a MIDI note-off to SCHLAG.",
        schemaObject({
            { "note", schemaNumber("MIDI note 0..127") },
            { "channel", schemaNumber("MIDI channel 1..16 (default 1)") }
        }, { "note" })));

    tools.push_back(makeTool(
        "all_notes_off",
        "Send all-notes-off on all MIDI channels.",
        schemaObject({})));

    return tools;
}

klangmcp::ToolResult SchlagMcp::callTool(const juce::String& name,
                                         const juce::var& arguments)
{
    klangmcp::ToolResult result;

    if (! klangmcp::dispatchToMessageThread(
            [this, name, arguments, &result]
            {
                result = callToolOnMessageThread(name, arguments);
            }))
        return klangmcp::ToolResult::error(
            "Message thread timeout while handling " + name);

    return result;
}

klangmcp::ToolResult SchlagMcp::callToolOnMessageThread(
    const juce::String& name, const juce::var& arguments)
{
    using namespace klangmcp;
    auto& apvts = processor.getAPVTS();
    auto* args = arguments.getDynamicObject();
    auto* model = processor.getPatternModel();
    auto* presets = processor.getPresetManager();

    if (name == "get_info")
    {
        auto* obj = new juce::DynamicObject();
        obj->setProperty("product", "SCHLAG");
       #if defined (SCHLAG_VERSION_STRING)
        obj->setProperty("version", SCHLAG_VERSION_STRING);
       #else
        obj->setProperty("version", "1.1.4");
       #endif
        obj->setProperty("sampleRate", processor.getHostSampleRate());
        obj->setProperty("outputLevel", (double) processor.getOutputLevel());
        obj->setProperty("activePattern",
                         (int) model->activePattern());
        obj->setProperty("pendingPattern",
                         (int) model->pendingPattern());
        obj->setProperty("sequencerRunning", model->isRunning());
        obj->setProperty("transportPlaying", processor.isTransportPlaying());
        obj->setProperty("recording", processor.isRecording());
        obj->setProperty("mutes", (int) model->mutes.load());
        obj->setProperty("parameterCount",
                         (int) apvts.processor.getParameters().size());
        obj->setProperty("presetCount", (int) presets->getPresets().size());
        obj->setProperty("patternProjectCount", presets->projectCount());
        obj->setProperty("mcpEnabled", isEnabled());
        obj->setProperty("mcpUrl", getStatusText());

        juce::Array<juce::var> mutes;
        for (int track = 0; track < schlag::kNumTracks; ++track)
            mutes.add(processor.isTrackMuted(track));
        obj->setProperty("trackMutes", mutes);

        juce::Array<juce::var> levels;
        for (int voice = 0; voice < 6; ++voice)
            levels.add((double) processor.getVoiceLevel(voice));
        obj->setProperty("voiceLevels", levels);

        return ToolResult::okJson(juce::var(obj));
    }

    if (name == "list_parameters")
    {
        const auto filter = args != nullptr
                                ? args->getProperty("filter").toString()
                                : juce::String();
        const bool includeChoices =
            args == nullptr
                ? true
                : (args->hasProperty("includeChoices")
                       ? (bool) args->getProperty("includeChoices")
                       : true);
        auto* obj = new juce::DynamicObject();
        obj->setProperty("parameters",
                         allParametersInfo(apvts, filter, includeChoices));
        return ToolResult::okJson(juce::var(obj));
    }

    if (name == "get_parameter")
    {
        const auto id = args != nullptr
                            ? args->getProperty("id").toString()
                            : juce::String();

        if (auto* param = findParameter(apvts, id))
            return ToolResult::okJson(parameterInfo(*param, true));

        return ToolResult::error("Unknown parameter: " + id);
    }

    if (name == "set_parameter")
    {
        const auto id = args != nullptr
                            ? args->getProperty("id").toString()
                            : juce::String();

        if (id.isEmpty())
            return ToolResult::error("Missing parameter id");

        const auto result =
            setParametersResult(apvts, id, args->getProperty("value"));
        apvts.copyState();

        if (! (bool) result["ok"])
            return ToolResult::error(result["error"].toString());

        return ToolResult::okJson(result);
    }

    if (name == "set_parameters")
    {
        auto result = applyParameterBatch(apvts, arguments);

        if (! result.isError)
            apvts.copyState();

        return result;
    }

    if (name == "list_presets")
    {
        presets->rescan();
        const auto filter = args != nullptr
                                ? args->getProperty("filter")
                                      .toString()
                                      .trim()
                                      .toLowerCase()
                                : juce::String();
        const auto& list = presets->getPresets();
        juce::Array<juce::var> outArray;

        for (int i = 0; i < (int) list.size(); ++i)
        {
            const auto& info = list[(size_t) i];

            if (filter.isNotEmpty()
                && ! info.name.toLowerCase().contains(filter)
                && ! info.folder.toLowerCase().contains(filter)
                && ! info.bank.toLowerCase().contains(filter))
                continue;

            auto* obj = new juce::DynamicObject();
            obj->setProperty("index", i);
            obj->setProperty("name", info.name);
            obj->setProperty("folder", info.folder);
            obj->setProperty("bank", info.bank);
            obj->setProperty("description", info.description);
            obj->setProperty("kitIndex", info.kitIndex);

            const char* kind = "user";
            if (info.kind == schlag::PresetInfo::Kind::InitKit)
                kind = "init";
            else if (info.kind == schlag::PresetInfo::Kind::FactoryKit)
                kind = "factory";
            else if (info.kind == schlag::PresetInfo::Kind::LibraryKit)
                kind = "library";

            obj->setProperty("kind", kind);

            if (info.kind == schlag::PresetInfo::Kind::UserPreset)
                obj->setProperty("file", info.file.getFullPathName());

            outArray.add(juce::var(obj));
        }

        auto* out = new juce::DynamicObject();
        out->setProperty("presets", outArray);
        out->setProperty("count", (int) list.size());
        return ToolResult::okJson(juce::var(out));
    }

    if (name == "load_preset")
    {
        presets->rescan();
        int index = -1;

        if (args != nullptr)
        {
            if (args->hasProperty("index"))
                index = (int) args->getProperty("index");

            if (index < 0 && args->hasProperty("name"))
                index = presets->findPresetIndexByName(
                    args->getProperty("name").toString());
        }

        const auto& list = presets->getPresets();

        if (index < 0 || index >= (int) list.size())
            return ToolResult::error("Preset not found");

        if (! presets->loadPreset(index, apvts))
            return ToolResult::error("Preset could not be loaded");

        // Match the editor's main preset load: map embedded kits to the
        // morphKitA selection and reset the morph amounts.
        const auto& info = list[(size_t) index];
        int morphChoice = -1;

        if (info.kind == schlag::PresetInfo::Kind::InitKit)
            morphChoice = 0;
        else if (info.kitIndex >= 0)
            morphChoice = info.kitIndex + 1;

        if (morphChoice >= 0)
            if (auto* kitA = dynamic_cast<juce::AudioParameterChoice*>(
                    apvts.getParameter("morphKitA")))
                if (morphChoice < kitA->choices.size()
                    && kitA->getIndex() != morphChoice)
                    kitA->setValueNotifyingHost(
                        kitA->convertTo0to1((float) morphChoice));

        schlag::resetMorphAmounts(apvts);

        // Kit follow: selecting a preset also loads its associated pattern
        // set/slot when kitFollow is enabled.
        const auto* kitFollow = apvts.getRawParameterValue("kitFollow");
        const bool followPattern =
            kitFollow == nullptr || kitFollow->load() > 0.5f;
        const auto locations = presets->getPatternLocationsForPreset(index);

        if (followPattern && ! locations.empty())
        {
            bool ok = true;

            if (model->loadedProject() != locations.front().project)
                ok = presets->loadProjectPatterns(locations.front().project,
                                                  *model);

            if (ok)
                model->requestPattern(locations.front().slot, true);
        }

        apvts.copyState();

        auto* obj = new juce::DynamicObject();
        obj->setProperty("loaded", true);
        obj->setProperty("index", index);
        obj->setProperty("name", info.name);
        return ToolResult::okJson(juce::var(obj));
    }

    if (name == "save_preset")
    {
        const auto nameArg = args != nullptr
                                 ? args->getProperty("name").toString().trim()
                                 : juce::String();

        if (nameArg.isEmpty())
            return ToolResult::error("Missing preset name");

        const auto description = args != nullptr
                                     ? args->getProperty("description")
                                           .toString()
                                           .trim()
                                     : juce::String();
        const auto folder = args != nullptr
                                ? args->getProperty("folder").toString().trim()
                                : juce::String();
        const int index =
            presets->saveUserPreset(nameArg, apvts, description, folder);

        if (index < 0)
            return ToolResult::error("Could not save preset");

        auto* obj = new juce::DynamicObject();
        obj->setProperty("saved", true);
        obj->setProperty("index", index);
        obj->setProperty("name", nameArg);
        return ToolResult::okJson(juce::var(obj));
    }

    if (name == "list_pattern_projects")
    {
        presets->rescan();
        juce::Array<juce::var> projects;
        const int count = presets->projectCount();

        for (int i = 0; i < count; ++i)
        {
            auto* obj = new juce::DynamicObject();
            obj->setProperty("index", i);
            obj->setProperty("name", presets->projectName(i));
            obj->setProperty("nonEmptyPatterns",
                             presets->projectNonEmptyPatterns(i));
            obj->setProperty(
                "builtIn",
                i < schlag::PresetManager::getProjectCount());
            projects.add(juce::var(obj));
        }

        auto* out = new juce::DynamicObject();
        out->setProperty("projects", projects);
        out->setProperty("count", count);
        out->setProperty("builtInCount",
                         schlag::PresetManager::getProjectCount());
        return ToolResult::okJson(juce::var(out));
    }

    if (name == "load_pattern_project")
    {
        int index = -1;

        if (args != nullptr && args->hasProperty("index"))
            index = (int) args->getProperty("index");

        if (index < 0 || index >= presets->projectCount())
            return ToolResult::error("Pattern project index out of range");

        if (! presets->loadProjectPatterns(index, *model))
            return ToolResult::error("Pattern project could not be loaded");

        auto* obj = new juce::DynamicObject();
        obj->setProperty("loaded", true);
        obj->setProperty("index", index);
        obj->setProperty("name", presets->projectName(index));
        return ToolResult::okJson(juce::var(obj));
    }

    if (name == "list_patterns")
    {
        const auto kitPresets = model->getPatternKitPresets();
        const auto& presetList = presets->getPresets();
        juce::Array<juce::var> patterns;
        std::lock_guard<std::mutex> lock(model->getMutex());

        for (int i = 0; i < schlag::kNumPatterns; ++i)
        {
            const int kitPreset = kitPresets[(size_t) i];
            juce::String kitName;

            if (kitPreset >= 0 && kitPreset < (int) presetList.size())
                kitName = presetList[(size_t) kitPreset].name;

            patterns.add(patternSummary(model->pattern(i), i, kitPreset,
                                        kitName));
        }

        auto* out = new juce::DynamicObject();
        out->setProperty("patterns", patterns);
        out->setProperty("activePattern", (int) model->activePattern());
        out->setProperty("pendingPattern", (int) model->pendingPattern());
        out->setProperty("mutes", (int) model->mutes.load());
        return ToolResult::okJson(juce::var(out));
    }

    if (name == "get_pattern")
    {
        int index = -1;

        if (args != nullptr && args->hasProperty("index"))
            index = (int) args->getProperty("index");

        if (index < 0 || index >= schlag::kNumPatterns)
            return ToolResult::error("Pattern index out of range (0..63)");

        const auto kitPresets = model->getPatternKitPresets();
        const int kitPreset = kitPresets[(size_t) index];
        const auto& presetList = presets->getPresets();
        juce::String kitName;

        if (kitPreset >= 0 && kitPreset < (int) presetList.size())
            kitName = presetList[(size_t) kitPreset].name;

        schlag::PatternBytes copy;
        {
            std::lock_guard<std::mutex> lock(model->getMutex());
            copy = model->pattern(index);
        }

        return ToolResult::okJson(
            patternDetails(copy, index, kitPreset, kitName));
    }

    if (name == "set_pattern_step")
    {
        bool ok = true;
        const int patternIndex =
            parsePatternArg(args, "pattern", -1, schlag::kNumPatterns - 1, ok);
        const int track =
            parsePatternArg(args, "track", -1, schlag::kNumTracks - 1, ok);
        const int step =
            parsePatternArg(args, "step", -1, schlag::kSteps - 1, ok);

        if (! ok || patternIndex < 0 || track < 0 || step < 0)
            return ToolResult::error(
                "pattern (0..63), track (0..6) and step (0..63) are required");

        const auto apply = [&](schlag::PatternBytes& pattern)
        {
            schlag::StepData data = schlag::getStep(pattern, track, step);
            bool shouldBeOn = schlag::stepOn(pattern, track, step);

            const auto setInt = [args](const char* key, int& target,
                                       int minValue, int maxValue)
            {
                if (args == nullptr || ! args->hasProperty(key))
                    return;

                const auto value = args->getProperty(key);

                if (value.isDouble() || value.isInt())
                    target = juce::jlimit(minValue, maxValue,
                                          (int) value);
            };

            if (args != nullptr && args->hasProperty("on"))
                shouldBeOn = (bool) args->getProperty("on");

            int velocity = data.velocity;
            int note = data.note;
            int prob = data.prob;
            int flam = data.flam;
            int shift = data.shift;
            int dest1 = data.dest[0];
            int dest2 = data.dest[1];
            int value1 = data.value[0];
            int value2 = data.value[1];

            setInt("velocity", velocity, 1, 127);
            setInt("note", note, 0, 127);
            setInt("prob", prob, 0, 100);
            setInt("flam", flam, 0, 5);
            setInt("shift", shift, -7, 7);
            setInt("dest1", dest1, -1, 254);
            setInt("dest2", dest2, -1, 254);
            setInt("value1", value1, 0, 127);
            setInt("value2", value2, 0, 127);

            if (args != nullptr && args->hasProperty("dest"))
                if (auto* arr = args->getProperty("dest").getArray())
                {
                    if (arr->size() > 0)
                        dest1 = juce::jlimit(-1, 254, (int) (*arr)[0]);
                    if (arr->size() > 1)
                        dest2 = juce::jlimit(-1, 254, (int) (*arr)[1]);
                }

            if (args != nullptr && args->hasProperty("value"))
                if (auto* arr = args->getProperty("value").getArray())
                {
                    if (arr->size() > 0)
                        value1 = juce::jlimit(0, 127, (int) (*arr)[0]);
                    if (arr->size() > 1)
                        value2 = juce::jlimit(0, 127, (int) (*arr)[1]);
                }

            data.velocity = (uint8_t) velocity;
            data.note = (uint8_t) note;
            data.prob = (uint8_t) prob;
            data.flam = (uint8_t) flam;
            data.shift = (int8_t) shift;
            data.dest = { dest1, dest2 };
            data.value = { (uint8_t) value1, (uint8_t) value2 };
            schlag::setStep(pattern, track, step, data);

            if (shouldBeOn != schlag::stepOn(pattern, track, step))
                schlag::toggleStep(pattern, track, step);
        };

        bool changed = false;
        {
            std::lock_guard<std::mutex> lock(model->getMutex());
            auto copy = model->pattern(patternIndex);
            apply(copy);
            changed = copy != model->pattern(patternIndex);
        }

        if (changed)
        {
            model->beginEdit(patternIndex);
            {
                std::lock_guard<std::mutex> lock(model->getMutex());
                apply(model->pattern(patternIndex));
            }
            model->markDirty(patternIndex);
        }

        schlag::PatternBytes copy;
        {
            std::lock_guard<std::mutex> lock(model->getMutex());
            copy = model->pattern(patternIndex);
        }

        auto* out = new juce::DynamicObject();
        out->setProperty("changed", changed);
        out->setProperty("pattern", patternIndex);
        out->setProperty("track", track);
        out->setProperty("step", step);
        out->setProperty("stepData",
                         stepToVar(schlag::getStep(copy, track, step),
                                   schlag::stepOn(copy, track, step)));
        return ToolResult::okJson(juce::var(out));
    }

    if (name == "set_pattern_track")
    {
        bool ok = true;
        const int patternIndex =
            parsePatternArg(args, "pattern", -1, schlag::kNumPatterns - 1, ok);
        const int track =
            parsePatternArg(args, "track", -1, schlag::kNumTracks - 1, ok);

        if (! ok || patternIndex < 0 || track < 0)
            return ToolResult::error("pattern (0..63) and track (0..6) required");

        const auto apply = [&](schlag::PatternBytes& pattern)
        {
            if (args != nullptr && (bool) args->getProperty("clear"))
                schlag::clearTrack(pattern, track);

            if (args != nullptr && args->hasProperty("length"))
                schlag::setTrackLength(
                    pattern, track,
                    (uint8_t) juce::jlimit(1, 64,
                                           (int) args->getProperty("length")));

            if (args != nullptr && args->hasProperty("euclid"))
                if (auto* eu = args->getProperty("euclid").getDynamicObject())
                {
                    schlag::Euclid e;
                    e.length = (uint8_t) juce::jlimit(
                        1, 64, (int) eu->getProperty("length"));
                    e.steps = (uint8_t) juce::jlimit(
                        1, (int) e.length, (int) eu->getProperty("steps"));
                    e.rotation = (uint8_t) juce::jlimit(
                        0, 15, (int) eu->getProperty("rotation"));
                    schlag::applyEuclid(pattern, track, e);
                }
        };

        bool changed = false;
        {
            std::lock_guard<std::mutex> lock(model->getMutex());
            auto copy = model->pattern(patternIndex);
            apply(copy);
            changed = copy != model->pattern(patternIndex);
        }

        if (changed)
        {
            model->beginEdit(patternIndex);
            {
                std::lock_guard<std::mutex> lock(model->getMutex());
                apply(model->pattern(patternIndex));
            }
            model->markDirty(patternIndex);
        }

        schlag::PatternBytes copy;
        {
            std::lock_guard<std::mutex> lock(model->getMutex());
            copy = model->pattern(patternIndex);
        }

        auto* out = new juce::DynamicObject();
        out->setProperty("changed", changed);
        out->setProperty("pattern", patternIndex);
        out->setProperty("track", track);
        out->setProperty("length", (int) schlag::trackLength(copy, track));
        juce::Array<juce::var> onSteps;

        for (int step = 0; step < schlag::kSteps; ++step)
            if (schlag::stepOn(copy, track, step))
                onSteps.add(step);

        out->setProperty("onSteps", onSteps);
        return ToolResult::okJson(juce::var(out));
    }

    if (name == "set_pattern")
    {
        bool ok = true;
        const int patternIndex =
            parsePatternArg(args, "pattern", -1, schlag::kNumPatterns - 1, ok);
        const auto action = args != nullptr
                                ? args->getProperty("action")
                                      .toString()
                                      .trim()
                                      .toLowerCase()
                                : juce::String();

        if (! ok || patternIndex < 0 || action.isEmpty())
            return ToolResult::error("pattern (0..63) and action are required");

        const auto apply = [&](schlag::PatternBytes& pattern)
        {
            if (action == "clear")
                schlag::clearPattern(pattern);
            else if (action == "double")
                schlag::doublePattern(pattern);
            else if (action == "halve")
                schlag::halvePattern(pattern);
            else if (action == "transpose")
                schlag::transposeNotes(
                    pattern,
                    juce::jlimit(-24, 24,
                                 (int) args->getProperty("semitones")));
            else if (action == "shuffle")
                schlag::setShuffle(
                    pattern,
                    (uint8_t) juce::jlimit(
                        0, 127, (int) args->getProperty("value")));
            else if (action == "kitnumber")
            {
                const int kit = juce::jlimit(
                    0, 254, (int) args->getProperty("value"));
                schlag::setKitNumber(pattern, kit);
                model->setPatternKitPreset(patternIndex, -1);
            }
            else if (action == "kitpreset")
            {
                model->setPatternKitPreset(
                    patternIndex,
                    juce::jlimit(-1, (int) presets->getPresets().size() - 1,
                                 (int) args->getProperty("kitPreset")));
            }
        };

        if (action == "kitpreset")
        {
            auto* out = new juce::DynamicObject();
            out->setProperty("changed", true);
            out->setProperty("pattern", patternIndex);
            out->setProperty("kitPreset",
                             model->getPatternKitPresets()[(size_t) patternIndex]);
            return ToolResult::okJson(juce::var(out));
        }

        bool changed = false;
        {
            std::lock_guard<std::mutex> lock(model->getMutex());
            auto copy = model->pattern(patternIndex);
            apply(copy);
            changed = copy != model->pattern(patternIndex);
        }

        if (changed)
        {
            model->beginEdit(patternIndex);
            {
                std::lock_guard<std::mutex> lock(model->getMutex());
                apply(model->pattern(patternIndex));
            }
            model->markDirty(patternIndex);
        }

        schlag::PatternBytes copy;
        int kitPreset = -1;
        {
            std::lock_guard<std::mutex> lock(model->getMutex());
            copy = model->pattern(patternIndex);
        }
        kitPreset = model->getPatternKitPresets()[(size_t) patternIndex];

        auto* out = new juce::DynamicObject();
        out->setProperty("changed", changed);
        out->setProperty("pattern", patternIndex);
        out->setProperty("summary",
                         patternSummary(copy, patternIndex, kitPreset, {}));
        return ToolResult::okJson(juce::var(out));
    }

    if (name == "set_active_pattern")
    {
        int index = -1;

        if (args != nullptr && args->hasProperty("index"))
            index = (int) args->getProperty("index");

        if (index < 0 || index >= schlag::kNumPatterns)
            return ToolResult::error("Pattern index out of range (0..63)");

        const bool immediate =
            args == nullptr || ! args->hasProperty("immediate")
                || (bool) args->getProperty("immediate");
        model->requestPattern(index, immediate);

        auto* out = new juce::DynamicObject();
        out->setProperty("requested", index);
        out->setProperty("pendingPattern", (int) model->pendingPattern());
        out->setProperty("activePattern", (int) model->activePattern());
        return ToolResult::okJson(juce::var(out));
    }

    if (name == "get_mutes")
    {
        auto* out = new juce::DynamicObject();
        const int mask = (int) model->mutes.load();
        out->setProperty("mutes", mask);
        juce::Array<juce::var> tracks;
        for (int track = 0; track < schlag::kNumTracks; ++track)
            tracks.add(processor.isTrackMuted(track));
        out->setProperty("tracks", tracks);
        return ToolResult::okJson(juce::var(out));
    }

    if (name == "set_track_mute")
    {
        const int track = args != nullptr ? (int) args->getProperty("track") : -1;

        if (track < 0 || track >= schlag::kNumTracks)
            return ToolResult::error("track must be 0..6");

        const bool muted =
            args != nullptr && (bool) args->getProperty("muted");
        processor.setTrackMuted(track, muted);

        auto* out = new juce::DynamicObject();
        out->setProperty("track", track);
        out->setProperty("muted", muted);
        out->setProperty("mutes", (int) model->mutes.load());
        return ToolResult::okJson(juce::var(out));
    }

    if (name == "save_pattern_set")
    {
        const auto nameArg = args != nullptr
                                 ? args->getProperty("name").toString().trim()
                                 : juce::String();

        if (nameArg.isEmpty())
            return ToolResult::error("Missing pattern set name");

        const int index = presets->saveUserPatternSet(nameArg, *model);

        if (index < 0)
            return ToolResult::error("Could not save pattern set");

        auto* obj = new juce::DynamicObject();
        obj->setProperty("saved", true);
        obj->setProperty("projectIndex", index);
        obj->setProperty("name", nameArg);
        return ToolResult::okJson(juce::var(obj));
    }

    if (name == "trigger_voice")
    {
        const int voice = args != nullptr ? (int) args->getProperty("voice") : -1;

        if (voice < 0 || voice > 6)
            return ToolResult::error("voice must be 0..6");

        const int velocity = juce::jlimit(
            1, 127,
            args != nullptr && args->hasProperty("velocity")
                ? (int) args->getProperty("velocity")
                : 100);
        processor.triggerVoice(voice, (uint8_t) velocity);

        auto* obj = new juce::DynamicObject();
        obj->setProperty("triggered", true);
        obj->setProperty("voice", voice);
        obj->setProperty("velocity", velocity);
        return ToolResult::okJson(juce::var(obj));
    }

    if (name == "set_transport_playing")
    {
        const bool playing = args != nullptr && (bool) args->getProperty("playing");
        processor.setTransportPlaying(playing);

        auto* obj = new juce::DynamicObject();
        obj->setProperty("playing", playing);
        return ToolResult::okJson(juce::var(obj));
    }

    if (name == "set_recording")
    {
        const bool on = args != nullptr && (bool) args->getProperty("on");
        processor.setRecording(on);

        auto* obj = new juce::DynamicObject();
        obj->setProperty("recording", processor.isRecording());
        return ToolResult::okJson(juce::var(obj));
    }

    if (name == "note_on" || name == "note_off")
    {
        int note = 60;
        int velocity = 100;
        int channel = 1;

        if (args != nullptr)
        {
            note = (int) args->getProperty("note");
            velocity = args->hasProperty("velocity")
                           ? (int) args->getProperty("velocity")
                           : 100;
            channel = args->hasProperty("channel")
                          ? (int) args->getProperty("channel")
                          : 1;
        }

        if (note < 0 || note > 127)
            return ToolResult::error("note must be 0..127");

        channel = juce::jlimit(1, 16, channel);

        if (name == "note_on")
        {
            velocity = juce::jlimit(1, 127, velocity);
            processor.injectMcpMidiMessage(
                juce::MidiMessage::noteOn(channel, note,
                                          (juce::uint8) velocity));
        }
        else
        {
            processor.injectMcpMidiMessage(
                juce::MidiMessage::noteOff(channel, note));
        }

        auto* obj = new juce::DynamicObject();
        obj->setProperty("sent", true);
        obj->setProperty("note", note);
        obj->setProperty("channel", channel);

        if (name == "note_on")
            obj->setProperty("velocity", velocity);

        return ToolResult::okJson(juce::var(obj));
    }

    if (name == "all_notes_off")
    {
        for (int channel = 1; channel <= 16; ++channel)
            processor.injectMcpMidiMessage(
                juce::MidiMessage::allNotesOff(channel));

        auto* obj = new juce::DynamicObject();
        obj->setProperty("ok", true);
        return ToolResult::okJson(juce::var(obj));
    }

    return ToolResult::error("Unknown tool: " + name);
}

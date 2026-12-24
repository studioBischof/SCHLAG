#pragma once

// Preset / kit browser model:
//  - Init Kit and the 134 embedded factory kits (src/PresetData.h):
//    11 ELABS kits + 85 LXR02 (raw FACTORY) + 29 LXR01 (raw SDCARDIMAGE)
//    + 9 TR-Patches (presets/TR-Patches, Björn Fogelberg).
//    USER, HRTL DLC and UNTZKITS are NOT embedded; they are user-folder
//    presets only (XML under Documents/SCHLAG/presets/<folder>/).
//  - presets saved as XML in Documents/SCHLAG/presets
//  - pattern sets imported from the ELABS RLX projects (PatV03, embedded as
//    SchlagPatterns binary data) that can be loaded into the PatternModel
//
// A kit / preset carries the APVTS parameter state (sound + FX + master);
// patterns live in the session state (host project) or in a pattern set.

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <atomic>
#include <functional>
#include <vector>

#include "PatternModel.h"

namespace schlag
{
struct PresetInfo
{
    enum class Kind
    {
        InitKit,
        FactoryKit, // ELABS factory kit (embedded)
        LibraryKit, // imported ELABS RLX library kit (embedded)
        UserPreset  // XML file in Documents/SCHLAG/presets
    };

    Kind kind = Kind::InitKit;
    int kitIndex = -1; // index into schlagpreset::kKitData for FactoryKit / LibraryKit
    juce::String folder;    // top-level menu group ("Factory", "ELABS", "User Presets", "My Presets")
    juce::String bank;      // original library bank of an imported user preset (nested submenu)
    juce::String name;
    juce::File file; // UserPreset only
    juce::String folderKey; // UserPreset only: relative subfolder under the presets root ("" = root)
    juce::String description; // optional description shown in the preset browser / tooltip
    bool hasOverride = false; // embedded preset only: user override XML exists under .factory_overrides
};

class PresetManager
{
public:
    // userFolderOverride is for tests; default = Documents/SCHLAG/presets.
    explicit PresetManager (juce::File userFolderOverride = {});

    const std::vector<PresetInfo>& getPresets() const { return presets; }

    // True while loadPreset() is applying parameters. Used by the processor's
    // morphKitA listener to ignore parameter callbacks caused by a preset load
    // (especially apvts.replaceState() in loadUserFile()).
    bool isLoading() const noexcept { return presetsLoading.load (std::memory_order_acquire); }

    juce::File getUserFolder() const;
    void ensureUserFolder() const;
    void revealUserFolder() const;

    // Rebuilds the preset list (factory kits + user preset files).
    void rescan();

    // Called after a preset load replaced the APVTS state (so the processor
    // can refresh its own Catalyst morph target snapshot from apvts.state).
    std::function<void()> onMorphTargetChanged;

    // Loads a preset into the APVTS (kit params p<idx> or a stored user preset).
    bool loadPreset (int index, juce::AudioProcessorValueTreeState& apvts) const;

    // Loads only one voice (0 = Drum 1 .. 5 = Hihat) from a preset, leaving
    // all other voices, master/FX and custom settings untouched.
    bool loadPresetVoice (int index, int voice,
                          juce::AudioProcessorValueTreeState& apvts) const;

    // Renames a user preset file (name attribute + file name) and rescans.
    // Returns the new preset index or -1 on failure / name collision.
    int renameUserPreset (const juce::File& file, const juce::String& newName);

    // Import presets into the user preset folder. Accepts native SCHLAG XML
    // presets and LXR kit files (.SND, 8-byte name + 247 parameter bytes;
    // LXR-01 files are zero-padded). .SND conversion needs the APVTS so the
    // imported preset stores the current non-kit parameters around the kit.
    // Returns the new preset index (or -1) for a single preset, and the number
    // of imported presets for a folder. Relative subfolders are preserved.
    int importPresetFile (const juce::File& sourceFile, const juce::String& folderKey,
                          juce::AudioProcessorValueTreeState* apvts = nullptr);
    int importPresetFolder (const juce::File& sourceFolder, const juce::String& folderKey,
                            juce::AudioProcessorValueTreeState* apvts = nullptr);

    // Imports an LXR-01 (including the Catalyst Edition) SD-card folder:
    //  - .SND kits become user presets (existing kit names are skipped),
    //  - .ALL/.PRF files also import their embedded kit and their 8-pattern
    //    set,
    //  - .PAT pattern sets are converted to LXR-02 PatV03 patterns and stored
    //    as user pattern sets under .pattern_sets.
    // Each pattern set becomes one user project whose 8 slots match the
    // LXR-01 pattern numbers 0..7 and whose kit marker maps all slots to the
    // kit name from the neighbouring Pxxx.SND / embedded .ALL/.PRF kit.
    // Returns the number of imported kits plus user pattern sets.
    int importLxr01Folder (const juce::File& sourceFolder, const juce::String& folderKey,
                           juce::AudioProcessorValueTreeState* apvts = nullptr);

    // Saves the current APVTS state as a user preset. folderKey is a relative
    // subfolder under the user presets folder ("" = root). Same name in the
    // same folder overwrites; an optional description is stored in the XML.
    // Returns the preset index after rescanning, or -1 on failure.
    int saveUserPreset (const juce::String& name, juce::AudioProcessorValueTreeState& apvts,
                        const juce::String& description = {},
                        const juce::String& folderKey = {});
    // Overwrites an existing user preset file (used by the Save dialog).
    int saveUserPresetToFile (const juce::File& file, const juce::String& name,
                              juce::AudioProcessorValueTreeState& apvts,
                              const juce::String& description = {});

    // Overwrites an embedded factory/library preset with the current APVTS
    // state. The override XML is stored under
    // Documents/SCHLAG/presets/.factory_overrides/ (deterministic file name:
    // init-kit.xml or kit-<kitIndex>.xml), so the preset stays in its factory
    // folder/name and no user preset is created. Returns the preset index
    // after rescanning (or -1 when presetIndex is not an embedded preset or
    // writing fails).
    int saveFactoryPresetOverride (int presetIndex,
                                   juce::AudioProcessorValueTreeState& apvts,
                                   const juce::String& description = {});

    // Deletes the override XML of an embedded preset (if any) and rescans, so
    // the preset loads its embedded factory state again. Returns true when
    // presetIndex is a valid embedded preset.
    bool resetFactoryPreset (int presetIndex);

    // Path of the override XML for an embedded preset (empty for user presets).
    juce::File getFactoryOverrideFile (int presetIndex) const;

    // Saves the current 64 pattern slots (and their kit-name mapping) as a
    // named user pattern set under Documents/SCHLAG/presets/.pattern_sets.
    // A set with the same name is overwritten. Returns the project index
    // (PresetManager::getProjectCount() + user index) or -1 on failure/empty.
    int saveUserPatternSet (const juce::String& name, PatternModel& model);

    // "Save what you hear": bakes the active morph (morph > 0 or any voiceMorphN > 0, kit B
    // from morphKitB) into the p<idx> parameters, resets the morph amounts to 0 and saves
    // the result as a user preset. Returns the new preset index or -1.
    int saveMorphPreset (const juce::String& name, juce::AudioProcessorValueTreeState& apvts);

    // Preset index of an embedded / user kit with that name (trimmed, case
    // insensitive); -1 when no preset matches. Used by pattern -> kit follow.
    int findPresetIndexByName (const juce::String& name) const;

    // Resolves a morph-kit index (0 = Init Kit, 1..kKitCount = embedded kit
    // order of morphPresetNames()/embeddedPresetKitData()) to the current
    // getPresets() index.
    int findPresetIndexForEmbeddedKit (int embeddedPresetIndex) const;

    // Kit-follow: loads the kit mapped to a pattern slot (from the loaded
    // pattern set) into the APVTS. Returns false when no kit is mapped.
    bool loadPatternKit (int patternNr, const PatternModel& model,
                         juce::AudioProcessorValueTreeState& apvts) const;

    // Preset -> pattern: the project set and slot whose kit name matches a
    // preset kit (built-in ELABS/ENTROPIA or an imported library project).
    struct PatternLocation
    {
        int project = -1;
        int slot = -1;
        bool isValid() const { return project >= 0 && slot >= 0; }
    };
    PatternLocation getPatternLocationForPreset (int presetIndex) const;
    // All non-empty patterns whose kit name matches the preset (a kit can be
    // used by several patterns across the project sets).
    std::vector<PatternLocation> getPatternLocationsForPreset (int presetIndex) const;

    // Original track length (1..64) of a slot in a project pattern set;
    // 0 when the project/slot/track is invalid.
    int getProjectTrackLength (int project, int slot, int track) const;

    // ---- imported pattern sets (ELABS RLX projects, PatV03) + user projects
    // Static accessors cover the embedded project sets only (0..8); the
    // instance methods below include pattern sets imported from LXR folders
    // (stored under Documents/SCHLAG/presets/.pattern_sets).
    static int getProjectCount();
    static juce::String getProjectName (int project);
    static int getProjectNonEmptyPatterns (int project);
    static juce::String getProjectKitName (int project, int slot);
    int projectCount() const;
    juce::String projectName (int project) const;
    int projectNonEmptyPatterns (int project) const;
    juce::String projectKitName (int project, int slot) const;

    // Replaces the model's 64 pattern slots with the project's patterns and
    // marks them dirty; requests slot 0 on the engine.
    bool loadProjectPatterns (int project, PatternModel& model) const;

private:
    struct UserPatternProject
    {
        juce::String name;
        juce::File dir;
        std::array<bool, 64> hasPattern {};
        std::array<PatternBytes, 64> patterns {};
        std::array<juce::String, 64> kitNames {};
        int nonEmpty = 0;
    };

    void buildList();
    void loadUserProjects();
    bool applyKit (const unsigned char* kit, juce::AudioProcessorValueTreeState& apvts) const;
    bool loadUserFile (const juce::File& file, juce::AudioProcessorValueTreeState& apvts) const;
    juce::File factoryOverrideFolder() const;
    juce::File factoryOverrideFileFor (PresetInfo::Kind kind, int kitIndex) const;

    juce::File userFolderOverride;
    std::vector<PresetInfo> presets;
    mutable std::atomic<bool> presetsLoading { false };

    // Cached APVTS parameter pointers for applyKit (p0..p255; rebuilt if the
    // value tree instance ever changes).
    mutable const juce::AudioProcessorValueTreeState* cachedParamsApvts = nullptr;
    mutable std::array<juce::RangedAudioParameter*, 256> cachedKitParams {};

    // Parsed user preset metadata cache keyed by full path + mtime + size, so
    // rescan() only re-parses XML files that actually changed.
    struct CachedUserPreset
    {
        juce::String path;
        juce::int64 mtime = 0;
        juce::int64 size = -1;
        PresetInfo info;
    };
    std::vector<CachedUserPreset> userPresetCache;
    std::vector<UserPatternProject> userProjects;
};
} // namespace schlag

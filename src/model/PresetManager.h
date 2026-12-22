#pragma once

// Preset / kit browser model:
//  - Init Kit and the 11 embedded ELABS kits (src/PresetData.h)
//  - the kits imported from the ELABS RLX user library, listed as USER PRESETS
//    for now (their original bank is kept in PresetInfo::bank); which kits
//    become the final factory preset set is decided later
//  - presets saved as XML in Documents/SCHLAG/presets ("My Presets")
//  - pattern sets imported from the ELABS RLX projects (PatV03, embedded as
//    SchlagPatterns binary data) that can be loaded into the PatternModel
//
// A kit / preset carries the APVTS parameter state (sound + FX + master);
// patterns live in the session state (host project) or in a pattern set.

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <atomic>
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

    // Loads a preset into the APVTS (kit params p<idx> or a stored user preset).
    bool loadPreset (int index, juce::AudioProcessorValueTreeState& apvts) const;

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

    // "Save what you hear": bakes the active morph (morphOn + morph > 0, kit B
    // from morphKitB) into the p<idx> parameters, resets morph to 0 and saves
    // the result as a user preset. Returns the new preset index or -1.
    int saveMorphPreset (const juce::String& name, juce::AudioProcessorValueTreeState& apvts);

    // Preset index of an embedded / user kit with that name (trimmed, case
    // insensitive); -1 when no preset matches. Used by pattern -> kit follow.
    int findPresetIndexByName (const juce::String& name) const;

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

    // ---- imported pattern sets (ELABS RLX projects, PatV03)
    static int getProjectCount();
    static juce::String getProjectName (int project);
    static int getProjectNonEmptyPatterns (int project);
    static juce::String getProjectKitName (int project, int slot);

    // Replaces the model's 64 pattern slots with the project's patterns and
    // marks them dirty; requests slot 0 on the engine.
    bool loadProjectPatterns (int project, PatternModel& model) const;

private:
    void buildList();
    bool applyKit (const unsigned char* kit, juce::AudioProcessorValueTreeState& apvts) const;
    bool loadUserFile (const juce::File& file, juce::AudioProcessorValueTreeState& apvts) const;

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
};
} // namespace schlag

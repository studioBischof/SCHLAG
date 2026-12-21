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
};

class PresetManager
{
public:
    // userFolderOverride is for tests; default = Documents/SCHLAG/presets.
    explicit PresetManager (juce::File userFolderOverride = {});

    const std::vector<PresetInfo>& getPresets() const { return presets; }

    juce::File getUserFolder() const;
    void ensureUserFolder() const;
    void revealUserFolder() const;

    // Rebuilds the preset list (factory kits + user preset files).
    void rescan();

    // Loads a preset into the APVTS (kit params p<idx> or a stored user preset).
    bool loadPreset (int index, juce::AudioProcessorValueTreeState& apvts) const;

    // Saves the current APVTS state as a user preset (same name overwrites).
    // Returns the preset index after rescanding, or -1 on failure.
    int saveUserPreset (const juce::String& name, juce::AudioProcessorValueTreeState& apvts);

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
};
} // namespace schlag

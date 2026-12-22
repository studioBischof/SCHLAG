#include "PresetManager.h"

#include "PatternLibraryData.h"
#include "PresetData.h"
#include "Routing.h"
#include "SchlagData.h"
#include "Morph.h"

#include "SchlagPatternsData.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace schlag
{
namespace
{
// Display names of the imported library banks (the raw import folders keep
// their names: Imported\FACTORY = LXR-02 factory SD image, Imported\SDCARDIMAGE
// = old LXR-01 SD card kits).
juce::String bankDisplayName (const juce::String& bank)
{
    if (bank == "FACTORY")
        return "LXR02 Factory";
    if (bank == "SDCARDIMAGE")
        return "LXR01 Factory";
    return bank;
}

juce::String cleanPresetSegment (const juce::String& raw)
{
    juce::String clean;
    for (auto c : raw.trim())
    {
        const auto ch = (juce::juce_wchar) c;
        if (juce::CharacterFunctions::isLetterOrDigit (ch) || ch == '-' || ch == '_'
            || ch == ' ' || ch == '+' || ch == '&')
            clean << c;
        else if (ch == '.' || ch == '/' || ch == '\\')
            clean << '_';
    }
    clean = clean.trim();
    while (clean.contains ("  "))
        clean = clean.replace ("  ", " ");
    return clean;
}

juce::String sanitizeFileStem (const juce::String& name)
{
    const auto clean = cleanPresetSegment (name);
    return clean.isEmpty() ? juce::String ("Preset") : clean;
}

juce::String sanitizeFolderKey (const juce::String& key)
{
    juce::StringArray parts;
    parts.addTokens (key, "/\\", "");
    juce::StringArray clean;
    for (const auto& part : parts)
    {
        const auto segment = cleanPresetSegment (part);
        if (segment.isNotEmpty())
            clean.add (segment);
    }
    return clean.joinIntoString ("/");
}

juce::File folderForUserPreset (const juce::File& root, const juce::String& folderKey)
{
    juce::File directory = root;
    juce::StringArray parts;
    parts.addTokens (sanitizeFolderKey (folderKey), "/", "");
    for (const auto& part : parts)
        directory = directory.getChildFile (part);
    return directory;
}
} // namespace

PresetManager::PresetManager (juce::File userFolderOverrideIn)
    : userFolderOverride (std::move (userFolderOverrideIn))
{
    rescan();
}

juce::File PresetManager::getUserFolder() const
{
    if (userFolderOverride != juce::File())
        return userFolderOverride;
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
        .getChildFile ("SCHLAG")
        .getChildFile ("presets");
}

void PresetManager::ensureUserFolder() const
{
    getUserFolder().createDirectory();
}

void PresetManager::revealUserFolder() const
{
    ensureUserFolder();
    getUserFolder().revealToUser();
}

void PresetManager::rescan()
{
    buildList();
}

void PresetManager::buildList()
{
    presets.clear();

    // Init Kit + embedded ELABS kits + the imported library kits. The imported
    // kits are USER PRESETS for now (original bank kept for the nested menu);
    // the final factory preset set will be defined separately.
    presets.push_back ({ PresetInfo::Kind::InitKit, -1, "Factory", {}, "Init Kit", {} });
    for (int i = 0; i < schlagpreset::kKitCount; ++i)
    {
        const bool elabs = i < schlagpreset::kElabsKitCount;
        PresetInfo info;
        info.kind = elabs ? PresetInfo::Kind::FactoryKit : PresetInfo::Kind::LibraryKit;
        info.kitIndex = i;
        info.folder = elabs ? juce::String ("ELABS") : juce::String ("User Presets");
        if (! elabs)
            info.bank = bankDisplayName (schlagpreset::kKitBank[i]);
        info.name = schlagpreset::kKitName[i];
        presets.push_back (std::move (info));
    }

    // User presets: *.xml in the user folder and its subfolders.
    const auto folder = getUserFolder();
    std::vector<CachedUserPreset> newCache;
    if (folder.isDirectory())
    {
        std::vector<juce::File> files;
        for (const auto& entry : juce::RangedDirectoryIterator (folder, true, "*.xml",
                                                                juce::File::findFiles))
            files.push_back (entry.getFile());
        std::sort (files.begin(), files.end(), [&folder] (const juce::File& a, const juce::File& b)
        {
            return a.getRelativePathFrom (folder).compareIgnoreCase (
                       b.getRelativePathFrom (folder)) < 0;
        });
        for (const auto& file : files)
        {
            const auto path = file.getFullPathName();
            const auto mtime = file.getLastModificationTime().toMilliseconds();
            const auto size = file.getSize();
            const CachedUserPreset* cached = nullptr;
            for (const auto& entry : userPresetCache)
                if (entry.path == path && entry.mtime == mtime && entry.size == size)
                {
                    cached = &entry;
                    break;
                }

            PresetInfo info;
            if (cached != nullptr)
            {
                info = cached->info;
            }
            else
            {
                auto xml = juce::XmlDocument::parse (file);
                if (xml == nullptr || ! xml->hasTagName ("SCHLAGPRESET"))
                    continue;
                juce::String name = xml->getStringAttribute ("name").trim();
                if (name.isEmpty())
                    name = file.getFileNameWithoutExtension();
                auto folderKey = file.getParentDirectory().getRelativePathFrom (folder)
                                     .replaceCharacter ('\\', '/');
                if (folderKey == "." || folderKey == "/")
                    folderKey.clear();
                info.kind = PresetInfo::Kind::UserPreset;
                info.folder = "My Presets";
                info.name = name;
                info.file = file;
                info.folderKey = folderKey;
                info.description = xml->getStringAttribute ("description").trim();
            }
            presets.push_back (info);
            newCache.push_back ({ path, mtime, size, std::move (info) });
        }
    }
    userPresetCache = std::move (newCache);
}

bool PresetManager::applyKit (const unsigned char* kit, juce::AudioProcessorValueTreeState& apvts) const
{
    if (kit == nullptr)
        return false;

    bool cacheValid = cachedParamsApvts == &apvts;
    if (cacheValid)
    {
        // A new APVTS can reuse the same address after an AudioProcessor is
        // destroyed and recreated; probe cached pointers so stale addresses are
        // never dereferenced.
        cacheValid = cachedKitParams[0] == apvts.getParameter ("p0")
                     && cachedKitParams[128] == apvts.getParameter ("p128")
                     && cachedKitParams[255] == apvts.getParameter ("p255");
    }
    if (! cacheValid)
    {
        cachedParamsApvts = &apvts;
        cachedKitParams.fill (nullptr);
        for (int i = 0; i < (int) cachedKitParams.size(); ++i)
            cachedKitParams[(size_t) i] = apvts.getParameter ("p" + juce::String (i));
    }

    for (const auto& p : mockParams())
    {
        if (p.index < 0 || p.index >= schlagpreset::kKitSize
            || p.index >= (int) cachedKitParams.size())
            continue;

        int v = (int) kit[p.index];
        if (isLegacyOutputParam (p.index))
            v = legacyOutputStereo; // old Stereo 2 / L / R / FX routes -> Stereo 1
        if (p.kind == 3 && v >= (int) p.choices.size())
            v = 0; // invalid modulation destination → off, like LXR-02 kits.rs
        v = juce::jlimit (p.minValue, p.maxValue, v);

        const int offset = (p.kind == 1) ? p.offset : 0;
        const int stored = v - offset;
        if (auto* param = cachedKitParams[(size_t) p.index])
            param->setValueNotifyingHost (param->convertTo0to1 ((float) stored));
    }
    return true;
}

bool PresetManager::loadUserFile (const juce::File& file, juce::AudioProcessorValueTreeState& apvts) const
{
    auto xml = juce::XmlDocument::parse (file);
    if (xml == nullptr || ! xml->hasTagName ("SCHLAGPRESET"))
        return false;
    auto* paramsXml = xml->getChildByName ("PARAMETERS");
    if (paramsXml == nullptr)
        return false;
    auto tree = juce::ValueTree::fromXml (*paramsXml);
    if (! tree.isValid() || tree.getType() != apvts.state.getType())
        return false;
    apvts.replaceState (tree);
    normalizeLegacyOutputs (apvts);
    return true;
}

bool PresetManager::loadPreset (int index, juce::AudioProcessorValueTreeState& apvts) const
{
    if (index < 0 || index >= (int) presets.size())
        return false;

    // Suppress re-entrant morphKitA callbacks while a preset/state replaces
    // APVTS parameters (loadUserFile uses replaceState).
    presetsLoading.store (true, std::memory_order_release);
    struct LoadingGuard
    {
        std::atomic<bool>& flag;
        ~LoadingGuard() { flag.store (false, std::memory_order_release); }
    } loadingGuard { presetsLoading };

    const auto& info = presets[(size_t) index];
    switch (info.kind)
    {
        case PresetInfo::Kind::InitKit:
            return applyKit (schlagpreset::kInitKit, apvts);
        case PresetInfo::Kind::FactoryKit:
        case PresetInfo::Kind::LibraryKit:
            if (info.kitIndex < 0 || info.kitIndex >= schlagpreset::kKitCount)
                return false;
            return applyKit (schlagpreset::kKitData
                                 + (size_t) info.kitIndex * (size_t) schlagpreset::kKitSize,
                             apvts);
        case PresetInfo::Kind::UserPreset:
            return loadUserFile (info.file, apvts);
    }
    return false;
}

int PresetManager::saveUserPreset (const juce::String& name,
                                   juce::AudioProcessorValueTreeState& apvts,
                                   const juce::String& description,
                                   const juce::String& folderKey)
{
    const juce::String trimmed = name.trim();
    if (trimmed.isEmpty())
        return -1;
    ensureUserFolder();
    const auto folder = folderForUserPreset (getUserFolder(), folderKey);
    folder.createDirectory();
    const auto file = folder.getChildFile (sanitizeFileStem (trimmed) + ".xml");
    return saveUserPresetToFile (file, trimmed, apvts, description);
}

int PresetManager::saveUserPresetToFile (const juce::File& file, const juce::String& name,
                                         juce::AudioProcessorValueTreeState& apvts,
                                         const juce::String& description)
{
    const juce::String trimmed = name.trim();
    if (trimmed.isEmpty() || file == juce::File())
        return -1;
    ensureUserFolder();
    file.getParentDirectory().createDirectory();

    auto root = std::make_unique<juce::XmlElement> ("SCHLAGPRESET");
    root->setAttribute ("version", 1);
    root->setAttribute ("name", trimmed);
    const auto cleanDescription = description.trim();
    if (cleanDescription.isNotEmpty())
        root->setAttribute ("description", cleanDescription);

    // copyState() flushes pending parameter values into the tree first.
    auto paramsTree = apvts.copyState();
    if (auto paramsXml = paramsTree.createXml())
        root->addChildElement (paramsXml.release());

    if (! file.replaceWithText (root->toString()))
        return -1;

    rescan();
    for (int i = 0; i < (int) presets.size(); ++i)
        if (presets[(size_t) i].kind == PresetInfo::Kind::UserPreset
            && presets[(size_t) i].file == file)
            return i;
    return -1;
}

int PresetManager::saveMorphPreset (const juce::String& name,
                                    juce::AudioProcessorValueTreeState& apvts)
{
    const auto* morphOnValue = apvts.getRawParameterValue ("morphOn");
    const auto* morphValue = apvts.getRawParameterValue ("morph");
    const bool morphOn = morphOnValue != nullptr && morphOnValue->load() > 0.5f;
    const int morphPercent = morphValue != nullptr ? (int) std::lround ((double) morphValue->load()) : 0;

    const uint8_t* kitB = nullptr;
    if (morphOn && morphPercent > 0)
    {
        if (const auto* kitBValue = apvts.getRawParameterValue ("morphKitB"))
            kitB = embeddedPresetKitData ((int) std::lround ((double) kitBValue->load()));
    }

    // Bake the morphed engine values into the p<idx> APVTS parameters.
    if (morphOn && morphPercent > 0 && kitB != nullptr)
    {
        uint8_t voiceMask = 0;
        for (int i = 0; i < 6; ++i)
            if (const auto* v = apvts.getRawParameterValue ("morphVoice" + juce::String (i + 1)))
                if (v->load() > 0.5f)
                    voiceMask |= (uint8_t) (1u << i);
        // All six OFF means all voices (same as all ON).
        voiceMask = effectiveMorphVoiceMask (voiceMask);

        for (const auto& p : mockParams())
        {
            const auto id = "p" + juce::String (p.index);
            const auto* raw = apvts.getRawParameterValue (id);
            if (raw == nullptr)
                continue;
            const int offset = (p.kind == 1) ? p.offset : 0;
            const int base = juce::jlimit (0, 127, (int) std::lround ((double) raw->load()) + offset);
            const int v = morphedEngineValue (base, p, kitB, morphPercent, voiceMask);
            if (v == base)
                continue;
            if (auto* param = apvts.getParameter (id))
                param->setValueNotifyingHost (param->convertTo0to1 ((float) (v - offset)));
        }
    }

    // The baked preset plays without morph.
    if (auto* morphParam = apvts.getParameter ("morph"))
        morphParam->setValueNotifyingHost (morphParam->convertTo0to1 (0.0f));

    return saveUserPreset (name, apvts);
}

int PresetManager::getProjectCount() { return schlagpatternlib::kProjectCount; }

juce::String PresetManager::getProjectName (int project)
{
    if (project < 0 || project >= schlagpatternlib::kProjectCount)
        return {};
    return schlagpatternlib::kProjects[project].name;
}

int PresetManager::getProjectNonEmptyPatterns (int project)
{
    if (project < 0 || project >= schlagpatternlib::kProjectCount)
        return 0;
    return schlagpatternlib::kProjects[project].nonEmptyPatterns;
}

juce::String PresetManager::getProjectKitName (int project, int slot)
{
    if (project < 0 || project >= schlagpatternlib::kProjectCount
        || slot < 0 || slot >= schlagpatternlib::kSlotsPerProject)
        return {};
    return schlagpatternlib::kProjectKitNames[project * schlagpatternlib::kSlotsPerProject + slot];
}

int PresetManager::findPresetIndexByName (const juce::String& name) const
{
    const auto wanted = name.trim();
    if (wanted.isEmpty())
        return -1;
    for (int i = 0; i < (int) presets.size(); ++i)
        if (presets[(size_t) i].name.trim().equalsIgnoreCase (wanted))
            return i;
    return -1;
}

namespace
{
// Pattern bytes of one project set: the imported library projects come from
// patterns_bin, the two built-in ELABS demo projects from elabs_patterns_bin.
const char* projectPatternBlob (int project, int& localProject, size_t& blobSize)
{
    if (project < 0 || project >= schlagpatternlib::kProjectCount)
        return nullptr;
    const size_t bytesPerProject =
        (size_t) schlagpatternlib::kSlotsPerProject * (size_t) schlagpatternlib::kPatternBytes;
    if (project < schlagpatternlib::kElabsProjectStart)
    {
        localProject = project;
        blobSize = SchlagPatterns::patterns_binSize;
        return SchlagPatterns::patterns_bin;
    }
    localProject = project - schlagpatternlib::kElabsProjectStart;
    blobSize = SchlagPatterns::elabs_patterns_binSize;
    return SchlagPatterns::elabs_patterns_bin;
}

bool copyProjectPattern (int project, int slot, PatternBytes& out)
{
    int localProject = 0;
    size_t blobSize = 0;
    const auto* blob = projectPatternBlob (project, localProject, blobSize);
    if (blob == nullptr || slot < 0 || slot >= schlagpatternlib::kSlotsPerProject)
        return false;
    const size_t offset = ((size_t) localProject * (size_t) schlagpatternlib::kSlotsPerProject
                           + (size_t) slot)
                          * (size_t) schlagpatternlib::kPatternBytes;
    if (blobSize < offset + (size_t) schlagpatternlib::kPatternBytes)
        return false;
    std::memcpy (out.data(), blob + offset, (size_t) schlagpatternlib::kPatternBytes);
    return true;
}

bool projectPatternNonEmpty (int project, int slot)
{
    PatternBytes p;
    if (! copyProjectPattern (project, slot, p))
        return false;
    return ! isEmpty (p);
}
} // namespace

std::vector<PresetManager::PatternLocation>
PresetManager::getPatternLocationsForPreset (int presetIndex) const
{
    std::vector<PatternLocation> locations;
    if (presetIndex < 0 || presetIndex >= (int) presets.size())
        return locations;
    const auto& info = presets[(size_t) presetIndex];
    if (info.kind == PresetInfo::Kind::InitKit || info.kind == PresetInfo::Kind::UserPreset)
        return locations;
    const auto wanted = info.name.trim();
    if (wanted.isEmpty())
        return locations;

    for (int project = 0; project < schlagpatternlib::kProjectCount; ++project)
    {
        for (int slot = 0; slot < schlagpatternlib::kSlotsPerProject; ++slot)
        {
            const auto kitName =
                juce::String (schlagpatternlib::kProjectKitNames[project * schlagpatternlib::kSlotsPerProject + slot]).trim();
            if (! kitName.equalsIgnoreCase (wanted))
                continue;
            if (projectPatternNonEmpty (project, slot))
                locations.push_back ({ project, slot });
        }
    }
    return locations;
}

    PresetManager::PatternLocation PresetManager::getPatternLocationForPreset (int presetIndex) const
{
    const auto locations = getPatternLocationsForPreset (presetIndex);
    return locations.empty() ? PatternLocation {} : locations.front();
}

int PresetManager::getProjectTrackLength (int project, int slot, int track) const
{
    if (track < 0 || track >= kNumTracks)
        return 0;
    PatternBytes p;
    if (! copyProjectPattern (project, slot, p))
        return 0;
    return (int) trackLength (p, track);
}

bool PresetManager::loadPatternKit (int patternNr, const PatternModel& model,
                                    juce::AudioProcessorValueTreeState& apvts) const
{
    const int presetIndex = model.patternKitPreset (patternNr);
    if (presetIndex < 0 || presetIndex >= (int) presets.size())
        return false;
    return loadPreset (presetIndex, apvts);
}

bool PresetManager::loadProjectPatterns (int project, PatternModel& model) const
{
    int localProject = 0;
    size_t blobSize = 0;
    const auto* blob = projectPatternBlob (project, localProject, blobSize);
    if (blob == nullptr)
        return false;
    if (blobSize < ((size_t) localProject + 1)
                       * (size_t) schlagpatternlib::kSlotsPerProject
                       * (size_t) schlagpatternlib::kPatternBytes)
        return false;

    // Loading a set replaces all 64 slots: keep one undo step (patterns + kit map).
    model.beginEditAll();

    std::array<int, kNumPatterns> kitPresets {};
    kitPresets.fill (-1);
    for (int slot = 0; slot < schlagpatternlib::kSlotsPerProject; ++slot)
    {
        const auto name = getProjectKitName (project, slot);
        if (name.isNotEmpty())
            kitPresets[(size_t) slot] = findPresetIndexByName (name);
    }

    {
        std::lock_guard<std::mutex> lock (model.getMutex());
        for (int slot = 0; slot < schlagpatternlib::kSlotsPerProject; ++slot)
        {
            const auto offset = ((size_t) localProject * (size_t) schlagpatternlib::kSlotsPerProject
                                 + (size_t) slot)
                                * (size_t) schlagpatternlib::kPatternBytes;
            std::memcpy (model.pattern (slot).data(), blob + offset,
                         (size_t) schlagpatternlib::kPatternBytes);
        }
    }
    model.setPatternKitPresets (kitPresets);
    model.setLoadedProject (project);
    model.markAllDirty();
    model.requestPattern (0, true);
    return true;
}
} // namespace schlag

#include "PresetManager.h"

#include "PatternLibraryData.h"
#include "PresetData.h"
#include "SchlagData.h"

#include "SchlagPatternsData.h"

#include <algorithm>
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

juce::String sanitizeFileStem (const juce::String& name)
{
    juce::String clean;
    for (auto c : name.trim())
    {
        const auto ch = (juce::juce_wchar) c;
        if (juce::CharacterFunctions::isLetterOrDigit (ch) || ch == '-' || ch == '_' || ch == ' ')
            clean << c;
        else if (ch == '.' || ch == '/' || ch == '\\')
            clean << '_';
    }
    clean = clean.trim();
    while (clean.contains ("  "))
        clean = clean.replace ("  ", " ");
    return clean.isEmpty() ? juce::String ("Preset") : clean;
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
    ensureUserFolder();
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

    // User presets: *.xml in the user folder.
    const auto folder = getUserFolder();
    if (folder.isDirectory())
    {
        juce::Array<juce::File> files;
        for (const auto& entry : juce::RangedDirectoryIterator (folder, false, "*.xml",
                                                                juce::File::findFiles))
            files.add (entry.getFile());
        files.sort();
        for (const auto& file : files)
        {
            auto xml = juce::XmlDocument::parse (file);
            if (xml == nullptr || ! xml->hasTagName ("SCHLAGPRESET"))
                continue;
            juce::String name = xml->getStringAttribute ("name").trim();
            if (name.isEmpty())
                name = file.getFileNameWithoutExtension();
            PresetInfo info;
            info.kind = PresetInfo::Kind::UserPreset;
            info.folder = "My Presets";
            info.name = name;
            info.file = file;
            presets.push_back (std::move (info));
        }
    }
}

bool PresetManager::applyKit (const unsigned char* kit, juce::AudioProcessorValueTreeState& apvts) const
{
    if (kit == nullptr)
        return false;

    for (const auto& p : mockParams())
    {
        if (p.index < 0 || p.index >= schlagpreset::kKitSize)
            continue;

        int v = (int) kit[p.index];
        if (p.kind == 3 && v >= (int) p.choices.size())
            v = 0; // invalid modulation destination → off, like LXR-02 kits.rs
        v = juce::jlimit (p.minValue, p.maxValue, v);

        const int offset = (p.kind == 1) ? p.offset : 0;
        const int stored = v - offset;
        if (auto* param = apvts.getParameter ("p" + juce::String (p.index)))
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
    return true;
}

bool PresetManager::loadPreset (int index, juce::AudioProcessorValueTreeState& apvts) const
{
    if (index < 0 || index >= (int) presets.size())
        return false;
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
                                   juce::AudioProcessorValueTreeState& apvts)
{
    const juce::String trimmed = name.trim();
    if (trimmed.isEmpty())
        return -1;
    ensureUserFolder();
    const auto file = getUserFolder().getChildFile (sanitizeFileStem (trimmed) + ".xml");

    auto root = std::make_unique<juce::XmlElement> ("SCHLAGPRESET");
    root->setAttribute ("version", 1);
    root->setAttribute ("name", trimmed);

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

bool PresetManager::loadProjectPatterns (int project, PatternModel& model) const
{
    if (project < 0 || project >= schlagpatternlib::kProjectCount)
        return false;
    const auto* blob = SchlagPatterns::patterns_bin;
    if (blob == nullptr || SchlagPatterns::patterns_binSize
                               < schlagpatternlib::kProjectCount
                                     * schlagpatternlib::kSlotsPerProject
                                     * schlagpatternlib::kPatternBytes)
        return false;

    {
        std::lock_guard<std::mutex> lock (model.getMutex());
        for (int slot = 0; slot < schlagpatternlib::kSlotsPerProject; ++slot)
        {
            const auto offset = ((size_t) project * (size_t) schlagpatternlib::kSlotsPerProject
                                 + (size_t) slot)
                                * (size_t) schlagpatternlib::kPatternBytes;
            std::memcpy (model.pattern (slot).data(), blob + offset,
                         (size_t) schlagpatternlib::kPatternBytes);
        }
    }
    model.markAllDirty();
    model.requestPattern (0);
    return true;
}
} // namespace schlag

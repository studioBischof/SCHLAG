#include "PresetManager.h"

#include "PatternLibraryData.h"
#include "PresetData.h"
#include "Routing.h"
#include "SchlagData.h"
#include "Morph.h"
#include "OscWaveParams.h"
#include "SampleLibrary.h"
#include "SampleRefs.h"
#include "VoiceDestinations.h"
#include "VoiceEngines.h"
#include "VoiceGroups.h"

#include "SchlagPatternsData.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>

namespace schlag
{
namespace
{
// Display names of the embedded factory banks. The raw library folders keep
// their names: FACTORY = LXR-02 factory SD image, SDCARDIMAGE = old LXR-01
// SD card kits; TR-Patches is Björn Fogelberg's LXR-01 custom-firmware patch
// set. USER, HRTL DLC and UNTZKITS are user-folder content only and are never
// embedded.
juce::String bankDisplayName (const juce::String& bank)
{
    if (bank == "FACTORY")
        return "LXR02";
    if (bank == "SDCARDIMAGE")
        return "LXR01";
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

constexpr const char* kFactoryOverridesFolderName = ".factory_overrides";

bool isEmbeddedPresetKind (PresetInfo::Kind kind)
{
    return kind == PresetInfo::Kind::InitKit
           || kind == PresetInfo::Kind::FactoryKit
           || kind == PresetInfo::Kind::LibraryKit;
}

// Deterministic override file stem based on the embedded identity (never the
// preset display name, so names with '/' or ':' cannot fork the path).
juce::String factoryOverrideStem (PresetInfo::Kind kind, int kitIndex)
{
    if (kind == PresetInfo::Kind::InitKit)
        return "init-kit";
    if ((kind == PresetInfo::Kind::FactoryKit || kind == PresetInfo::Kind::LibraryKit)
        && kitIndex >= 0)
        return "kit-" + juce::String (kitIndex);
    return {};
}

// Files/folders below hidden path segments (".factory_overrides",
// ".pattern_sets", dot-files) are internal and never listed as user presets.
bool hasHiddenPathSegment (const juce::File& file, const juce::File& root)
{
    auto relative = file.getRelativePathFrom (root).replaceCharacter ('\\', '/');
    juce::StringArray parts;
    parts.addTokens (relative, "/", "");
    for (const auto& part : parts)
        if (part.startsWithChar ('.'))
            return true;
    return false;
}

std::unique_ptr<juce::XmlElement> makePresetXml (const juce::String& name,
                                                 juce::AudioProcessorValueTreeState& apvts,
                                                 const juce::String& description)
{
    auto root = std::make_unique<juce::XmlElement> ("SCHLAGPRESET");
    root->setAttribute ("version", 1);
    root->setAttribute ("name", name);
    const auto cleanDescription = description.trim();
    if (cleanDescription.isNotEmpty())
        root->setAttribute ("description", cleanDescription);

    // copyState() flushes pending parameter values into the tree first.
    auto paramsTree = apvts.copyState();
    samplerefs::updateSampleRefsProperty (paramsTree, true);
    if (auto paramsXml = paramsTree.createXml())
        root->addChildElement (paramsXml.release());
    return root;
}

struct LxrKitFile
{
    juce::String name;
    std::array<uint8_t, 247> data {};
    // Catalyst Edition (.ALL/.PRF v4/5): own morph endpoint block.
    std::array<uint8_t, kMorphTargetSize> morphTarget {};
    bool hasMorphTarget = false;
};

bool parseLxrKitFile (const juce::File& file, LxrKitFile& kit)
{
    if (! file.existsAsFile())
        return false;
    const auto size = file.getSize();
    if (size < 24 || size > 4096)
        return false;
    juce::MemoryBlock block;
    if (! file.loadFileAsData (block))
        return false;
    const auto* bytes = static_cast<const uint8_t*> (block.getData());
    juce::String raw;
    bool lastWasSpace = true;
    for (int i = 0; i < 8 && i < size; ++i)
    {
        const uint8_t c = bytes[i];
        if (c == 0)
            break;
        // Drop '?' and non-ASCII/control leftovers from broken encodings.
        if (c == '?' || c < 32 || c >= 127)
            continue;
        if (c == ' ')
        {
            if (lastWasSpace)
                continue;
            lastWasSpace = true;
        }
        else
        {
            lastWasSpace = false;
        }
        raw << (char) c;
    }
    kit.name = raw.trim();
    if (kit.name.isEmpty())
        kit.name = file.getFileNameWithoutExtension();
    kit.data.fill (0);
    const size_t bytesAfterName = (size_t) juce::jmax<juce::int64> (0, size - 8);
    const size_t copyCount = juce::jmin (kit.data.size(), bytesAfterName);
    if (copyCount > 0)
        std::memcpy (kit.data.data(), bytes + 8, copyCount);
    return true;
}

const MockParamDef* findMockParamDef (int index)
{
    for (const auto& def : mockParams())
        if (def.index == index)
            return &def;
    return nullptr;
}

std::unique_ptr<juce::XmlElement> makePresetXmlFromLxrKit (
    const LxrKitFile& kit, const juce::String& name,
    juce::AudioProcessorValueTreeState& apvts)
{
    auto root = std::make_unique<juce::XmlElement> ("SCHLAGPRESET");
    root->setAttribute ("version", 1);
    root->setAttribute ("name", name);

    // Same kit -> APVTS conversion as applyKit(), written into a copy of the
    // current parameter state (non-kit parameters such as master/FX survive).
    // A kit file carries no Catalyst morph endpoint: clear any target that was
    // active in the current state.
    auto paramsTree = apvts.copyState();
    paramsTree.removeProperty ("morphTarget", nullptr);
    for (int c = 0; c < paramsTree.getNumChildren(); ++c)
    {
        auto child = paramsTree.getChild (c);
        const juce::String id = child.getProperty ("id").toString();
        if (! id.startsWithChar ('p'))
            continue;
        const int index = id.substring (1).getIntValue();
        if (id != "p" + juce::String (index))
            continue;
        const auto* def = findMockParamDef (index);
        if (def == nullptr || index < 0 || index >= (int) kit.data.size())
            continue;
        int v = (int) kit.data[(size_t) index];
        if (isLegacyOutputParam (index))
            v = legacyOutputStereo;
        if (isOscWaveParamIndex (index))
            v = juce::jlimit (0, kOscWaveMaxValue, v);
        else
        {
            if (def->kind == 3 && v >= (int) def->choices.size())
                v = 0;
            else if (def->kind == 2 && (v < def->minValue || v > def->maxValue))
                v = 0;
            v = juce::jlimit (def->minValue, def->maxValue, v);
        }
        const int offset = (def->kind == 1) ? def->offset : 0;
        child.setProperty ("value", v - offset, nullptr);
    }
    samplerefs::updateSampleRefsProperty (paramsTree, false);
    if (auto paramsXml = paramsTree.createXml())
        root->addChildElement (paramsXml.release());
    return root;
}

struct LxrWaveParamRef
{
    int index = 0;
    const char* name = "";
};

constexpr std::array<LxrWaveParamRef, 13> kLxrWaveParamRefs {{
    { 1, "Drum 1 Osc Wave" },
    { 2, "Drum 2 Osc Wave" },
    { 3, "Drum 3 Osc Wave" },
    { 4, "Snare Osc Wave" },
    { 6, "Cymbal Osc Wave" },
    { 7, "Hihat Osc Wave" },
    { 20, "Drum 1 FM Wave" },
    { 21, "Drum 2 FM Wave" },
    { 22, "Drum 3 FM Wave" },
    { 23, "Cymbal Mod Osc 1 Wave" },
    { 24, "Cymbal Mod Osc 2 Wave" },
    { 25, "Hihat Mod Osc 1 Wave" },
    { 26, "Hihat Mod Osc 2 Wave" }
}};

// LXR oscillator wave values 0..5 are the stock waveforms; values >= 6 index
// user samples in the firmware sample ROM (OSC_SAMPLE_START = 6). SCHLAG has
// no user-sample playback, so such references are reset to a stock fallback
// and recorded as a preset description instead of being silently clamped.
std::unique_ptr<juce::XmlElement> makeImportedPresetXmlFromLxrKit (
    const LxrKitFile& kit, const juce::String& name,
    juce::AudioProcessorValueTreeState& apvts,
    const uint8_t* morphTarget = nullptr)
{
    LxrKitFile prepared = kit;
    juce::StringArray refs;
    for (const auto& wave : kLxrWaveParamRefs)
    {
        if (wave.index < 0 || wave.index >= (int) prepared.data.size())
            continue;
        const int v = (int) prepared.data[(size_t) wave.index];
        if (v <= 5)
            continue;
        const int samples = SampleLibrary::instance().count();
        if (v < kOscWaveStockCount + samples)
            continue; // user-sample oscillator wave; the engine plays it
        refs.add (juce::String (wave.name) + " = " + juce::String (v)
                  + " (user sample " + juce::String (v - 6 + 1) + ")");
        prepared.data[(size_t) wave.index] = 0; // stock fallback: Sine
    }
    auto xml = makePresetXmlFromLxrKit (prepared, name, apvts);
    if (xml != nullptr)
    {
        if (auto* paramsXml = xml->getChildByName ("PARAMETERS"))
        {
            if (morphTarget != nullptr)
                paramsXml->setAttribute ("morphTarget",
                                         encodeMorphTarget (morphTarget));
            else
                paramsXml->removeAttribute ("morphTarget");
        }
        if (! refs.isEmpty())
            xml->setAttribute ("description",
                               "LXR user-sample oscillator waveform not available in SCHLAG; "
                               "uses Sine fallback: " + refs.joinIntoString ("; "));
    }
    return xml;
}

juce::File writeImportedXml (const juce::File& folder, const juce::File& sourceFile,
                             std::unique_ptr<juce::XmlElement> xml)
{
    if (xml == nullptr || ! folder.isDirectory())
        return {};
    juce::String baseName = xml->getStringAttribute ("name").trim();
    if (baseName.isEmpty())
        baseName = sourceFile.getFileNameWithoutExtension();
    juce::String name = baseName;
    auto target = folder.getChildFile (sanitizeFileStem (name) + ".xml");
    int suffix = 2;
    while (target != sourceFile && target.existsAsFile())
    {
        name = baseName + " " + juce::String (suffix++);
        target = folder.getChildFile (sanitizeFileStem (name) + ".xml");
    }
    xml->setAttribute ("name", name);
    if (target != sourceFile && ! target.replaceWithText (xml->toString()))
        return {};
    return target;
}

int lxrFileSlot (const juce::File& file)
{
    const auto base = file.getFileNameWithoutExtension();
    if (base.length() < 3 || base[2] != '-')
        return -1;
    if (! juce::CharacterFunctions::isDigit (base[0])
        || ! juce::CharacterFunctions::isDigit (base[1]))
        return -1;
    const int slot = base.substring (0, 2).getIntValue();
    return (slot >= 0 && slot < 64) ? slot : -1;
}

bool convertPatternToV3 (const juce::File& file, PatternBytes& out)
{
    juce::MemoryBlock block;
    if (! file.existsAsFile() || ! file.loadFileAsData (block))
        return false;
    const auto* raw = static_cast<const uint8_t*> (block.getData());
    const size_t len = block.getSize();
    size_t pos = 8;
    int version = 1;
    if (len >= 14 && std::memcmp (raw + 8, "PatV", 4) == 0)
    {
        if (! juce::CharacterFunctions::isDigit ((juce::juce_wchar) raw[12])
            || ! juce::CharacterFunctions::isDigit ((juce::juce_wchar) raw[13]))
            return false;
        version = (int) (raw[12] - '0') * 10 + (int) (raw[13] - '0');
        pos = 14;
    }
    out.fill (0);
    std::memcpy (out.data() + 8, "PatV03", 6);
    size_t o = 14;
    constexpr size_t kStepData = 64 * 7;
    for (int track = 0; track < 7; ++track)
    {
        if (pos + kStepData > len)
            return false;
        std::memcpy (out.data() + o, raw + pos, kStepData);
        pos += kStepData;
        o += kStepData;
        if (version > 2)
        {
            if (pos + 64 > len)
                return false;
            std::memcpy (out.data() + o, raw + pos, 64);
            pos += 64;
        }
        else
        {
            std::memset (out.data() + o, 0x70, 64);
        }
        o += 64;
    }
    constexpr size_t kRest = 7 * 4 * 2 + 1 + 7;
    if (pos + kRest > len)
        return false;
    std::memcpy (out.data() + o, raw + pos, kRest);
    pos += kRest;
    o += kRest;
    if (version > 1)
    {
        if (pos >= len)
            return false;
        out[o++] = raw[pos];
    }
    else
    {
        out[o++] = 0;
    }
    return o == out.size();
}

// ---- LXR-01 / Catalyst SD-card pattern + kit conversion ------------------
constexpr int kLxr01Patterns = 8;
constexpr int kLxr01Tracks = 7;
constexpr int kLxr01Steps = 128;
constexpr int kLxr01StepBytes = 7;
constexpr size_t kLxr01StepBlockBytes =
    (size_t) kLxr01Patterns * (size_t) kLxr01Tracks * (size_t) kLxr01Steps
    * (size_t) kLxr01StepBytes; // 50176
constexpr size_t kLxr01MainStepBytes = (size_t) kLxr01Patterns * (size_t) kLxr01Tracks * 2; // 112
constexpr size_t kLxr01ChainBytes = (size_t) kLxr01Patterns * 2; // 16
constexpr size_t kLxr01LengthBytes = (size_t) kLxr01Patterns * (size_t) kLxr01Tracks; // 56
constexpr size_t kLxr01ScaleBytes = kLxr01LengthBytes; // 56 (Catalyst only)
constexpr size_t kLxr01PatternWithoutHeader = kLxr01StepBlockBytes + kLxr01MainStepBytes
                                              + kLxr01ChainBytes + 1 + kLxr01LengthBytes;
constexpr size_t kLxr01KitParamBytes = 221; // LXR-01 sound params 0..220 match LXR-02 p1..p220

struct Lxr01PatternSource
{
    juce::MemoryBlock block;
    size_t stepOffset = 0;
    size_t mainStepOffset = 0;
    size_t chainOffset = 0;
    size_t shuffleOffset = 0;
    size_t lengthOffset = 0;
    size_t scaleOffset = 0;
    bool hasScale = false;
    juce::String kitName;
    std::array<uint8_t, kLxr01KitParamBytes> kitData {};
    bool hasKit = false;
    // Catalyst Edition (.ALL/.PRF v4/5): own morph endpoint block (params 0..219).
    std::array<uint8_t, kMorphTargetSize> morphTarget {};
    bool hasMorphTarget = false;
};

juce::String lxr01NameFromHeader (const uint8_t* bytes, size_t count)
{
    juce::String name;
    for (size_t i = 0; i < 8 && i < count; ++i)
    {
        const uint8_t c = bytes[i];
        if (c == 0)
            break;
        if (c < 32 || c >= 127)
            return {};
        name << (char) c;
    }
    return name.trim();
}

bool readLxr01PatternSource (const juce::File& file, Lxr01PatternSource& out)
{
    if (! file.existsAsFile())
        return false;
    const auto fileSize = file.getSize();
    if (fileSize < 74 || fileSize > 200000)
        return false;
    if (! file.loadFileAsData (out.block))
        return false;
    const auto* raw = static_cast<const uint8_t*> (out.block.getData());
    const size_t len = out.block.getSize();
    const auto ext = file.getFileExtension().toLowerCase();
    const auto headerName = lxr01NameFromHeader (raw, len);

    if (ext == ".pat")
    {
        const size_t base = 8;
        if (len < base + kLxr01PatternWithoutHeader)
            return false;
        out.stepOffset = base;
        out.mainStepOffset = out.stepOffset + kLxr01StepBlockBytes;
        out.chainOffset = out.mainStepOffset + kLxr01MainStepBytes;
        out.shuffleOffset = out.chainOffset + kLxr01ChainBytes;
        out.lengthOffset = out.shuffleOffset + 1;
        out.scaleOffset = out.lengthOffset + kLxr01LengthBytes;
        out.hasScale = len >= out.scaleOffset + kLxr01ScaleBytes;
        return true;
    }

    if (ext != ".all" && ext != ".prf")
        return false;

    const uint8_t version = raw[8];
    const bool performance = ext == ".prf";
    size_t kitOffset = 73;
    size_t patternBase = 0;
    if (version >= 4)
    {
        // Catalyst Edition (version 4/5): kit block + morph endpoint block.
        kitOffset = performance ? 74 : 73;
        patternBase = kitOffset + 2 * 512;
    }
    else
    {
        // Standard LXR-01 (0.37): one 512-byte kit block. Version 1
        // performance files omit the bar-reset byte and its padding.
        kitOffset = 73;
        patternBase = (performance && version <= 1 ? 10 : 73) + 512;
    }

    if (len < kitOffset + kLxr01KitParamBytes
        || len < patternBase + kLxr01PatternWithoutHeader)
        return false;
    out.stepOffset = patternBase;
    out.mainStepOffset = patternBase + kLxr01StepBlockBytes;
    out.chainOffset = out.mainStepOffset + kLxr01MainStepBytes;
    out.shuffleOffset = out.chainOffset + kLxr01ChainBytes;
    out.lengthOffset = out.shuffleOffset + 1;
    out.scaleOffset = out.lengthOffset + kLxr01LengthBytes;
    out.hasScale = version >= 4 && len >= out.scaleOffset + kLxr01ScaleBytes;
    out.kitData.fill (0);
    std::memcpy (out.kitData.data(), raw + kitOffset, kLxr01KitParamBytes);
    out.hasKit = true;
    out.kitName = headerName.isNotEmpty() ? headerName : file.getFileNameWithoutExtension();
    // Catalyst morph endpoint block sits right after the 512-byte kit block.
    if (version >= 4)
    {
        const size_t morphOffset = kitOffset + 512;
        if (len >= morphOffset + (size_t) kMorphTargetSize)
        {
            std::memcpy (out.morphTarget.data(), raw + morphOffset,
                         (size_t) kMorphTargetSize);
            out.hasMorphTarget = true;
        }
    }
    return true;
}

bool convertLxr01Pattern (const Lxr01PatternSource& source, int pattern, PatternBytes& out)
{
    if (pattern < 0 || pattern >= kLxr01Patterns)
        return false;
    out = emptyPattern();
    const auto* raw = static_cast<const uint8_t*> (source.block.getData());
    setShuffle (out, raw[source.shuffleOffset]);

    for (int track = 0; track < kLxr01Tracks; ++track)
    {
        const uint8_t lr =
            raw[source.lengthOffset + (size_t) (pattern * kLxr01Tracks + track)];
        const int lengthNibble = (int) (lr & 0x0f);
        const int length = juce::jlimit (1, 64, lengthNibble == 0 ? 16 : lengthNibble);
        const int rotate = ((int) ((lr >> 4) & 0x0f)) % length;
        const uint8_t* trackPattern =
            raw + source.stepOffset
            + ((size_t) track * (size_t) kLxr01Patterns + (size_t) pattern)
                  * (size_t) kLxr01Steps * (size_t) kLxr01StepBytes;
        const size_t mainStepAt =
            source.mainStepOffset + (size_t) (pattern * kLxr01Tracks + track) * 2;
        const uint16_t mainStepMask =
            (uint16_t) ((uint16_t) raw[mainStepAt] | ((uint16_t) raw[mainStepAt + 1] << 8));

        for (int mainStep = 0; mainStep < 16 && mainStep < length; ++mainStep)
        {
            if ((mainStepMask & (1u << mainStep)) == 0)
                continue;
            int firstSubStep = -1;
            int activeSubSteps = 0;
            for (int sub = 0; sub < 8; ++sub)
            {
                const size_t at = (size_t) (mainStep * 8 + sub) * (size_t) kLxr01StepBytes;
                if ((trackPattern[at] & 0x80) != 0)
                {
                    if (firstSubStep < 0)
                        firstSubStep = sub;
                    ++activeSubSteps;
                }
            }
            if (firstSubStep < 0)
                continue;

            const uint8_t* st =
                trackPattern + (size_t) (mainStep * 8 + firstSubStep) * kLxr01StepBytes;
            StepData d;
            d.velocity = (uint8_t) (st[0] & 0x7f);
            d.prob = (uint8_t) std::min (100, ((int) st[1] * 100 + 63) / 127);
            // LXR-01's default note is 63, LXR-02's is 60: keep "kit pitch"
            // as default and preserve any transposition relative to it.
            d.note = (uint8_t) juce::jlimit (0, 127, (int) st[2] - 3);
            auto mapLock = [] (uint8_t nr, uint8_t val, int& dest, uint8_t& value)
            {
                dest = -1;
                value = 0;
                if (nr == 0 || nr == 0xff)
                    return;
                const int param = nr < 128 ? (int) nr - 1 : (int) nr;
                // Sound parameters 1..220 are identical in LXR-01 and
                // LXR-02. Catalyst-only parameters at 221..235 (and the
                // LXR-01 MIDI-note params at 221..227) must not be mapped
                // onto different LXR-02 PWM/FX parameters.
                if (param >= 1 && param <= 220)
                {
                    dest = param;
                    value = (uint8_t) (val & 0x7f);
                }
                else if (param >= 230 && param <= 235)
                {
                    // Catalyst per-voice morph (PAR_MORPH_DRUM1..HIHAT, 230..235)
                    // maps to SCHLAG's six voice-morph destinations 221..226
                    // (LXR-02 firmware slots PAR_UNUSED_1..6).
                    dest = 221 + (param - 230);
                    value = (uint8_t) (val & 0x7f);
                }
            };
            mapLock (st[3], st[4], d.dest[0], d.value[0]);
            mapLock (st[5], st[6], d.dest[1], d.value[1]);
            d.flam = (uint8_t) (activeSubSteps <= 1 ? 0
                                 : activeSubSteps <= 4 ? activeSubSteps - 1
                                 : activeSubSteps <= 6 ? 4 : 5);
            d.shift = (int8_t) juce::jlimit (0, 7, firstSubStep);

            const int targetStep = (mainStep - rotate + length * 2) % length;
            if (targetStep < 0 || targetStep >= kSteps)
                continue;
            setStep (out, track, targetStep, d);
            if (! stepOn (out, track, targetStep))
                toggleStep (out, track, targetStep);
        }
        setTrackLength (out, track, (uint8_t) length);
    }
    return ! isEmpty (out);
}

void writeLxr01KitMarkerFile (const juce::File& target, const juce::String& name,
                              const uint8_t* kit221)
{
    juce::MemoryBlock block (255, 0);
    auto* bytes = static_cast<uint8_t*> (block.getData());
    auto padded = name.trim().substring (0, 8);
    if (padded.length() < 8)
        padded = padded.paddedRight (' ', 8);
    for (int i = 0; i < 8; ++i)
        bytes[i] = (uint8_t) padded[i];
    if (kit221 != nullptr)
        std::memcpy (bytes + 8, kit221, kLxr01KitParamBytes);
    target.replaceWithData (block.getData(), block.getSize());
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

juce::File PresetManager::factoryOverrideFolder() const
{
    return getUserFolder().getChildFile (kFactoryOverridesFolderName);
}

juce::File PresetManager::factoryOverrideFileFor (PresetInfo::Kind kind, int kitIndex) const
{
    const auto stem = factoryOverrideStem (kind, kitIndex);
    if (stem.isEmpty())
        return {};
    return factoryOverrideFolder().getChildFile (stem + ".xml");
}

juce::File PresetManager::getFactoryOverrideFile (int presetIndex) const
{
    if (presetIndex < 0 || presetIndex >= (int) presets.size())
        return {};
    const auto& info = presets[(size_t) presetIndex];
    if (! isEmbeddedPresetKind (info.kind))
        return {};
    return factoryOverrideFileFor (info.kind, info.kitIndex);
}

void PresetManager::revealUserFolder() const
{
    ensureUserFolder();
    getUserFolder().revealToUser();
}

void PresetManager::rescan()
{
    loadUserProjects();
    buildList();
}

void PresetManager::loadUserProjects()
{
    userProjects.clear();
    const auto root = getUserFolder().getChildFile (".pattern_sets");
    if (! root.isDirectory())
        return;
    std::vector<juce::File> dirs;
    for (const auto& entry : juce::RangedDirectoryIterator (
             root, false, "*", juce::File::findDirectories))
        dirs.push_back (entry.getFile());
    std::sort (dirs.begin(), dirs.end(), [] (const juce::File& a, const juce::File& b)
    {
        return a.getFileName().compareIgnoreCase (b.getFileName()) < 0;
    });
    for (const auto& dir : dirs)
    {
        UserPatternProject project;
        project.dir = dir;
        project.name = dir.getChildFile ("name.txt").loadFileAsString().trim();
        if (project.name.isEmpty())
            project.name = dir.getFileName();
        for (const auto& entry : juce::RangedDirectoryIterator (
                 dir, false, "*", juce::File::findFiles))
        {
            const auto& file = entry.getFile();
            const auto ext = file.getFileExtension();
            if (! ext.equalsIgnoreCase (".pat") && ! ext.equalsIgnoreCase (".snd"))
                continue;
            const int slot = lxrFileSlot (file);
            if (slot < 0)
                continue;
            if (ext.equalsIgnoreCase (".pat"))
            {
                PatternBytes pattern;
                if (convertPatternToV3 (file, pattern))
                {
                    project.hasPattern[(size_t) slot] = true;
                    project.patterns[(size_t) slot] = pattern;
                    if (! isEmpty (pattern))
                        ++project.nonEmpty;
                }
            }
            else
            {
                LxrKitFile kit;
                if (parseLxrKitFile (file, kit))
                    project.kitNames[(size_t) slot] = kit.name;
            }
        }
        if (project.nonEmpty > 0)
            userProjects.push_back (std::move (project));
    }
}

void PresetManager::buildList()
{
    presets.clear();

    // User presets: *.xml in the user folder and its subfolders.
    const auto folder = getUserFolder();
    std::vector<PresetInfo> scanned;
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
            if (hasHiddenPathSegment (file, folder))
                continue;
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
            scanned.push_back (info);
            newCache.push_back ({ path, mtime, size, std::move (info) });
        }
    }
    userPresetCache = std::move (newCache);

    // Init Kit + the embedded factory kits in their stable order (matches
    // morphPresetNames()/embeddedPresetKitData()). Only ELABS, LXR01, LXR02
    // and TR-Patches are embedded; USER, HRTL DLC and UNTZKITS are user-folder
    // presets only and are appended with the scanned user preset files below.
    auto applyOverrideInfo = [this] (PresetInfo& info)
    {
        const auto overrideFile = factoryOverrideFileFor (info.kind, info.kitIndex);
        if (overrideFile == juce::File() || ! overrideFile.existsAsFile())
            return;
        info.hasOverride = true;
        if (auto xml = juce::XmlDocument::parse (overrideFile))
        {
            if (xml->hasTagName ("SCHLAGPRESET"))
            {
                const auto description = xml->getStringAttribute ("description").trim();
                if (description.isNotEmpty())
                    info.description = description;
            }
        }
    };

    PresetInfo initInfo;
    initInfo.kind = PresetInfo::Kind::InitKit;
    initInfo.kitIndex = -1;
    initInfo.folder = "Factory";
    initInfo.name = "Init Kit";
    applyOverrideInfo (initInfo);
    presets.push_back (std::move (initInfo));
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
        applyOverrideInfo (info);
        presets.push_back (std::move (info));
    }
    for (auto& info : scanned)
        presets.push_back (std::move (info));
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
        if (isOscWaveParamIndex (p.index))
            v = juce::jlimit (0, kOscWaveMaxValue, v);
        else
        {
            if (p.kind == 3 && v >= (int) p.choices.size())
                v = 0; // invalid modulation destination → off, like LXR-02 kits.rs
            else if (p.kind == 2 && (v < p.minValue || v > p.maxValue))
                v = 0; // invalid choice -> default, like Catalyst transient_setWaveform
            v = juce::jlimit (p.minValue, p.maxValue, v);
        }

        const int offset = (p.kind == 1) ? p.offset : 0;
        const int stored = v - offset;
        if (auto* param = cachedKitParams[(size_t) p.index])
            param->setValueNotifyingHost (param->convertTo0to1 ((float) stored));
    }
    // Embedded kits carry no own Catalyst morph endpoint and no sample names.
    // TR-Patches sample waves are stored as fixed indices into the embedded
    // sample set (Catalyst first, then TR-Patches), so no file references are
    // needed here.
    apvts.state.removeProperty ("morphTarget", nullptr);
    apvts.state.removeProperty ("sampleRefs", nullptr);
    // Embedded kits have no engine assignment: they use the stock engines.
    schlag::resetVoiceEngineChoicesToStock (apvts);
    schlag::sanitizeDestinationsForAllEngines (apvts);
    if (onMorphTargetChanged)
        onMorphTargetChanged();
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
    const juce::var morphTarget = tree.getProperty ("morphTarget");
    const bool hasEngines = schlag::stateHasVoiceEngineChoices (tree);
    samplerefs::resolveSampleRefsInStateTree (tree);
    apvts.replaceState (tree);
    if (! hasEngines)
        schlag::resetVoiceEngineChoicesToStock (apvts);
    schlag::sanitizeDestinationsForAllEngines (apvts);
    // Own Catalyst morph target (base64 of 220 parameter bytes), if present.
    if (morphTarget.isVoid() || morphTarget.toString().isEmpty())
        apvts.state.removeProperty ("morphTarget", nullptr);
    else
        apvts.state.setProperty ("morphTarget", morphTarget, nullptr);
    normalizeLegacyOutputs (apvts);
    if (onMorphTargetChanged)
        onMorphTargetChanged();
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
    if (isEmbeddedPresetKind (info.kind))
    {
        // A user override (same XML format as user presets, incl. sampleRefs
        // and morphTarget) replaces the embedded kit data. If the override is
        // missing or invalid, fall through to the embedded factory state.
        const auto overrideFile = factoryOverrideFileFor (info.kind, info.kitIndex);
        if (overrideFile != juce::File() && overrideFile.existsAsFile()
            && loadUserFile (overrideFile, apvts))
            return true;
    }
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

bool PresetManager::loadPresetVoice (int index, int voice,
                                     juce::AudioProcessorValueTreeState& apvts) const
{
    if (index < 0 || index >= (int) presets.size() || voice < 0 || voice > 5)
        return false;
    const auto& info = presets[(size_t) index];

    auto applyVoiceFromPresetFile = [&apvts, voice] (const juce::File& file)
    {
        if (! file.existsAsFile())
            return 0;
        auto xml = juce::XmlDocument::parse (file);
        if (xml == nullptr || ! xml->hasTagName ("SCHLAGPRESET"))
            return 0;
        auto* paramsXml = xml->getChildByName ("PARAMETERS");
        if (paramsXml == nullptr)
            return 0;
        auto tree = juce::ValueTree::fromXml (*paramsXml);
        if (! tree.isValid())
            return 0;

        auto findChild = [&tree] (const juce::String& id)
        {
            for (int c = 0; c < tree.getNumChildren(); ++c)
            {
                const auto child = tree.getChild (c);
                if (child.getProperty ("id").toString() == id)
                    return child;
            }
            return juce::ValueTree();
        };
        auto copyParamValue = [&apvts, &findChild] (const juce::String& id) -> bool
        {
            const auto child = findChild (id);
            if (! child.isValid() || ! child.hasProperty ("value"))
                return false;
            auto* param = apvts.getParameter (id);
            if (param == nullptr)
                return false;
            const int stored = (int) std::lround ((double) child.getProperty ("value"));
            param->setValueNotifyingHost (param->convertTo0to1 ((float) stored));
            return true;
        };

        int applied = 0;
        for (const auto& p : mockParams())
        {
            if (p.index < 0 || p.index >= schlagpreset::kKitSize
                || voiceOfParam (p.index) != voice)
                continue;
            const auto id = "p" + juce::String (p.index);
            const auto paramTree = findChild (id);
            if (! paramTree.isValid()
                || ! paramTree.hasProperty ("value"))
                continue;

            int stored = (int) std::lround (
                (double) paramTree.getProperty ("value"));
            if (schlag::isOscWaveParamIndex (p.index))
            {
                const auto ref = samplerefs::findSampleRefInStateTree (tree, id);
                if (ref.isNotEmpty())
                {
                    const int sampleIndex =
                        SampleLibrary::instance().findIndexByName (ref);
                    if (sampleIndex >= 0)
                        stored = kOscWaveStockCount + sampleIndex;
                    else
                    {
                        stored = 0;
                        samplerefs::reportMissingSamples ({ { id, ref } });
                    }
                }
            }
            if (isLegacyOutputParam (p.index))
                stored = legacyOutputStereo;
            if (isOscWaveParamIndex (p.index))
                stored = juce::jlimit (0, kOscWaveMaxValue, stored);
            else
            {
                if (p.kind == 3 && stored >= (int) p.choices.size())
                    stored = 0;
                else if (p.kind == 2 && (stored < p.minValue || stored > p.maxValue))
                    stored = 0;
                const int offset = (p.kind == 1) ? p.offset : 0;
                stored = juce::jlimit (p.minValue - offset, p.maxValue - offset, stored);
            }
            if (auto* param = apvts.getParameter (id))
            {
                param->setValueNotifyingHost (
                    param->convertTo0to1 ((float) stored));
                ++applied;
            }
        }
        if (applied > 0)
        {
            // A user preset carries the slot's engine assignment and the
            // alternate role values for non-stock engines.
            const auto engineChild = findChild (schlag::voiceEngineParamId (voice));
            if (engineChild.isValid() && engineChild.hasProperty ("value"))
            {
                const int engine = juce::jlimit (
                    0, schlag::kNumVoiceEngines - 1,
                    (int) std::lround ((double) engineChild.getProperty ("value")));
                if (auto* param = apvts.getParameter (schlag::voiceEngineParamId (voice)))
                    param->setValueNotifyingHost (param->convertTo0to1 ((float) engine));
            }
            copyParamValue (schlag::voiceRoleWaveId (voice, 0));
            copyParamValue (schlag::voiceRoleWaveId (voice, 1));
            for (int role = 1; role <= 6; ++role)
                copyParamValue (schlag::voiceRoleIntId (voice, role));
            copyParamValue (schlag::voiceRoleModeId (voice));
            schlag::sanitizeDestinationsForAllEngines (apvts);
        }
        return applied;
    };

    if (info.kind == PresetInfo::Kind::UserPreset)
        return applyVoiceFromPresetFile (info.file) > 0;

    if (isEmbeddedPresetKind (info.kind))
    {
        // An overridden factory preset loads the chosen voice from its
        // override XML; a missing/invalid override falls back to the kit data.
        const auto overrideFile = factoryOverrideFileFor (info.kind, info.kitIndex);
        if (overrideFile != juce::File() && overrideFile.existsAsFile()
            && applyVoiceFromPresetFile (overrideFile) > 0)
            return true;
    }

    const unsigned char* kit = nullptr;
    if (info.kind == PresetInfo::Kind::InitKit)
        kit = schlagpreset::kInitKit;
    else if (info.kind == PresetInfo::Kind::FactoryKit
             || info.kind == PresetInfo::Kind::LibraryKit)
    {
        if (info.kitIndex < 0 || info.kitIndex >= schlagpreset::kKitCount)
            return false;
        kit = schlagpreset::kKitData
              + (size_t) info.kitIndex * (size_t) schlagpreset::kKitSize;
    }
    if (kit == nullptr)
        return false;

    int applied = 0;
    for (const auto& p : mockParams())
    {
        if (p.index < 0 || p.index >= schlagpreset::kKitSize
            || voiceOfParam (p.index) != voice)
            continue;
        int v = (int) kit[p.index];
        if (isLegacyOutputParam (p.index))
            v = legacyOutputStereo;
        if (isOscWaveParamIndex (p.index))
            v = juce::jlimit (0, kOscWaveMaxValue, v);
        else
        {
            if (p.kind == 3 && v >= (int) p.choices.size())
                v = 0;
            else if (p.kind == 2 && (v < p.minValue || v > p.maxValue))
                v = 0;
            v = juce::jlimit (p.minValue, p.maxValue, v);
        }
        const int offset = (p.kind == 1) ? p.offset : 0;
        if (auto* param = apvts.getParameter ("p" + juce::String (p.index)))
        {
            param->setValueNotifyingHost (
                param->convertTo0to1 ((float) (v - offset)));
            ++applied;
        }
    }
    if (applied > 0)
    {
        // Embedded kits use the stock engine on the loaded slot.
        if (auto* param = apvts.getParameter (schlag::voiceEngineParamId (voice)))
            param->setValueNotifyingHost (param->convertTo0to1 (
                (float) schlag::stockVoiceEngine (voice)));
        schlag::sanitizeDestinationsForAllEngines (apvts);
    }
    return applied > 0;
}

int PresetManager::renameUserPreset (const juce::File& file,
                                     const juce::String& newName)
{
    const juce::String trimmed = newName.trim();
    if (trimmed.isEmpty() || ! file.existsAsFile())
        return -1;
    auto xml = juce::XmlDocument::parse (file);
    if (xml == nullptr || ! xml->hasTagName ("SCHLAGPRESET"))
        return -1;

    const auto target = file.getParentDirectory()
                            .getChildFile (sanitizeFileStem (trimmed) + ".xml");
    if (target != file && target.existsAsFile())
        return -1;

    xml->setAttribute ("name", trimmed);
    if (target != file)
    {
        if (! target.replaceWithText (xml->toString()))
            return -1;
        if (! file.deleteFile())
        {
            target.deleteFile();
            return -1;
        }
    }
    else if (! file.replaceWithText (xml->toString()))
    {
        return -1;
    }

    rescan();
    for (int i = 0; i < (int) presets.size(); ++i)
        if (presets[(size_t) i].kind == PresetInfo::Kind::UserPreset
            && presets[(size_t) i].file == target)
            return i;
    return -1;
}

int PresetManager::importPresetFile (const juce::File& sourceFile,
                                     const juce::String& folderKey,
                                     juce::AudioProcessorValueTreeState* apvts)
{
    if (! sourceFile.existsAsFile())
        return -1;
    std::unique_ptr<juce::XmlElement> xml;
    if (sourceFile.getFileExtension().equalsIgnoreCase (".snd"))
    {
        if (apvts == nullptr)
            return -1;
        LxrKitFile kit;
        if (! parseLxrKitFile (sourceFile, kit))
            return -1;
        xml = makeImportedPresetXmlFromLxrKit (kit, kit.name, *apvts);
    }
    else
    {
        xml = juce::XmlDocument::parse (sourceFile);
        if (xml == nullptr || ! xml->hasTagName ("SCHLAGPRESET")
            || xml->getChildByName ("PARAMETERS") == nullptr)
            return -1;
    }

    ensureUserFolder();
    const auto folder = folderForUserPreset (getUserFolder(), folderKey);
    folder.createDirectory();
    if (! folder.isDirectory())
        return -1;
    const auto target = writeImportedXml (folder, sourceFile, std::move (xml));
    if (target == juce::File())
        return -1;

    rescan();
    for (int i = 0; i < (int) presets.size(); ++i)
        if (presets[(size_t) i].kind == PresetInfo::Kind::UserPreset
            && presets[(size_t) i].file == target)
            return i;
    return -1;
}

int PresetManager::importPresetFolder (const juce::File& sourceFolder,
                                       const juce::String& folderKey,
                                       juce::AudioProcessorValueTreeState* apvts)
{
    if (! sourceFolder.isDirectory())
        return 0;
    ensureUserFolder();
    std::vector<juce::File> files;
    std::vector<juce::File> patFiles;
    for (const auto& entry : juce::RangedDirectoryIterator (
             sourceFolder, true, "*", juce::File::findFiles))
    {
        const auto& file = entry.getFile();
        const auto ext = file.getFileExtension();
        if (ext.equalsIgnoreCase (".xml") || ext.equalsIgnoreCase (".snd"))
            files.push_back (file);
        else if (ext.equalsIgnoreCase (".pat"))
            patFiles.push_back (file);
    }
    std::sort (files.begin(), files.end(), [](const juce::File& a, const juce::File& b)
    {
        return a.getFullPathName().compareIgnoreCase (b.getFullPathName()) < 0;
    });

    int imported = 0;
    std::vector<std::array<uint8_t, 247>> seenKits;
    for (const auto& file : files)
    {
        auto relativeDir = file.getParentDirectory()
                               .getRelativePathFrom (sourceFolder)
                               .replaceCharacter ('\\', '/');
        if (relativeDir == "." || relativeDir == "/")
            relativeDir.clear();
        juce::String targetKey = folderKey;
        if (relativeDir.isNotEmpty())
            targetKey = targetKey.isEmpty() ? relativeDir
                                            : targetKey + "/" + relativeDir;

        std::unique_ptr<juce::XmlElement> xml;
        if (file.getFileExtension().equalsIgnoreCase (".snd"))
        {
            if (apvts == nullptr)
                continue;
            LxrKitFile kit;
            if (! parseLxrKitFile (file, kit))
                continue;
            const auto upper = kit.name.toUpperCase();
            if (upper.startsWith ("INIT") || upper.startsWith ("EMPTY"))
                continue;
            if (std::find (seenKits.begin(), seenKits.end(), kit.data) != seenKits.end())
                continue;
            seenKits.push_back (kit.data);
            xml = makeImportedPresetXmlFromLxrKit (kit, kit.name, *apvts);
        }
        else
        {
            xml = juce::XmlDocument::parse (file);
            if (xml == nullptr || ! xml->hasTagName ("SCHLAGPRESET")
                || xml->getChildByName ("PARAMETERS") == nullptr)
                continue;
        }

        const auto folder = folderForUserPreset (getUserFolder(), targetKey);
        folder.createDirectory();
        if (! folder.isDirectory())
            continue;
        if (writeImportedXml (folder, file, std::move (xml)) != juce::File())
            ++imported;
    }

    // LXR project folders: every folder with .PAT files becomes a user
    // pattern set under .pattern_sets (patterns converted to PatV03, kit
    // names copied from the neighbouring NN-*.SND files).
    std::map<std::string, std::vector<juce::File>> patGroups;
    for (const auto& pat : patFiles)
        patGroups[pat.getParentDirectory().getFullPathName().toStdString()].push_back (pat);

    int importedProjects = 0;
    for (const auto& group : patGroups)
    {
        const juce::File dir (juce::String::fromUTF8 (group.first.c_str()));
        std::array<PatternBytes, 64> patterns {};
        std::array<bool, 64> hasPattern {};
        int nonEmpty = 0;
        for (const auto& pat : group.second)
        {
            const int slot = lxrFileSlot (pat);
            if (slot < 0)
                continue;
            PatternBytes pattern;
            if (! convertPatternToV3 (pat, pattern))
                continue;
            patterns[(size_t) slot] = pattern;
            hasPattern[(size_t) slot] = true;
            if (! isEmpty (pattern))
                ++nonEmpty;
        }
        if (nonEmpty == 0)
            continue;

        auto relativeDir = dir.getRelativePathFrom (sourceFolder).replaceCharacter ('\\', '/');
        if (relativeDir == "." || relativeDir == "/")
            relativeDir.clear();
        juce::String display = relativeDir.isEmpty() ? sourceFolder.getFileName()
                                                     : relativeDir.replaceCharacter ('/', ' ');
        if (display.startsWithIgnoreCase ("PROJ") && sourceFolder.getFileName().isNotEmpty())
            display = sourceFolder.getFileName() + " " + display;
        display = display.trim();
        if (display.isEmpty())
            display = "Pattern Set";
        juce::String stem = cleanPresetSegment (display);
        if (stem.isEmpty())
            stem = "Pattern Set";
        if (stem.length() > 80)
            stem = stem.substring (0, 80).trim();

        auto patternsRoot = getUserFolder().getChildFile (".pattern_sets");
        patternsRoot.createDirectory();
        if (! patternsRoot.isDirectory())
            continue;
        auto projectDir = patternsRoot.getChildFile (stem);
        int suffix = 2;
        while (projectDir.exists())
            projectDir = patternsRoot.getChildFile (stem + " " + juce::String (suffix++));
        projectDir.createDirectory();
        if (! projectDir.isDirectory())
            continue;
        projectDir.getChildFile ("name.txt").replaceWithText (display);
        for (int slot = 0; slot < 64; ++slot)
        {
            if (! hasPattern[(size_t) slot])
                continue;
            const auto target = projectDir.getChildFile (
                juce::String::formatted ("%02d-.PAT", slot));
            const auto& pattern = patterns[(size_t) slot];
            target.replaceWithData (pattern.data(), pattern.size());
        }
        for (const auto& entry : juce::RangedDirectoryIterator (
                 dir, false, "*", juce::File::findFiles))
        {
            const auto& kitFile = entry.getFile();
            if (! kitFile.getFileExtension().equalsIgnoreCase (".snd"))
                continue;
            const int slot = lxrFileSlot (kitFile);
            if (slot < 0)
                continue;
            const auto target = projectDir.getChildFile (
                juce::String::formatted ("%02d-.SND", slot));
            if (! target.existsAsFile())
                kitFile.copyFileTo (target);
        }
        ++importedProjects;
    }

    if (imported > 0 || importedProjects > 0)
        rescan();
    return imported + importedProjects;
}

int PresetManager::importLxr01Folder (const juce::File& sourceFolder,
                                      const juce::String& folderKey,
                                      juce::AudioProcessorValueTreeState* apvts)
{
    if (! sourceFolder.isDirectory())
        return 0;
    ensureUserFolder();

    std::vector<juce::File> files;
    for (const auto& entry : juce::RangedDirectoryIterator (
             sourceFolder, true, "*", juce::File::findFiles))
    {
        const auto& file = entry.getFile();
        const auto ext = file.getFileExtension().toLowerCase();
        if (ext == ".snd" || ext == ".pat" || ext == ".all" || ext == ".prf")
            files.push_back (file);
    }
    std::sort (files.begin(), files.end(), [] (const juce::File& a, const juce::File& b)
    {
        return a.getFullPathName().compareIgnoreCase (b.getFullPathName()) < 0;
    });

    const auto kitFolder = folderForUserPreset (getUserFolder(), folderKey);
    kitFolder.createDirectory();
    auto patternsRoot = getUserFolder().getChildFile (".pattern_sets");
    patternsRoot.createDirectory();

    int importedKits = 0;
    int importedProjects = 0;
    std::vector<std::string> seenKitNames;
    struct SeenPatternSet
    {
        std::array<PatternBytes, kLxr01Patterns> patterns;
        juce::String kitName;
    };
    std::vector<SeenPatternSet> seenPatternSets;

    auto kitNameKey = [] (const juce::String& n)
    {
        return n.trim().toLowerCase().toStdString();
    };
    auto nameKnown = [&] (const juce::String& name)
    {
        const auto key = kitNameKey (name);
        if (key.empty())
            return false;
        if (std::find (seenKitNames.begin(), seenKitNames.end(), key) != seenKitNames.end())
            return true;
        return findPresetIndexByName (name) >= 0;
    };
    auto embeddedKitDataSeen = [&] (const std::array<uint8_t, 247>& data)
    {
        for (int i = 0; i < schlagpreset::kKitCount; ++i)
            if (std::memcmp (schlagpreset::kKitData
                                 + (size_t) i * (size_t) schlagpreset::kKitSize,
                             data.data(), data.size())
                == 0)
                return true;
        return false;
    };
    auto importKit = [&] (const LxrKitFile& kit, const juce::File& sourceFile)
    {
        if (apvts == nullptr)
            return false;
        const auto upper = kit.name.toUpperCase();
        if (upper.startsWith ("INIT") || upper.startsWith ("EMPTY"))
            return false;
        if (kit.name.trim().isEmpty())
            return false;
        if (nameKnown (kit.name))
        {
            // Upgrade path for already imported presets: add a missing Catalyst
            // morph endpoint and restore user-sample oscillator waves that the
            // old import had reset to Sine, whenever the referenced sample now
            // exists in the sample library. Name keeps being "known".
            const int existing = findPresetIndexByName (kit.name);
            if (existing >= 0 && existing < (int) presets.size())
            {
                const auto& info = presets[(size_t) existing];
                if (info.kind == PresetInfo::Kind::UserPreset
                    && info.file.existsAsFile())
                {
                    auto xml = juce::XmlDocument::parse (info.file);
                    if (xml != nullptr && xml->hasTagName ("SCHLAGPRESET"))
                    {
                        auto* paramsXml = xml->getChildByName ("PARAMETERS");
                        if (paramsXml != nullptr)
                        {
                            bool changed = false;
                            if (kit.hasMorphTarget
                                && ! paramsXml->hasAttribute ("morphTarget"))
                            {
                                paramsXml->setAttribute (
                                    "morphTarget",
                                    encodeMorphTarget (kit.morphTarget.data()));
                                changed = true;
                            }

                            const int availableSamples =
                                SampleLibrary::instance().count();
                            for (int waveIndex : { 1, 2, 3, 4, 6, 7, 20, 21, 22,
                                                   23, 24, 25, 26 })
                            {
                                const int sourceValue = (int) kit.data[(size_t) waveIndex];
                                if (sourceValue < kOscWaveStockCount
                                    || sourceValue >= kOscWaveStockCount + availableSamples)
                                    continue;
                                const auto paramId = "p" + juce::String (waveIndex);
                                for (int c = 0; c < paramsXml->getNumChildElements(); ++c)
                                {
                                    auto* paramXml = paramsXml->getChildElement (c);
                                    if (paramXml == nullptr
                                        || paramXml->getTagName() != "PARAM"
                                        || paramXml->getStringAttribute ("id") != paramId)
                                        continue;
                                    const int current = (int) std::lround (
                                        paramXml->getDoubleAttribute ("value", 0.0));
                                    if (current != sourceValue)
                                    {
                                        paramXml->setAttribute (
                                            "value", juce::String ((double) sourceValue));
                                        changed = true;
                                    }
                                    break;
                                }
                            }
                            if (changed && info.file.replaceWithText (xml->toString()))
                                ++importedKits;
                        }
                    }
                }
            }
            return false;
        }
        // The kit data is unchanged even when the 8-byte file name contains
        // control/NUL bytes that parse differently from the embedded library
        // names; do not create a second preset for the same sound.
        if (embeddedKitDataSeen (kit.data))
        {
            seenKitNames.push_back (kitNameKey (kit.name));
            return false;
        }
        auto xml = makeImportedPresetXmlFromLxrKit (
            kit, kit.name, *apvts,
            kit.hasMorphTarget ? kit.morphTarget.data() : nullptr);
        if (kitFolder.isDirectory()
            && writeImportedXml (kitFolder, sourceFile, std::move (xml)) != juce::File())
        {
            seenKitNames.push_back (kitNameKey (kit.name));
            ++importedKits;
            return true;
        }
        return false;
    };

    for (const auto& file : files)
    {
        const auto ext = file.getFileExtension().toLowerCase();
        if (ext == ".snd")
        {
            LxrKitFile kit;
            if (parseLxrKitFile (file, kit))
                importKit (kit, file);
            continue;
        }

        Lxr01PatternSource source;
        if (! readLxr01PatternSource (file, source))
            continue;

        // Import the associated kit first: an .ALL/.PRF may share its
        // pattern content with another file while carrying a different kit,
        // and every kit linked by a pattern marker must exist as a preset.
        juce::String mappingKitName;
        std::array<uint8_t, kLxr01KitParamBytes> mappingKitData {};
        bool haveMappingKitData = false;

        if (source.hasKit)
        {
            LxrKitFile kit;
            kit.name = source.kitName.isNotEmpty() ? source.kitName
                                                  : file.getFileNameWithoutExtension();
            kit.data.fill (0);
            std::memcpy (kit.data.data(), source.kitData.data(), kLxr01KitParamBytes);
            if (source.hasMorphTarget)
            {
                kit.morphTarget = source.morphTarget;
                kit.hasMorphTarget = true;
            }
            importKit (kit, file);
            mappingKitName = kit.name;
            mappingKitData = source.kitData;
            haveMappingKitData = true;
        }
        else // .pat: find the neighbouring Pxxx.SND kit
        {
            auto sndFile = file.getSiblingFile (
                file.getFileNameWithoutExtension() + ".SND");
            if (! sndFile.existsAsFile())
            {
                for (const auto& entry : juce::RangedDirectoryIterator (
                         file.getParentDirectory(), false, "*.snd",
                         juce::File::findFiles))
                {
                    if (entry.getFile().getFileNameWithoutExtension()
                            .equalsIgnoreCase (file.getFileNameWithoutExtension()))
                    {
                        sndFile = entry.getFile();
                        break;
                    }
                }
            }
            if (sndFile.existsAsFile())
            {
                LxrKitFile kit;
                if (parseLxrKitFile (sndFile, kit))
                {
                    importKit (kit, sndFile);
                    if (kit.name.trim().isNotEmpty())
                    {
                        mappingKitName = kit.name;
                        std::memcpy (mappingKitData.data(), kit.data.data(),
                                     kLxr01KitParamBytes);
                        haveMappingKitData = true;
                    }
                }
            }
        }

        const PatternBytes empty = emptyPattern();
        std::array<PatternBytes, kLxr01Patterns> converted;
        std::array<bool, kLxr01Patterns> nonEmpty {};
        converted.fill (empty);
        int nonEmptyCount = 0;
        for (int p = 0; p < kLxr01Patterns; ++p)
        {
            PatternBytes pattern;
            if (convertLxr01Pattern (source, p, pattern))
            {
                converted[(size_t) p] = pattern;
                nonEmpty[(size_t) p] = true;
                ++nonEmptyCount;
            }
        }
        if (nonEmptyCount == 0)
            continue;

        const auto mappingKitKey = kitNameKey (mappingKitName);
        auto samePatterns = [&] (const std::array<PatternBytes, kLxr01Patterns>& other)
        {
            for (int slot = 0; slot < kLxr01Patterns; ++slot)
                if (other[(size_t) slot] != converted[(size_t) slot])
                    return false;
            return true;
        };
        bool duplicatePatternSet = false;
        for (const auto& seen : seenPatternSets)
            if (kitNameKey (seen.kitName) == mappingKitKey && samePatterns (seen.patterns))
            {
                duplicatePatternSet = true;
                break;
            }
        if (duplicatePatternSet)
            continue;
        bool alreadyInUserProjects = false;
        for (const auto& project : userProjects)
        {
            bool same = true;
            for (int slot = 0; slot < kLxr01Patterns && same; ++slot)
            {
                if (project.hasPattern[(size_t) slot] != nonEmpty[(size_t) slot])
                    same = false;
                else if (nonEmpty[(size_t) slot]
                         && project.patterns[(size_t) slot] != converted[(size_t) slot])
                    same = false;
                if (same && nonEmpty[(size_t) slot])
                {
                    const auto existingKit = project.kitNames[(size_t) slot].trim();
                    if (! existingKit.equalsIgnoreCase (mappingKitName.trim()))
                        same = false;
                }
            }
            for (int slot = kLxr01Patterns; slot < 64 && same; ++slot)
                if (project.hasPattern[(size_t) slot])
                    same = false;
            if (same)
            {
                alreadyInUserProjects = true;
                break;
            }
        }
        if (alreadyInUserProjects)
            continue;

        auto extLabel = file.getFileExtension().toUpperCase();
        if (extLabel.startsWithChar ('.'))
            extLabel = extLabel.substring (1);
        juce::String display = "LXR-01 " + file.getFileNameWithoutExtension() + " "
                              + extLabel;
        if (mappingKitName.isNotEmpty())
            display += " " + cleanPresetSegment (mappingKitName);
        display = display.trim();
        if (display.isEmpty())
            display = "LXR-01 Pattern Set";
        juce::String dirStem = cleanPresetSegment (display);
        if (dirStem.isEmpty())
            dirStem = "LXR-01 Pattern Set";
        if (dirStem.length() > 80)
            dirStem = dirStem.substring (0, 80).trim();

        auto projectDir = patternsRoot.getChildFile (dirStem);
        int suffix = 2;
        while (projectDir.exists())
            projectDir = patternsRoot.getChildFile (dirStem + " " + juce::String (suffix++));
        if (! projectDir.createDirectory())
            continue;

        projectDir.getChildFile ("name.txt").replaceWithText (display);
        for (int slot = 0; slot < kLxr01Patterns; ++slot)
        {
            if (! nonEmpty[(size_t) slot])
                continue;
            const auto patternFile = projectDir.getChildFile (
                juce::String::formatted ("%02d-.PAT", slot));
            patternFile.replaceWithData (converted[(size_t) slot].data(),
                                         converted[(size_t) slot].size());
            if (mappingKitName.isNotEmpty())
            {
                writeLxr01KitMarkerFile (
                    projectDir.getChildFile (juce::String::formatted ("%02d-.SND", slot)),
                    mappingKitName, haveMappingKitData ? mappingKitData.data() : nullptr);
            }
        }
        seenPatternSets.push_back ({ converted, mappingKitName });
        ++importedProjects;
    }

    if (importedKits > 0 || importedProjects > 0)
        rescan();
    return importedKits + importedProjects;
}

int PresetManager::saveUserPatternSet (const juce::String& name, PatternModel& model)
{
    const auto trimmed = name.trim();
    if (trimmed.isEmpty())
        return -1;
    ensureUserFolder();
    auto root = getUserFolder().getChildFile (".pattern_sets");
    root.createDirectory();
    if (! root.isDirectory())
        return -1;

    std::vector<PatternBytes> patterns ((size_t) kNumPatterns);
    std::array<int, kNumPatterns> kitIndices {};
    {
        std::lock_guard<std::mutex> lock (model.getMutex());
        for (int i = 0; i < kNumPatterns; ++i)
            patterns[(size_t) i] = model.pattern (i);
    }
    kitIndices = model.getPatternKitPresets();
    int nonEmpty = 0;
    for (const auto& p : patterns)
        if (! isEmpty (p))
            ++nonEmpty;
    if (nonEmpty == 0)
        return -1;

    auto dirStem = cleanPresetSegment (trimmed);
    if (dirStem.isEmpty())
        dirStem = "Pattern Set";
    if (dirStem.length() > 80)
        dirStem = dirStem.substring (0, 80).trim();
    auto targetDir = root.getChildFile (dirStem);
    if (targetDir.exists() && ! targetDir.deleteRecursively())
        return -1;
    if (! targetDir.createDirectory())
        return -1;
    targetDir.getChildFile ("name.txt").replaceWithText (trimmed);

    const auto& list = getPresets();
    for (int slot = 0; slot < kNumPatterns; ++slot)
    {
        if (isEmpty (patterns[(size_t) slot]))
            continue;
        targetDir.getChildFile (juce::String::formatted ("%02d-.PAT", slot))
            .replaceWithData (patterns[(size_t) slot].data(), patterns[(size_t) slot].size());
        const int kitIndex = kitIndices[(size_t) slot];
        if (kitIndex >= 0 && kitIndex < (int) list.size())
        {
            const auto kitName = list[(size_t) kitIndex].name.trim();
            if (kitName.isNotEmpty())
                writeLxr01KitMarkerFile (
                    targetDir.getChildFile (juce::String::formatted ("%02d-.SND", slot)),
                    kitName, nullptr);
        }
    }

    rescan();
    for (int i = 0; i < (int) userProjects.size(); ++i)
        if (userProjects[(size_t) i].dir == targetDir)
            return getProjectCount() + i;
    return -1;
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

    const auto root = makePresetXml (trimmed, apvts, description);
    if (! file.replaceWithText (root->toString()))
        return -1;

    rescan();
    for (int i = 0; i < (int) presets.size(); ++i)
        if (presets[(size_t) i].kind == PresetInfo::Kind::UserPreset
            && presets[(size_t) i].file == file)
            return i;
    return -1;
}

int PresetManager::saveFactoryPresetOverride (int presetIndex,
                                              juce::AudioProcessorValueTreeState& apvts,
                                              const juce::String& description)
{
    if (presetIndex < 0 || presetIndex >= (int) presets.size())
        return -1;
    const auto info = presets[(size_t) presetIndex]; // copy; rescan rebuilds
    if (! isEmbeddedPresetKind (info.kind))
        return -1;
    if ((info.kind == PresetInfo::Kind::FactoryKit
         || info.kind == PresetInfo::Kind::LibraryKit)
        && (info.kitIndex < 0 || info.kitIndex >= schlagpreset::kKitCount))
        return -1;
    const auto presetName = info.name.trim();
    const auto file = factoryOverrideFileFor (info.kind, info.kitIndex);
    if (presetName.isEmpty() || file == juce::File())
        return -1;
    ensureUserFolder();
    file.getParentDirectory().createDirectory();
    if (! file.getParentDirectory().isDirectory())
        return -1;

    const auto root = makePresetXml (presetName, apvts, description);
    if (! file.replaceWithText (root->toString()))
        return -1;

    rescan();
    for (int i = 0; i < (int) presets.size(); ++i)
    {
        const auto& candidate = presets[(size_t) i];
        if (candidate.kind == info.kind && candidate.kitIndex == info.kitIndex
            && candidate.name == info.name)
            return i;
    }
    return -1;
}

bool PresetManager::resetFactoryPreset (int presetIndex)
{
    if (presetIndex < 0 || presetIndex >= (int) presets.size())
        return false;
    const auto info = presets[(size_t) presetIndex];
    if (! isEmbeddedPresetKind (info.kind))
        return false;
    const auto file = factoryOverrideFileFor (info.kind, info.kitIndex);
    if (file != juce::File() && file.existsAsFile() && ! file.deleteFile())
        return false;
    rescan();
    return true;
}

int PresetManager::saveMorphPreset (const juce::String& name,
                                    juce::AudioProcessorValueTreeState& apvts)
{
    // Bake the morphed engine values into the p<idx> APVTS parameters and
    // return the morph amounts to their fresh start before saving.
    bakeMorphIntoKitA (apvts);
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

int PresetManager::projectCount() const
{
    return schlagpatternlib::kProjectCount + (int) userProjects.size();
}

juce::String PresetManager::projectName (int project) const
{
    if (project < schlagpatternlib::kProjectCount)
        return getProjectName (project);
    const int index = project - schlagpatternlib::kProjectCount;
    return index >= 0 && index < (int) userProjects.size()
               ? userProjects[(size_t) index].name
               : juce::String();
}

int PresetManager::projectNonEmptyPatterns (int project) const
{
    if (project < schlagpatternlib::kProjectCount)
        return getProjectNonEmptyPatterns (project);
    const int index = project - schlagpatternlib::kProjectCount;
    return index >= 0 && index < (int) userProjects.size()
               ? userProjects[(size_t) index].nonEmpty
               : 0;
}

juce::String PresetManager::projectKitName (int project, int slot) const
{
    if (project < schlagpatternlib::kProjectCount)
        return getProjectKitName (project, slot);
    const int index = project - schlagpatternlib::kProjectCount;
    if (index < 0 || index >= (int) userProjects.size() || slot < 0 || slot >= 64)
        return {};
    return userProjects[(size_t) index].kitNames[(size_t) slot];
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

int PresetManager::findPresetIndexForEmbeddedKit (int embeddedPresetIndex) const
{
    if (embeddedPresetIndex < 0)
        return -1;
    if (embeddedPresetIndex == 0)
    {
        for (int i = 0; i < (int) presets.size(); ++i)
            if (presets[(size_t) i].kind == PresetInfo::Kind::InitKit)
                return i;
        return -1;
    }
    const int kitIndex = embeddedPresetIndex - 1;
    if (kitIndex >= schlagpreset::kKitCount)
        return -1;
    for (int i = 0; i < (int) presets.size(); ++i)
    {
        const auto& info = presets[(size_t) i];
        if ((info.kind == PresetInfo::Kind::FactoryKit
             || info.kind == PresetInfo::Kind::LibraryKit)
            && info.kitIndex == kitIndex)
            return i;
    }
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
    for (int u = 0; u < (int) userProjects.size(); ++u)
    {
        const auto& project = userProjects[(size_t) u];
        for (int slot = 0; slot < 64; ++slot)
        {
            const auto kitName = project.kitNames[(size_t) slot].trim();
            if (kitName.isEmpty() || ! kitName.equalsIgnoreCase (wanted))
                continue;
            if (project.hasPattern[(size_t) slot]
                && ! isEmpty (project.patterns[(size_t) slot]))
                locations.push_back ({ schlagpatternlib::kProjectCount + u, slot });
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
    if (project >= schlagpatternlib::kProjectCount)
    {
        const int index = project - schlagpatternlib::kProjectCount;
        if (index < 0 || index >= (int) userProjects.size() || slot < 0 || slot >= 64)
            return 0;
        const auto& userProject = userProjects[(size_t) index];
        if (! userProject.hasPattern[(size_t) slot])
            return 0;
        return (int) trackLength (userProject.patterns[(size_t) slot], track);
    }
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
    if (project >= schlagpatternlib::kProjectCount)
    {
        const int index = project - schlagpatternlib::kProjectCount;
        if (index < 0 || index >= (int) userProjects.size())
            return false;
        const auto& userProject = userProjects[(size_t) index];
        model.beginEditAll();
        std::array<int, kNumPatterns> kitPresets {};
        kitPresets.fill (-1);
        for (int slot = 0; slot < schlagpatternlib::kSlotsPerProject; ++slot)
            if (userProject.kitNames[(size_t) slot].isNotEmpty())
                kitPresets[(size_t) slot] =
                    findPresetIndexByName (userProject.kitNames[(size_t) slot]);
        {
            std::lock_guard<std::mutex> lock (model.getMutex());
            const PatternBytes empty = emptyPattern();
            for (int slot = 0; slot < schlagpatternlib::kSlotsPerProject; ++slot)
                model.pattern (slot) = userProject.hasPattern[(size_t) slot]
                                           ? userProject.patterns[(size_t) slot]
                                           : empty;
        }
        model.setPatternKitPresets (kitPresets);
        model.setLoadedProject (project);
        model.markAllDirty();
        model.requestPattern (0, true);
        return true;
    }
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
        const auto name = projectKitName (project, slot);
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

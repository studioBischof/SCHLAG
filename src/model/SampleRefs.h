#pragma once

// Name-based sample references for presets/state: oscillator wave choices
// store a numeric sample index internally (engine/APVTS), while saved user
// presets and host state additionally carry a base64 map of
// "paramId<TAB>fileName" entries so samples travel with presets across
// machines even when the sample folder order changes.

#include <juce_audio_processors/juce_audio_processors.h>

#include <algorithm>
#include <cmath>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

#include "OscWaveParams.h"
#include "SampleLibrary.h"

namespace schlag::samplerefs
{
struct MissingSample
{
    juce::String paramId;
    juce::String fileName;
};

inline constexpr int kWaveParamIndices[] = {
    1, 2, 3, 4, 6, 7, 20, 21, 22, 23, 24, 25, 26
};

inline juce::String paramIdForWaveIndex (int index)
{
    return "p" + juce::String (index);
}

inline bool isWaveParamId (const juce::String& id, int* indexOut = nullptr)
{
    if (id.startsWith ("voiceRole") && id.contains ("Wave"))
        return true; // alternate per-slot engine role wave (stored as raw value)
    if (! id.startsWithChar ('p'))
        return false;
    const int index = id.substring (1).getIntValue();
    if (id != "p" + juce::String (index) || ! isOscWaveParamIndex (index))
        return false;
    if (indexOut != nullptr)
        *indexOut = index;
    return true;
}

inline juce::String encodeSampleRefs (
    const std::vector<std::pair<juce::String, juce::String>>& refs)
{
    if (refs.empty())
        return {};
    juce::String text;
    for (const auto& ref : refs)
        text << ref.first << "\t" << ref.second << "\n";
    juce::MemoryBlock block (text.toRawUTF8(), (size_t) text.getNumBytesAsUTF8());
    return block.toBase64Encoding();
}

inline std::vector<std::pair<juce::String, juce::String>> decodeSampleRefs (
    const juce::String& encoded)
{
    std::vector<std::pair<juce::String, juce::String>> refs;
    if (encoded.isEmpty())
        return refs;
    juce::MemoryBlock block;
    if (! block.fromBase64Encoding (encoded)
        || block.getSize() == 0)
        return refs;
    auto text = juce::String::fromUTF8 (
        static_cast<const char*> (block.getData()), (int) block.getSize());
    juce::StringArray lines;
    lines.addLines (text);
    for (const auto& line : lines)
    {
        if (line.isEmpty())
            continue;
        const int tab = line.indexOfChar ('\t');
        if (tab <= 0 || tab >= line.length() - 1)
            continue;
        const auto id = line.substring (0, tab).trim();
        const auto name = line.substring (tab + 1).trim();
        int index = 0;
        if (isWaveParamId (id, &index) && name.isNotEmpty())
            refs.emplace_back (id, name);
    }
    return refs;
}

// Immutable process-wide queue consumed by the editor's overlay.
inline std::mutex& missingMutex()
{
    static std::mutex mutex;
    return mutex;
}

inline std::vector<MissingSample>& missingQueue()
{
    static std::vector<MissingSample> queue;
    return queue;
}

inline void reportMissingSamples (const std::vector<MissingSample>& missing)
{
    if (missing.empty())
        return;
    std::lock_guard<std::mutex> lock (missingMutex());
    auto& queue = missingQueue();
    for (const auto& item : missing)
    {
        const bool exists = std::any_of (queue.begin(), queue.end(),
            [&item](const MissingSample& q)
            {
                return q.paramId == item.paramId
                       && q.fileName.equalsIgnoreCase (item.fileName);
            });
        if (! exists)
            queue.push_back (item);
    }
}

inline bool hasPendingMissingSamples()
{
    std::lock_guard<std::mutex> lock (missingMutex());
    return ! missingQueue().empty();
}

inline std::vector<MissingSample> takeMissingSamples()
{
    std::lock_guard<std::mutex> lock (missingMutex());
    auto out = std::move (missingQueue());
    missingQueue().clear();
    return out;
}

inline void clearMissingSamples()
{
    std::lock_guard<std::mutex> lock (missingMutex());
    missingQueue().clear();
}

inline juce::ValueTree findParamChild (juce::ValueTree tree, const juce::String& id)
{
    for (int c = 0; c < tree.getNumChildren(); ++c)
    {
        auto child = tree.getChild (c);
        if (child.getProperty ("id").toString() == id)
            return child;
    }
    return {};
}

// Rebuilds the "sampleRefs" property from the parameter values in the state
// tree. When preserveExistingRefs is true, missing/unresolved entries already
// present in the property are kept so a preset keeps its filename reference
// until the user explicitly changes that oscillator wave.
inline void updateSampleRefsProperty (juce::ValueTree& paramsTree,
                                      bool preserveExistingRefs = true)
{
    if (! paramsTree.isValid())
        return;

    std::vector<std::pair<juce::String, juce::String>> existing;
    if (preserveExistingRefs)
        existing = decodeSampleRefs (paramsTree.getProperty ("sampleRefs").toString());

    std::vector<juce::String> waveIds;
    for (int index : kWaveParamIndices)
        waveIds.push_back (paramIdForWaveIndex (index));
    for (int c = 0; c < paramsTree.getNumChildren(); ++c)
    {
        const auto id = paramsTree.getChild (c).getProperty ("id").toString();
        if (id.startsWith ("voiceRole") && id.contains ("Wave"))
            waveIds.push_back (id);
    }

    std::vector<std::pair<juce::String, juce::String>> refs;
    for (const auto& id : waveIds)
    {
        auto child = findParamChild (paramsTree, id);
        if (! child.isValid())
            continue;
        const int value = (int) std::lround (
            (double) child.getProperty ("value", 0.0));
        if (value >= kOscWaveStockCount)
        {
            const auto fileName = SampleLibrary::instance()
                                      .fileNameForIndex (value - kOscWaveStockCount);
            if (fileName.isNotEmpty())
            {
                refs.emplace_back (id, fileName);
                continue;
            }
        }
        if (preserveExistingRefs)
        {
            for (const auto& old : existing)
                if (old.first == id)
                {
                    refs.emplace_back (old.first, old.second);
                    break;
                }
        }
    }

    const auto encoded = encodeSampleRefs (refs);
    if (encoded.isEmpty())
        paramsTree.removeProperty ("sampleRefs", nullptr);
    else
        paramsTree.setProperty ("sampleRefs", encoded, nullptr);
}

inline juce::String findSampleRefInStateTree (const juce::ValueTree& paramsTree,
                                               const juce::String& paramId)
{
    if (! paramsTree.isValid())
        return {};
    for (const auto& ref : decodeSampleRefs (
             paramsTree.getProperty ("sampleRefs").toString()))
        if (ref.first == paramId)
            return ref.second;
    return {};
}

// Resolves the stored filename references against the current sample library.
// Found samples are written as numeric choice values; missing samples fall back
// to stock Sine (0), are queued for the overlay and keep their filename entry.
inline std::vector<MissingSample> resolveSampleRefsInStateTree (juce::ValueTree& paramsTree)
{
    std::vector<MissingSample> missing;
    if (! paramsTree.isValid())
        return missing;
    const auto refs = decodeSampleRefs (
        paramsTree.getProperty ("sampleRefs").toString());
    if (refs.empty())
        return missing;

    auto& library = SampleLibrary::instance();
    for (const auto& ref : refs)
    {
        int index = 0;
        if (! isWaveParamId (ref.first, &index))
            continue;
        auto child = findParamChild (paramsTree, ref.first);
        if (! child.isValid())
            continue;

        const int sampleIndex = library.findIndexByName (ref.second);
        if (sampleIndex >= 0)
        {
            child.setProperty ("value", kOscWaveStockCount + sampleIndex, nullptr);
        }
        else
        {
            child.setProperty ("value", 0, nullptr);
            missing.push_back ({ ref.first, ref.second });
        }
    }

    updateSampleRefsProperty (paramsTree, true);
    reportMissingSamples (missing);
    return missing;
}

inline std::vector<std::pair<juce::String, juce::String>>
snapshotCurrentSampleRefs (juce::AudioProcessorValueTreeState& apvts)
{
    auto tree = apvts.copyState();
    updateSampleRefsProperty (tree, true);
    return decodeSampleRefs (tree.getProperty ("sampleRefs").toString());
}

// Applies stored filename references to the live APVTS choices (used after a
// manual sample-folder rescan whose sort order may have changed).
inline void remapSampleParameters (juce::AudioProcessorValueTreeState& apvts,
                                  const std::vector<std::pair<juce::String, juce::String>>& refs)
{
    if (refs.empty())
        return;
    auto& library = SampleLibrary::instance();
    std::vector<MissingSample> missing;
    for (const auto& ref : refs)
    {
        int index = 0;
        if (! isWaveParamId (ref.first, &index))
            continue;
        auto* param = dynamic_cast<juce::AudioParameterChoice*> (
            apvts.getParameter (ref.first));
        if (param == nullptr)
            continue;
        const int sampleIndex = library.findIndexByName (ref.second);
        const int target = sampleIndex >= 0 ? kOscWaveStockCount + sampleIndex : 0;
        if (param->getIndex() != target)
            param->setValueNotifyingHost (param->convertTo0to1 ((float) target));
        if (sampleIndex < 0)
            missing.push_back ({ ref.first, ref.second });
    }
    reportMissingSamples (missing);

    // Flush values into the state tree and keep the property canonical.
    auto stateCopy = apvts.copyState();
    updateSampleRefsProperty (stateCopy, true);
    const auto encoded = stateCopy.getProperty ("sampleRefs").toString();
    if (encoded.isEmpty())
        apvts.state.removeProperty ("sampleRefs", nullptr);
    else
        apvts.state.setProperty ("sampleRefs", encoded, nullptr);
}

// Updates one oscillator wave reference after a manual menu choice.
inline void setSampleRefForParam (juce::AudioProcessorValueTreeState& apvts,
                                  const juce::String& paramId, int choiceValue)
{
    auto tree = apvts.copyState();
    std::vector<std::pair<juce::String, juce::String>> refs;
    const auto existing = decodeSampleRefs (
        tree.getProperty ("sampleRefs").toString());
    for (const auto& ref : existing)
        if (ref.first != paramId)
            refs.push_back (ref);

    if (choiceValue >= kOscWaveStockCount)
    {
        const auto fileName = SampleLibrary::instance()
                                  .fileNameForIndex (choiceValue - kOscWaveStockCount);
        if (fileName.isNotEmpty())
            refs.emplace_back (paramId, fileName);
    }

    const auto encoded = encodeSampleRefs (refs);
    if (encoded.isEmpty())
        apvts.state.removeProperty ("sampleRefs", nullptr);
    else
        apvts.state.setProperty ("sampleRefs", encoded, nullptr);
}
} // namespace schlag::samplerefs

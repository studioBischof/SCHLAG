#pragma once

// Shared UI constants (editor geometry, voice names) and small factory preset
// helpers used by several SCHLAG UI pages.

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <algorithm>
#include <array>
#include <vector>

#include "DesignTokens.h"

namespace schlagui
{
// Four equal-width columns, one per functional group: source/transient,
// envelopes, tone/mix, modulation/display/mixer.
inline constexpr int kNumColumns = 4;
inline constexpr int kContentWidth = kNumColumns * designtokens::columnWidth
                                     + (kNumColumns - 1) * designtokens::columnGap;
inline constexpr int kEditorW = 2 * designtokens::edgeMargin + kContentWidth;
// Taller than KLANG's 696 px: the voice pages need room for the AEG/filter
// curve plots and the SCOPE section below CLICK; Copy/Paste sit under the
// Voice Mixer in the fourth column so the height stays compact.
inline constexpr int kEditorH = 624;
inline constexpr int kTopBarHeight = designtokens::headerHeight;
inline constexpr int kNavRowHeight = 28;
inline constexpr int kBodyTop = kTopBarHeight + kNavRowHeight + 14;
inline constexpr int kBodyHeight = kEditorH - kBodyTop - designtokens::edgeMargin;
inline constexpr int kContentRight = designtokens::edgeMargin + kContentWidth;

inline constexpr const char* const kVoiceNames[6] = {
    "DRUM 1", "DRUM 2", "DRUM 3", "SNARE", "CYMBAL", "HIHAT"
};

struct FactoryPreset
{
    const char* folder;
    const char* name;
};

inline constexpr std::array<FactoryPreset, 6> kFactoryPresets = { {
    { "Drum Kits", "BOOM808" },
    { "Drum Kits", "LOFIDUST" },
    { "Factory", "Init Kit" },
    { "Factory", "Techno 01" },
    { "Factory", "Acid 02" },
    { "Factory", "Ambient 01" },
} };

inline juce::StringArray factoryPresetNames()
{
    juce::StringArray names;
    for (const auto& preset : kFactoryPresets)
        names.add(preset.name);
    return names;
}

inline juce::PopupMenu makeFactoryPresetMenu()
{
    juce::PopupMenu menu;
    const char* folders[2] = { "Drum Kits", "Factory" };
    for (auto* folder : folders)
    {
        std::vector<int> order;
        for (int i = 0; i < (int) kFactoryPresets.size(); ++i)
            if (juce::String(kFactoryPresets[(size_t) i].folder) == folder)
                order.push_back(i);
        std::stable_sort(order.begin(), order.end(), [](int a, int b)
        {
            return juce::String(kFactoryPresets[(size_t) a].name)
                       .compareIgnoreCase(kFactoryPresets[(size_t) b].name) < 0;
        });
        juce::PopupMenu sub;
        for (int i : order)
            sub.addItem(i + 1, kFactoryPresets[(size_t) i].name);
        if (sub.getNumItems() > 0)
            menu.addSubMenu(folder, sub);
    }
    return menu;
}
} // namespace schlagui

#include "Snapshot.h"

#include <iostream>

#include <juce_gui_basics/juce_gui_basics.h>

namespace schlagui
{
namespace
{
void writePng(const juce::File& out, const juce::Image& image)
{
    out.deleteFile();
    if (auto stream = out.createOutputStream())
        juce::PNGImageFormat().writeImageToStream(image, *stream);
    std::cout << "snapshot -> " << out.getFullPathName() << "\n";
}
} // namespace

void writeSnapshots(SchlagEditorComponent& component, const juce::String& prefix)
{
    using namespace juce;

    const int voices[] = { 0, 1, 2, 3, 4, 5 };
    const char* names[] = { "drum1", "drum2", "drum3", "snare",
                            "cymbal", "hihat" };

    struct ThemeShot
    {
        int slot;
        const char* suffix;
    };
    // Same display order as KLANG: Dark, Mid-Dark, Cream.
    const ThemeShot themes[] = {
        { polytheme::themeDark, "" },
        { polytheme::themeMidDark, "_middark" },
        { polytheme::themePaper, "_paper" },
    };
    for (const auto& shot : themes)
    {
        component.setTheme(shot.slot);
        const String suffix = shot.suffix;

        for (int i = 0; i < 6; ++i)
        {
            component.setVoice(voices[i]);
            const auto image =
                component.createComponentSnapshot(component.getLocalBounds());
            writePng(File(prefix + "_" + names[i] + suffix + ".png"), image);
        }

        component.setVoice(0);
        component.setPage(1);
        const auto fxImage =
            component.createComponentSnapshot(component.getLocalBounds());
        writePng(File(prefix + "_fx" + suffix + ".png"), fxImage);

        component.setPage(2);
        const auto seqImage =
            component.createComponentSnapshot(component.getLocalBounds());
        writePng(File(prefix + "_seq" + suffix + ".png"), seqImage);

        component.setPage(3);
        const auto morphImage =
            component.createComponentSnapshot(component.getLocalBounds());
        writePng(File(prefix + "_morph" + suffix + ".png"), morphImage);

        component.setPage(4);
        const auto settingsImage =
            component.createComponentSnapshot(component.getLocalBounds());
        writePng(File(prefix + "_settings" + suffix + ".png"), settingsImage);

        component.setPage(0);
    }
}
} // namespace schlagui

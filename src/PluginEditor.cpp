#include "PluginEditor.h"

#include "PluginProcessor.h"

#include "UiTheme.h"

namespace
{
juce::File schlagGuiStateFile()
{
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
        .getChildFile ("SCHLAG")
        .getChildFile ("ui")
        .getChildFile ("gui-state.json");
}

// Theme slots follow KLANG: Dark 0, Cream/Paper 1, Mid-Dark 2.
// SCHLAG's default theme is Mid-Dark.
int loadSavedTheme()
{
    const auto file = schlagGuiStateFile();
    if (! file.existsAsFile())
        return polytheme::themeMidDark;
    const auto value = juce::JSON::parse (file.loadFileAsString());
    if (auto* obj = value.getDynamicObject())
    {
        const int theme = (int) obj->getProperty ("theme");
        if (juce::isPositiveAndBelow (theme, polytheme::themeCount()))
            return theme;
    }
    return polytheme::themeMidDark;
}

void saveTheme (int theme)
{
    const auto file = schlagGuiStateFile();
    file.getParentDirectory().createDirectory();

    juce::DynamicObject::Ptr obj = new juce::DynamicObject();
    if (file.existsAsFile())
    {
        const auto value = juce::JSON::parse (file.loadFileAsString());
        if (auto* existing = value.getDynamicObject())
            for (const auto& prop : existing->getProperties())
                obj->setProperty (prop.name, prop.value);
    }
    obj->setProperty ("theme", polytheme::clampTheme (theme));
    file.replaceWithText (juce::JSON::toString (juce::var (obj.get()), true));
}
} // namespace

SchlagAudioProcessorEditor::SchlagAudioProcessorEditor (SchlagAudioProcessor& processorToEdit)
    : AudioProcessorEditor (&processorToEdit),
      processor (processorToEdit),
      content (processorToEdit.getAPVTS(), loadSavedTheme(), &processorToEdit)
{
    setOpaque (true);
    addAndMakeVisible (content);
    setResizable (false, false);
    setSize (content.getWidth(), content.getHeight());

    content.onThemeChanged = [] (int theme) { saveTheme (theme); };
}

SchlagAudioProcessorEditor::~SchlagAudioProcessorEditor() = default;

void SchlagAudioProcessorEditor::resized()
{
    content.setBounds (getLocalBounds());
}

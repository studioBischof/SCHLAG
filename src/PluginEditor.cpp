#include "PluginEditor.h"

#include "PluginProcessor.h"

#include "model/GuiState.h"
#include "ui/SchlagLayout.h"
#include "UiTheme.h"

namespace
{
// Theme slots follow KLANG: Dark 0, Cream/Paper 1, Mid-Dark 2.
// SCHLAG's default theme is Mid-Dark.
int loadSavedTheme()
{
    const int theme = schlag::loadGuiStateInt ("theme", polytheme::themeMidDark);
    return juce::isPositiveAndBelow (theme, polytheme::themeCount())
               ? theme
               : polytheme::themeMidDark;
}

void saveTheme (int theme)
{
    schlag::writeGuiStateProperty ("theme", polytheme::clampTheme (theme));
}
} // namespace

SchlagAudioProcessorEditor::SchlagAudioProcessorEditor (SchlagAudioProcessor& processorToEdit)
    : AudioProcessorEditor (&processorToEdit),
      processor (processorToEdit),
      content (processorToEdit.getAPVTS(), loadSavedTheme(), &processorToEdit)
{
    setOpaque (true);
    // Proportional window scaling like KLANG: the fixed 740 x 776 layout is
    // scaled uniformly to the editor size, and the host cannot distort it.
    setResizable (true, true);
    setResizeLimits (555, 582, 1480, 1552);
    if (auto* constrainer = getConstrainer())
        constrainer->setFixedAspectRatio ((double) schlagui::kEditorW
                                          / (double) schlagui::kEditorH);
    setSize (schlagui::kEditorW, schlagui::kEditorH);

    addAndMakeVisible (content);
    content.setBounds (0, 0, schlagui::kEditorW, schlagui::kEditorH);

    content.onThemeChanged = [] (int theme) { saveTheme (theme); };
}

SchlagAudioProcessorEditor::~SchlagAudioProcessorEditor() = default;

void SchlagAudioProcessorEditor::paint (juce::Graphics& g)
{
    // Theme background so non-proportional host sizes show no garbage.
    g.fillAll (polytheme::background);
}

void SchlagAudioProcessorEditor::resized()
{
    content.setBounds (0, 0, schlagui::kEditorW, schlagui::kEditorH);

    const float scale = juce::jmin ((float) getWidth() / (float) schlagui::kEditorW,
                                    (float) getHeight() / (float) schlagui::kEditorH);
    const float offsetX = ((float) getWidth() - (float) schlagui::kEditorW * scale) * 0.5f;
    const float offsetY = ((float) getHeight() - (float) schlagui::kEditorH * scale) * 0.5f;
    content.setTransform (juce::AffineTransform::scale (scale).translated (offsetX, offsetY));
}

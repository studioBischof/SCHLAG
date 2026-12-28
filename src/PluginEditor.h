#pragma once

// SCHLAG plugin editor: hosts the shared SchlagEditorComponent (980 x 624).

#include <juce_audio_processors/juce_audio_processors.h>

#include "ui/SchlagEditorComponent.h"

class SchlagAudioProcessor;

class SchlagAudioProcessorEditor : public juce::AudioProcessorEditor
{
public:
    explicit SchlagAudioProcessorEditor (SchlagAudioProcessor& processorToEdit);
    ~SchlagAudioProcessorEditor() override;

    void paint (juce::Graphics& g) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress& key) override;

private:
    SchlagAudioProcessor& processor;
    SchlagEditorComponent content;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SchlagAudioProcessorEditor)
};

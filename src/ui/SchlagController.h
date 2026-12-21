#pragma once

// Aktionen, die die UI an den Host delegiert (Plugin-Processor). Das Mockup
// übergibt nullptr; dann bleibt das eingebaute Mock-Verhalten erhalten.

#include <juce_core/juce_core.h>

#include <cstdint>

namespace schlag { class PatternModel; class PresetManager; }

class SchlagController
{
public:
    virtual ~SchlagController() = default;
    virtual schlag::PatternModel* getPatternModel() { return nullptr; }
    virtual schlag::PresetManager* getPresetManager() { return nullptr; }
    virtual void setTransportPlaying (bool shouldPlay) {}
    virtual bool isTransportPlaying() const { return false; }
    virtual void setRecording (bool on) {}
    virtual bool isRecording() const { return false; }
    virtual void undo() {}
    virtual void redo() {}
    // Output level of a mixer voice (0-2 Drum 1-3, 3 Snare, 4 Cymbal, 5 Hihat), 0..1.
    // Updated on the audio thread; the voice-mixer LEDs poll it.
    virtual float getVoiceLevel (int /*voice*/) const { return 0.0f; }
    // Master output peak (0..1) for the header meter, published once per audio block.
    virtual float getOutputLevel() const { return 0.0f; }
    // Voice copy/paste: the clip holds the source voice's normalized sound
    // parameters; pasting is only allowed into a voice of the same kind.
    virtual void copyVoice (int /*voice*/) {}
    virtual bool pasteVoice (int /*voice*/) { return false; }
    virtual bool canPasteVoice (int /*voice*/) const { return false; }
    // "I feel lucky": randomize the six voices' sound parameters.
    virtual void randomizeKit (uint32_t /*seed*/) {}
};

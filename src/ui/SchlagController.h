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
    // Voice mixer solo: any active solo silences all non-soloed voices.
    virtual void setVoiceSolo (int /*voice*/, bool /*soloed*/) {}
    virtual bool isVoiceSolo (int /*voice*/) const { return false; }
    // Solo button click: normal click selects only this voice (or turns the
    // sole active solo off); Shift-click toggles this voice into/out of a
    // multi-solo set.
    virtual void clickVoiceSolo (int voice, bool shiftDown)
    {
        if (voice < 0 || voice >= 6)
            return;
        if (shiftDown)
        {
            setVoiceSolo (voice, ! isVoiceSolo (voice));
            return;
        }
        bool anyOther = false;
        for (int i = 0; i < 6; ++i)
            if (i != voice && isVoiceSolo (i))
                anyOther = true;
        if (! anyOther && isVoiceSolo (voice))
        {
            setVoiceSolo (voice, false);
            return;
        }
        for (int i = 0; i < 6; ++i)
            if (i != voice)
                setVoiceSolo (i, false);
        setVoiceSolo (voice, true);
    }
    // Voice copy/paste: the clip holds the source voice's normalized sound
    // parameters; pasting is only allowed into a voice of the same kind.
    virtual void copyVoice (int /*voice*/) {}
    virtual bool pasteVoice (int /*voice*/) { return false; }
    virtual bool canPasteVoice (int /*voice*/) const { return false; }

    // Visual scope: selected engine voice (0..5) and mode 0=PRE, 1=POST,
    // 2=LFO. The processor captures the chosen signal on the audio thread and
    // exposes a lock-free sample history.
    virtual void setScopeSelection (int /*engineVoice*/, int /*mode*/) {}
    virtual std::uint64_t getScopeRevision() const { return 0; }
    virtual int getScopeSource() const { return -1; }
    virtual double getScopeSampleRate() const { return 0.0; }
    virtual int readScopeSamples (float* /*dest*/, int /*maxSamples*/) const { return 0; }

    // Live AEG graph playhead of one voice: time since trigger in seconds and
    // current envelope level 0..1. Returns false while the envelope is idle.
    virtual bool getVoiceAegDisplay (int /*voice*/, float& /*timeSeconds*/,
                                     float& /*level*/) const { return false; }
    // Live post-voice signal ring for the filter graph's spectrum animation.
    virtual std::uint64_t getVoiceSpectrumRevision() const { return 0; }
    virtual int readVoiceSpectrumSamples (int /*voice*/, float* /*dest*/,
                                          int /*maxSamples*/) const { return 0; }
    virtual float getVoiceSpectrumPeak (int /*voice*/) const { return 0.0f; }
    virtual double getVoiceSpectrumSampleRate() const { return 0.0; }

    // MIDI Solo: channel-1 keyboard notes play the selected voice with the
    // keyboard's pitch and velocity. The editor keeps the processor's selected
    // engine voice (0..6, Hi-Hat open = 6) and the Solo toggle in sync.
    virtual void setMidiSolo (bool /*active*/) {}
    virtual bool isMidiSoloActive() const { return false; }
    virtual void setMidiSoloVoice (int /*engineVoice*/) {}

    // Voice view follows MIDI/controller input: the processor stores the UI
    // voice index (0..5) of the last incoming trigger; the editor consumes it
    // from its timer and switches the voice page when the Settings toggle is on.
    virtual int takeMidiFollowVoice() { return -1; }

    // No pattern-triggered kit follow: only the main preset dropdown changes
    // the kit, and the editor handles that preset -> pattern association.

    // "I feel lucky": randomize the six voices' sound parameters.
    virtual void randomizeKit (uint32_t /*seed*/) {}

    // Local MCP server (Settings -> MCP SERVER).
    virtual bool setMcpEnabled (bool /*enabled*/) { return false; }
    virtual bool isMcpRunning() const { return false; }
    virtual juce::String getMcpStatusText() const { return {}; }
    virtual juce::String getMcpUrl() const { return {}; }
};

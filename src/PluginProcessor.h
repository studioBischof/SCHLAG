#pragma once

// SCHLAG audio processor: APVTS, LXR-02 engine facade, sequencer clock,
// pattern model and (later) preset / morph handling.
// Architecture: docs/ARCHITECTURE.md

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <atomic>
#include <cstdint>
#include <vector>

#include "engine/LxrEngine.h"
#include "engine/LxrResampler.h"
#include "engine/SeqClock.h"
#include "model/PatternModel.h"
#include "model/PresetManager.h"
#include "ui/SchlagController.h"
#include "SafetyStage.h"

struct MockParamDef;

class SchlagAudioProcessor : public juce::AudioProcessor,
                             public SchlagController,
                             private juce::AudioProcessorValueTreeState::Listener
{
public:
    SchlagAudioProcessor();
    ~SchlagAudioProcessor() override;

    // ---- AudioProcessor
    const juce::String getName() const override { return "SCHLAG"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages) override;

    bool hasEditor() const override { return true; }
    juce::AudioProcessorEditor* createEditor() override;

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // ---- editor-facing API
    juce::AudioProcessorValueTreeState& getAPVTS() { return apvts; }
    juce::UndoManager& getUndoManager() { return undoManager; }

    // ---- SchlagController (editor actions)
    schlag::PatternModel* getPatternModel() override { return &patternModel; }
    const schlag::PatternModel* getPatternModel() const { return &patternModel; }
    schlag::PresetManager* getPresetManager() override { return &presetManager; }

    // Transport (used by the editor transport buttons; the host transport wins while it plays).
    void setTransportPlaying (bool shouldPlay) override { internalPlaying.store (shouldPlay, std::memory_order_release); }
    bool isTransportPlaying() const override { return internalPlaying.load (std::memory_order_acquire); }
    void setRecording (bool on) override;
    bool isRecording() const override { return recordingRequested.load (std::memory_order_acquire); }
    void undo() override { undoManager.undo(); }
    void redo() override { undoManager.redo(); }

    // Mixer voice output level (0..1) for the voice-mixer LEDs; see SchlagController.
    float getVoiceLevel (int voice) const override
    {
        return voice >= 0 && voice < 6 ? voiceLevels[(size_t) voice].load (std::memory_order_relaxed) : 0.0f;
    }

    // Master output peak (0..1) for the header meter; see SchlagController.
    float getOutputLevel() const override
    {
        return outputLevel.load (std::memory_order_relaxed);
    }

    // Voice copy/paste (SchlagController).
    void copyVoice (int voice) override;
    bool pasteVoice (int voice) override;
    bool canPasteVoice (int voice) const override;
    void randomizeKit (uint32_t seed) override;

    // Pattern selection / mutes (thread-safe, forwarded to the engine on the audio thread).
    void selectPattern (int nr) { patternModel.requestPattern (nr); }
    void setTrackMuted (int track, bool muted);
    bool isTrackMuted (int track) const;

    // Trigger a voice from the UI (pads / tests).
    void triggerVoice (int voice, uint8_t velocity = 100);

    double getHostSampleRate() const { return currentSampleRate; }

private:
    struct LxrParamPtr
    {
        std::atomic<float>* value = nullptr;
        uint16_t index = 0;
        int offset = 0;
        const MockParamDef* def = nullptr;
    };

    struct FxPtr
    {
        std::atomic<float>* value = nullptr;
        uint16_t fxId = 0;
        bool choice = false;
    };

    void resetSentState();
    void syncParameters();
    void syncSequencer (double bpm);
    void handleMidiMessage (const juce::MidiMessage& message);
    void trigger (uint8_t voice, uint8_t note, uint8_t velocity);
    void publishSequencer();

    // AudioProcessorValueTreeState::Listener: kit A selection loads that
    // preset into the APVTS (suppressed while restoring host state).
    void parameterChanged (const juce::String& parameterID, float newValue) override;

    juce::UndoManager undoManager;
    juce::AudioProcessorValueTreeState apvts;

    schlag::PatternModel patternModel;
    schlag::PresetManager presetManager;
    LxrEngine engine;
    LxrResampler resampler;
    SeqClock clock;
    schlag::SafetyStage safetyStage;

    double currentSampleRate = 48000.0;
    int currentBlockSize = 512;
    bool engineReady = false;

    // Parameter pointers (stable for the APVTS lifetime).
    std::vector<LxrParamPtr> lxrParams;
    std::atomic<float>* masterVolumePtr = nullptr;
    std::atomic<float>* masterTunePtr = nullptr;
    std::atomic<float>* morphPtr = nullptr;
    std::vector<FxPtr> fxPtrs;
    std::atomic<float>* fxOnPtr = nullptr;
    std::atomic<float>* seqOnPtr = nullptr;
    std::atomic<float>* kitFollowPtr = nullptr;
    std::atomic<float>* noteLockPtr = nullptr;
    std::atomic<float>* morphOnPtr = nullptr;
    std::atomic<float>* morphKitBPtr = nullptr;
    std::array<std::atomic<float>*, 6> morphVoicePtrs {};
    std::atomic<float>* midiStartNotePtr = nullptr;
    std::atomic<float>* midiPadKeyLayoutPtr = nullptr;
    std::array<std::atomic<float>*, 6> voiceOutPtrs {};
    bool loadingState = false;

    struct VoiceClip
    {
        int sourceVoice = -1;
        std::vector<float> normalizedValues;
    };
    VoiceClip voiceClip;

    // Audio-thread copies of what was last sent to the engine.
    std::array<int16_t, 256> sentParams {};
    std::array<float, 64> sentFx {};
    int sentFxMode = -1;
    int sentBpm = -1;
    int sentMutes = -1;
    int sentRecord = -1;
    int sentNoteLock = -1;
    bool recorded = false;

    juce::SmoothedValue<float> volumeSmoothed;

    std::atomic<bool> forceSync { false };
    std::atomic<bool> internalPlaying { false };
    std::atomic<bool> recordingRequested { false };
    double internalBeat = 0.0;
    bool internalWasPlaying = false;

    // Pending UI triggers (one bit per voice).
    std::atomic<uint8_t> pendingTriggers { 0 };

    // Output peak per mixer voice (0..1), published once per host block for the editor LEDs.
    std::array<std::atomic<float>, 6> voiceLevels {};
    // Master output peak (0..1) with a time-based release for the header level meter.
    std::atomic<float> outputLevel { 0.0f };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SchlagAudioProcessor)
};

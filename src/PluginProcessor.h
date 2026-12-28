#pragma once

// SCHLAG audio processor: APVTS, LXR-02 engine facade, sequencer clock,
// pattern model and (later) preset / morph handling.
// Architecture: docs/ARCHITECTURE.md

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <vector>

#include "engine/LxrEngine.h"
#include "model/Morph.h"
#include "engine/LxrResampler.h"
#include "engine/SeqClock.h"
#include "model/PatternModel.h"
#include "model/PresetManager.h"
#include "ui/SchlagController.h"
#include "SafetyStage.h"

struct MockParamDef;
class SchlagMcp;

class SchlagAudioProcessor : public juce::AudioProcessor,
                             public SchlagController,
                             private juce::AudioProcessorValueTreeState::Listener,
                             private juce::AsyncUpdater
{
public:
    SchlagAudioProcessor();
    ~SchlagAudioProcessor() override;

    // ---- AudioProcessor
    // Longest practical tail of decays + built-in delay/reverb. Self-oscillating
    // max-feedback settings are unbounded by design, so this is a conservative
    // host hint rather than a hard limit.
    static constexpr double kTailLengthSeconds = 8.0;

    const juce::String getName() const override { return "SCHLAG"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return kTailLengthSeconds; }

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
    LxrEngine& getEngine() { return engine; }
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

    // MIDI Solo (controller + keyboard note pitch/velocity on the selected voice).
    void setMidiSolo (bool active) override;
    bool isMidiSoloActive() const override;
    void setMidiSoloVoice (int engineVoice) override;
    int takeMidiFollowVoice() override;

    // Visual scope data (selected voice/mode captured on the audio thread).
    static constexpr int kScopeBufferSize = 16384; // power of two
    void setScopeSelection (int engineVoice, int mode) override;
    std::uint64_t getScopeRevision() const override;
    int getScopeSource() const override;
    double getScopeSampleRate() const override;
    int readScopeSamples (float* dest, int maxSamples) const override;

    // Live AEG playhead + filter graph spectrum ring (captured on the audio
    // thread after each engine block; lock-free atomics for the editor).
    static constexpr int kVoiceSpectrumRingSize = 4096; // power of two
    bool getVoiceAegDisplay (int voice, float& timeSeconds, float& level) const override;
    std::uint64_t getVoiceSpectrumRevision() const override;
    int readVoiceSpectrumSamples (int voice, float* dest, int maxSamples) const override;
    float getVoiceSpectrumPeak (int voice) const override;
    double getVoiceSpectrumSampleRate() const override;

    // Dispatches queued message-thread work (morphKitA / kit-follow) now.
    // Used by offline tests/harnesses that do not run a message loop.
    void flushPendingAsyncUpdates() { juce::AsyncUpdater::handleUpdateNowIfNeeded(); }

    // Mixer voice output level (0..1) for the voice-mixer LEDs; see SchlagController.
    float getVoiceLevel (int voice) const override
    {
        return voice >= 0 && voice < 6 ? voiceLevels[(size_t) voice].load (std::memory_order_relaxed) : 0.0f;
    }
    void setVoiceSolo (int voice, bool soloed) override;
    bool isVoiceSolo (int voice) const override;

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

    // Local MCP server (Settings -> MCP SERVER). Owned by the processor so it
    // keeps running while the editor window is closed.
    bool setMcpEnabled (bool enabled);
    bool isMcpRunning() const;
    juce::String getMcpStatusText() const;
    juce::String getMcpUrl() const;
    void injectMcpMidiMessage (const juce::MidiMessage& message,
                               int sampleOffset = 0);

    double getHostSampleRate() const { return currentSampleRate.load (std::memory_order_acquire); }

private:
    struct LxrParamPtr
    {
        std::atomic<float>* value = nullptr;
        uint16_t index = 0;
        int offset = 0;
        const MockParamDef* def = nullptr;
        int roleSlot = -1;
    };

    struct VoiceRoleRuntime
    {
        std::atomic<float>* wave = nullptr;
        std::atomic<float>* intValue = nullptr;
        std::atomic<float>* mode = nullptr;
    };

    struct VoiceEngineRuntime
    {
        std::atomic<float>* engine = nullptr;
        std::array<VoiceRoleRuntime, 7> roles {};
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
    void applyMorphKitA (int index);
    void updatePresetMorphTargetFromState();
    void uploadSamplesToEngine();
    void captureScopeBlock();
    void captureVoiceAnimations();
    void pushScopeSamples (const float* samples, int count);
    void handleAsyncUpdate() override;

    // AudioProcessorValueTreeState::Listener: kit A selection loads that
    // preset into the APVTS (suppressed while restoring host state).
    void parameterChanged (const juce::String& parameterID, float newValue) override;

    juce::UndoManager undoManager;
    juce::AudioProcessorValueTreeState apvts;

    std::unique_ptr<SchlagMcp> mcp;
    juce::CriticalSection mcpMidiLock;
    juce::MidiBuffer mcpPendingMidi;

    schlag::PatternModel patternModel;
    schlag::PresetManager presetManager;
    LxrEngine engine;
    LxrResampler resampler;
    SeqClock clock;
    schlag::SafetyStage safetyStage;

    std::atomic<double> currentSampleRate { 48000.0 };
    std::atomic<int> currentBlockSize { 512 };
    std::atomic<bool> engineReady { false };

    // Parameter pointers (stable for the APVTS lifetime).
    std::vector<LxrParamPtr> lxrParams;
    std::atomic<float>* masterVolumePtr = nullptr;
    std::atomic<float>* masterTunePtr = nullptr;
    std::atomic<float>* morphPtr = nullptr;
    std::vector<FxPtr> fxPtrs;
    std::atomic<float>* fxOnPtr = nullptr;
    std::atomic<float>* seqOnPtr = nullptr;
    std::atomic<float>* seqSyncPtr = nullptr;
    std::atomic<float>* noteLockPtr = nullptr;
    std::atomic<float>* morphKitBPtr = nullptr;
    std::array<std::atomic<float>*, 6> voiceMorphPtrs {};
    std::array<VoiceEngineRuntime, 6> voiceEngineRuntime {};
    std::array<int, 6> sentVoiceEngines { -1, -1, -1, -1, -1, -1 };
    // Own Catalyst morph target of the loaded preset (audio-thread snapshot).
    std::atomic<std::shared_ptr<const std::array<uint8_t, schlag::kMorphTargetSize>>>
        presetMorphTargetData {};
    std::array<int16_t, 6> sentVoiceMorphRaw {};
    // Sample-library generation last uploaded into this engine instance.
    int sentSampleGeneration = -1;
    std::atomic<float>* midiStartNotePtr = nullptr;
    std::atomic<float>* midiPadKeyLayoutPtr = nullptr;
    std::atomic<float>* midiOutPtr = nullptr;
    std::array<std::atomic<float>*, 6> voiceOutPtrs {};
    std::atomic<bool> loadingState { false };

    // CLAP can split a host block at parameter events while reporting the same
    // block-start PPQ to every processBlock call. Track the accumulated offset
    // of repeated PPQ values so the sequencer/FX clock stays continuous.
    double lastRawHostPpq = 0.0;
    double hostSplitOffsetBeats = 0.0;
    int lastHostBlockSamples = 0;
    bool haveLastHostPpq = false;

    // morphKitA may be automated from the audio/host thread. Apply the preset
    // load safely on the message thread instead of inside parameterChanged().
    std::atomic<int> pendingMorphKitA { -1 };

    // MIDI Solo (channel 1): selected engine voice (0..6, Hi-Hat open = 6).
    std::atomic<bool> midiSoloEnabled { false };
    std::atomic<int> midiSoloVoice { 0 };
    std::atomic<int> midiFollowVoice { -1 };

    // Sequencer MIDI output: note events drained from the engine queue and
    // written to the host's MIDI output buffer once per processBlock.
    struct PendingMidiOut
    {
        uint8_t status = 0;
        uint8_t data1 = 0;
        uint8_t data2 = 0;
        int samplePosition = 0;
    };
    std::array<PendingMidiOut, 256> pendingMidiOut {};
    int pendingMidiOutCount = 0;
    bool lastMidiOutputEnabled = false;

    // Scope history: captured on the audio thread for the selected voice/mode.
    std::array<std::atomic<float>, kScopeBufferSize> scopeRing {};
    std::atomic<int> scopeWritePos { 0 };
    std::atomic<int> scopeValidSamples { 0 };
    std::atomic<int> scopeSource { -1 }; // mode * 6 + voice
    std::atomic<int> scopeSelectedVoice { 0 };
    std::atomic<int> scopeSelectedMode { 0 };
    std::atomic<std::uint64_t> scopeRevision { 0 };

    // Live AEG graph playhead: time since trigger (seconds, negative = idle)
    // and current envelope output level 0..1 per voice.
    std::array<std::atomic<float>, 6> aegDisplayTime {};
    std::array<std::atomic<float>, 6> aegDisplayLevel {};
    // Last post-voice (pre-routing) blocks per voice for the filter graph's
    // live spectrum background.
    std::array<std::array<std::atomic<float>, kVoiceSpectrumRingSize>, 6>
        voiceSpectrumRing {};
    std::array<std::atomic<int>, 6> voiceSpectrumWritePos {};
    // Peak of the latest engine block per voice (fast idle path for the UI FFT).
    std::array<std::atomic<float>, 6> voiceSpectrumPeak {};
    std::atomic<std::uint64_t> voiceSpectrumRevision { 0 };

    struct VoiceClip
    {
        int sourceVoice = -1;
        int sourceEngine = 0;
        std::vector<float> familyValues;
        std::array<int, 7> roleRaw {};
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
    int sentMasterTune = 999;
    int sentSoloMask = -1;
    bool recorded = false;

    juce::SmoothedValue<float> volumeSmoothed;

    std::atomic<bool> forceSync { false };
    std::atomic<bool> internalPlaying { false };
    std::atomic<bool> recordingRequested { false };
    double internalBeat = 0.0;
    bool internalWasPlaying = false;

    // Pending UI triggers (one bit per voice).
    std::atomic<uint8_t> pendingTriggers { 0 };

    // Voice mixer solo mask (bit per voice slot). UI-only state, not stored in the kit.
    std::atomic<uint8_t> voiceSoloMask { 0 };
    // Output peak per mixer voice (0..1), published once per host block for the editor LEDs.
    std::array<std::atomic<float>, 6> voiceLevels {};
    // Master output peak (0..1) with a time-based release for the header level meter.
    std::atomic<float> outputLevel { 0.0f };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SchlagAudioProcessor)
};

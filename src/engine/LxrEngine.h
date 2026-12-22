#pragma once

// C++ facade over the LXR-02 firmware sound engine (engine/lxr_bridge.h).
//
// The engine keeps all of its state in C globals and is neither thread-safe nor
// reentrant. To support several plugin instances in one process, the engine is
// built as a DLL that is embedded into the plugin; every LxrEngine loads its
// own private copy of that DLL (same approach as LXR-02/src/engine.rs), so the
// C globals are separate per instance. Engine calls happen on the audio thread
// (setParam while preparing is fine too).

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>

class LxrEngine
{
public:
    static constexpr int kBlockFrames = 64;
    static constexpr double kEngineRate = 44140.0;

    LxrEngine();
    ~LxrEngine();

    LxrEngine(const LxrEngine&) = delete;
    LxrEngine& operator=(const LxrEngine&) = delete;

    // Initialise all voices and FX and load the firmware's built-in init kit.
    // The first call loads this instance's private engine DLL copy. Returns
    // false when the DLL copy could not be loaded/initialised.
    bool init();

    // Front-panel sound parameter, 0..LXR_NUM_PARAMS-1, value 0..127.
    void setParam (uint16_t idx, uint8_t value);
    uint8_t getParam (uint16_t idx) const;

    // Volume fader of a voice (0-5), 0..1.
    void setFader (uint8_t voice, float volume);

    // SCHLAG Multi-Out: bit v (0..5) routes voice v to its own output channel
    // (skips its dry main-mix contribution, keeps ENTROPIA sends). The last
    // rendered block of each decimated mono voice is available afterwards.
    void setDirectMask (uint8_t mask);
    void getDirectBlock (uint8_t voice, float* out64) const;
    // SCHLAG scope: last rendered pre-filter block of one voice (0-5), its
    // current amp envelope gain, and current LFO value.
    void getPreBlock (uint8_t voice, float* out64) const;
    float getLfoValue (uint8_t voice) const;
    float getVoiceGain (uint8_t voice) const;

    // Trigger: 0-2 Drum 1-3, 3 Snare, 4 Cymbal, 5 Hihat closed, 6 Hihat open.
    void noteOn (uint8_t voice, uint8_t note, uint8_t velocity);

    // Render one engine block (64 frames) of both stereo outputs, -1..1.
    void render (float* out1L, float* out1R, float* out2L, float* out2R);

    // Peak of every mixer voice (0-2 Drum 1-3, 3 Snare, 4 Cymbal, 5 Hihat) over the
    // blocks rendered since the last call, 0..127. Reading clears the peaks.
    void readVoiceLevels (uint8_t out6[6]);

    // Voices played since the last call, one bit per trigger (0-6).
    uint8_t takeTriggered();

    void setBpm (uint16_t bpm);

    // ---- sequencer
    bool seqReadPattern (uint8_t nr, const uint8_t* data, size_t len);
    void seqWritePattern (uint8_t nr, uint8_t* out);
    void seqStart();
    void seqStop();
    void seqTick();
    void seqSkipSteps (uint32_t steps, uint8_t tickInStep);
    void seqSetPattern (uint8_t nr);
    void seqSetPatternImmediate (uint8_t nr);
    uint8_t seqActivePattern() const;
    uint8_t seqPendingPattern() const;
    uint8_t seqStepIndex (uint8_t track) const;
    float seqShuffle() const;
    void seqSetMutes (uint8_t mask);
    void seqSetRecord (bool on);
    void seqRecord (uint8_t track, uint8_t velocity, uint8_t note);
    void seqSetSong (const uint8_t* patterns, uint8_t count, bool looped, bool enabled);
    uint64_t euklid (uint8_t length, uint8_t steps, uint8_t rotation) const;

    // ---- ENTROPIA MOD FX (lxr_entropia.c), ids as in lxr_bridge.h LXR_FX_*
    void fxSetMode (bool entropia);
    uint8_t fxMode() const;
    void fxSet (uint16_t id, float value);
    // Host position in beats (negative: stopped) and tempo, once per host block.
    void fxClock (double beat, float bpm);

private:
    struct Impl;
    std::unique_ptr<Impl> impl;

    bool load();
    void unload();
};

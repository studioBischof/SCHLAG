#pragma once

// Sequencer patterns shared between the editor, the audio thread and the saved
// state. Ported from LXR-02/src/seq.rs: every pattern is a version 3 .pat file
// (see engine/lxr_bridge.h); the panel edits these bytes and the audio thread
// copies changed patterns into the firmware sequencer.

#include <array>
#include <cstdint>
#include <deque>
#include <mutex>
#include <vector>

namespace schlag
{
using PatternBytes = std::array<uint8_t, 3663>;

constexpr int kNumPatterns = 64;
constexpr int kNumTracks = 7;
constexpr int kSteps = 64;
constexpr uint8_t kDefaultNote = 60;
constexpr uint8_t kNoAutomation = 0xff;
constexpr int kPatternBytes = 3663;

// Euclid generator settings of one track: length 1-16, steps 1-length, rotation 0-15.
struct Euclid
{
    uint8_t length = 16;
    uint8_t steps = 4;
    uint8_t rotation = 0;
};

// One step's settings as the step edit page shows them.
struct StepData
{
    uint8_t velocity = 127;
    uint8_t note = kDefaultNote;
    uint8_t prob = 100; // 0-100 %
    uint8_t flam = 0;   // index into FLAM_NAMES (0=off, 1=x2, 2=x3, 3=x4, 4=x6, 5=x8)
    int8_t shift = 0;   // -7..7
    std::array<int, 2> dest { -1, -1 }; // parameter lock destinations (firmware param numbers), -1 = off
    std::array<uint8_t, 2> value { 0, 0 };

    bool operator== (const StepData& o) const
    {
        return velocity == o.velocity && note == o.note && prob == o.prob && flam == o.flam
               && shift == o.shift && dest == o.dest && value == o.value;
    }
};

// Pure functions on one pattern byte block (ported 1:1 from seq.rs).
PatternBytes emptyPattern();
bool stepOn (const PatternBytes& p, int track, int step);
void toggleStep (PatternBytes& p, int track, int step);
uint8_t shuffleOf (const PatternBytes& p);
void setShuffle (PatternBytes& p, uint8_t value);
uint64_t euclidBits (Euclid e);
void applyEuclid (PatternBytes& p, int track, Euclid e);
StepData getStep (const PatternBytes& p, int track, int step);
void setStep (PatternBytes& p, int track, int step, const StepData& d);
uint8_t trackLength (const PatternBytes& p, int track);
void setTrackLength (PatternBytes& p, int track, uint8_t length);
void clearTrack (PatternBytes& p, int track);
void copyTrack (PatternBytes& p, int from, int to);
int doublePattern (PatternBytes& p);
int halvePattern (PatternBytes& p);
void clearPattern (PatternBytes& p);
int kitNumber (const PatternBytes& p);
void setKitNumber (PatternBytes& p, int kit);
bool isEmpty (const PatternBytes& p);
void lockNotes (PatternBytes& p);
void transposeNotes (PatternBytes& p, int semitones);

// Shared sequencer state between the message thread (editor) and the audio thread.
class PatternModel
{
public:
    PatternModel();

    // ---- editor-side access (message thread)
    std::mutex& getMutex() { return patternsMutex; }
    PatternBytes& pattern (int nr) { return patterns[(size_t) nr]; }
    const PatternBytes& pattern (int nr) const { return patterns[(size_t) nr]; }

    // ---- pattern undo/redo (message thread). One snapshot per gesture or
    // pattern action; beginEditAll() also stores the 64 pattern set + kit map
    // (used before a pattern set load replaces everything).
    void beginEdit (int nr);
    void beginEditAll();
    void clearHistory();
    bool canUndo() const;
    bool canRedo() const;
    bool undo();
    bool redo();

    // Kit-follow mapping for the 64 pattern slots (preset index in
    // PresetManager, -1 = none). Filled when a pattern set is loaded.
    void setPatternKitPreset (int nr, int presetIndex);
    int patternKitPreset (int nr) const;
    void setPatternKitPresets (const std::array<int, kNumPatterns>& presets);
    std::array<int, kNumPatterns> getPatternKitPresets() const;

    // Project id of the pattern set currently loaded (-1 = none / custom).
    // Used to avoid reloading the same set while stepping through presets.
    int loadedProject() const;
    void setLoadedProject (int project);

    void markDirty (int nr);
    void markDirtyBits (uint64_t bits) { dirty.fetch_or (bits, std::memory_order_acq_rel); }
    uint64_t takeDirty(); // audio thread: returns the dirty bits and clears them
    void clearDirty (uint64_t bits) { dirty.fetch_and (~bits, std::memory_order_acq_rel); }
    void markAllDirty();

    // Pattern switch requested by the panel; kNoSelect when nothing was requested.
    // immediate = switch even while the sequencer is running (restart at step 0)
    // instead of waiting for the current pattern to finish.
    // suppressKitFollow skips one global kit-follow load when this request
    // becomes the active pattern (used when a kit preset loads its own pattern).
    static constexpr uint8_t kNoSelect = 0xff;
    void requestPattern (int nr, bool immediate = false, bool suppressKitFollow = false);
    uint8_t takeRequest();
    uint8_t takeRequestWithMode (bool& immediate);
    int takeKitFollowSuppressPattern();

    // ---- state published by the audio thread
    uint8_t activePattern() const { return active.load (std::memory_order_acquire); }
    uint8_t pendingPattern() const { return pending.load (std::memory_order_acquire); }
    bool isRunning() const { return running.load (std::memory_order_acquire); }
    uint8_t stepIndex (int track) const { return step[(size_t) track].load (std::memory_order_acquire); }
    void addFired (uint8_t mask) { fired.fetch_or (mask, std::memory_order_acq_rel); }
    uint8_t firedTriggers();
    void publish (uint8_t activeNr, uint8_t pendingNr, bool isRunningNow, const std::array<uint8_t, kNumTracks>& steps);

    // ---- engine-facing flags (atomics, read by the audio thread)
    std::atomic<uint8_t> mutes { 0 };   // one bit per track
    std::atomic<bool> record { false };

private:
    struct HistoryEntry
    {
        std::vector<std::pair<int, PatternBytes>> slots;
        bool all = false;
        std::array<int, kNumPatterns> kits {};
        int project = -1;
    };

    void pushUndoLocked (HistoryEntry&& entry);

    std::array<PatternBytes, kNumPatterns> patterns;
    std::array<int, kNumPatterns> kitPresets;
    int loadedProjectIndex = -1;
    std::deque<HistoryEntry> undoStack;
    std::deque<HistoryEntry> redoStack;
    mutable std::mutex patternsMutex;
    std::atomic<uint64_t> dirty { 0 };
    std::atomic<uint8_t> select { kNoSelect };
    std::atomic<int> kitFollowSuppressPattern { -1 };

    std::atomic<uint8_t> active { 0 };
    std::atomic<uint8_t> pending { 0 };
    std::atomic<bool> running { false };
    std::array<std::atomic<uint8_t>, kNumTracks> step {};
    std::atomic<uint8_t> fired { 0 };
};
} // namespace schlag

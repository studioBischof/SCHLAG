#include "PatternModel.h"

#include <algorithm>
#include <bit>
#include <utility>

namespace schlag
{
namespace
{
constexpr size_t kMaxPatternHistory = 32;

constexpr int kMainStepsOffset = 8 + 6 + kNumTracks * kSteps * 8;
constexpr int kShuffleOffset = kMainStepsOffset + kNumTracks * 4 * 2;
constexpr int kLengthOffset = kShuffleOffset + 1;
constexpr int kKitOffset = kPatternBytes - 1;
constexpr int kTrackBytes = kSteps * 8;
constexpr int kStepBytes = 7;

int stepAt (int track, int step) { return 14 + track * kTrackBytes + step * kStepBytes; }
int timingAt (int track, int step) { return 14 + track * kTrackBytes + kSteps * kStepBytes + step; }

// The sequencer stores automation targets in its own numbering: front panel
// parameter numbers below 128 are one higher there (CortexParser FRONT_SET_P1_DEST);
// raw 128 is the first CC2 target (firmware parameter 128, MIDI data1 0).
int destFromSeq (uint8_t n)
{
    if (n == kNoAutomation || n == 0)
        return -1;
    if (n == 128)
        return 128;
    return n < 128 ? (int) n - 1 : (int) n;
}

uint8_t destToSeq (int p)
{
    if (p < 0 || p == 0)
        return kNoAutomation;
    if (p < 128)
        return (uint8_t) (p + 1);
    return (uint8_t) std::min (p, 254);
}

struct EuclidGen
{
    int nextCnt1 = 0;
    uint16_t originalLength = 16;
    uint64_t buffer = 0;

    // getObjSize(): bits up to the highest set one, at least 1
    static int objSize (uint16_t group)
    {
        const int size = (int) std::bit_width ((unsigned) group);
        return std::max (size, 1);
    }

    // euklid_calcRecursive(), with the firmware's 16 bit groups
    void calc (uint8_t length, uint8_t steps, uint16_t group1, uint16_t group2)
    {
        const int remainder = steps != 0 ? (int) length % (int) steps : 0;
        if (nextCnt1 == 0)
            nextCnt1 = (int) steps;
        const int objectCnt1 = nextCnt1;
        const int objSize1 = objSize (group1);
        const int objSize2 = objSize (group2);
        const int objCnt2 = ((int) originalLength - objectCnt1 * objSize1) / objSize2;
        nextCnt1 = std::min (objectCnt1, objCnt2);

        if (objCnt2 <= 1)
        {
            int pos = 0;
            const std::pair<int, int> counts[2] = { { objectCnt1, objSize1 }, { objCnt2, objSize2 } };
            const uint16_t groups[2] = { group1, group2 };
            for (int g = 0; g < 2; ++g)
            {
                for (int c = 0; c < std::max (0, counts[g].first); ++c)
                {
                    for (int j = counts[g].second - 1; j >= 0; --j)
                    {
                        if ((groups[g] & (1u << j)) != 0 && pos < 64)
                            buffer |= (uint64_t) 1 << pos;
                        ++pos;
                    }
                }
            }
            return;
        }

        const uint16_t originalGroup1 = group1;
        // Rust: u16::wrapping_shl -> keep to 16 bits
        group1 = (uint16_t) ((uint32_t) group1 << objSize2);
        for (int i = 0; i < objSize2; ++i)
            if ((group2 & (1u << i)) != 0)
                group1 = (uint16_t) (group1 | (1u << i));
        const uint16_t g2 = objCnt2 - objectCnt1 > 0 ? group2 : originalGroup1;
        calc (steps, (uint8_t) remainder, group1, g2);
    }
};

void copyStep (PatternBytes& p, int track, int from, int to)
{
    const int src = stepAt (track, from);
    const int dst = stepAt (track, to);
    std::copy_n (p.begin() + src, kStepBytes, p.begin() + dst);
    p[(size_t) timingAt (track, to)] = p[(size_t) timingAt (track, from)];
    if (stepOn (p, track, from) != stepOn (p, track, to))
        toggleStep (p, track, to);
}
} // namespace

PatternBytes emptyPattern()
{
    PatternBytes p {};
    for (int i = 0; i < 8; ++i)
        p[(size_t) i] = 0;
    const char* magic = "PatV03";
    for (int i = 0; i < 6; ++i)
        p[(size_t) (8 + i)] = (uint8_t) magic[i];
    int at = 14;
    for (int t = 0; t < kNumTracks; ++t)
    {
        for (int k = 0; k < kSteps; ++k)
        {
            const uint8_t volume = k % 8 == 0 ? (uint8_t) (0x80 | 127) : (uint8_t) 127;
            p[(size_t) at++] = volume;
            p[(size_t) at++] = 100;
            p[(size_t) at++] = 60;
            p[(size_t) at++] = 0xff;
            p[(size_t) at++] = 0;
            p[(size_t) at++] = 0xff;
            p[(size_t) at++] = 0;
        }
        for (int k = 0; k < kSteps; ++k)
            p[(size_t) at++] = 0x70;
    }
    for (int i = 0; i < kNumTracks * 4 * 2; ++i)
        p[(size_t) at++] = 0;
    p[(size_t) at++] = 0; // shuffle
    for (int t = 0; t < kNumTracks; ++t)
        p[(size_t) at++] = 16;
    p[(size_t) at++] = 0; // kit
    return p;
}

bool stepOn (const PatternBytes& p, int track, int step)
{
    const int at = kMainStepsOffset + (track * 4 + step / 16) * 2;
    const uint16_t bits = (uint16_t) ((uint16_t) p[(size_t) at] | ((uint16_t) p[(size_t) at + 1] << 8));
    return (bits & (1u << (step % 16))) != 0;
}

void toggleStep (PatternBytes& p, int track, int step)
{
    const int at = kMainStepsOffset + (track * 4 + step / 16) * 2;
    uint16_t bits = (uint16_t) ((uint16_t) p[(size_t) at] | ((uint16_t) p[(size_t) at + 1] << 8));
    bits ^= (uint16_t) (1u << (step % 16));
    p[(size_t) at] = (uint8_t) (bits & 0xff);
    p[(size_t) at + 1] = (uint8_t) (bits >> 8);
}

uint8_t shuffleOf (const PatternBytes& p) { return p[(size_t) kShuffleOffset]; }

void setShuffle (PatternBytes& p, uint8_t value)
{
    p[(size_t) kShuffleOffset] = std::min<uint8_t> (value, 127);
}

uint64_t euclidBits (Euclid e)
{
    const uint8_t length = std::max<uint8_t> (e.length, 1);
    const uint8_t steps = std::clamp<uint8_t> (e.steps, 1, length);
    EuclidGen gen;
    gen.nextCnt1 = 0;
    gen.originalLength = length;
    gen.buffer = 0;
    gen.calc (length, steps, 1, 0);
    const uint8_t rotation = e.rotation;
    if (rotation != 0 && length != 1 && rotation % length != 0)
    {
        const uint32_t amount = (uint32_t) (rotation % length);
        const uint64_t b = gen.buffer;
        gen.buffer = (b << amount) | (b >> ((uint32_t) length - amount));
        const uint64_t mask = length >= 64 ? ~(uint64_t) 0 : (((uint64_t) 1 << length) - 1);
        gen.buffer &= mask;
    }
    return gen.buffer;
}

void applyEuclid (PatternBytes& p, int track, Euclid e)
{
    const uint64_t bits = euclidBits (e);
    for (int bar = 0; bar < 4; ++bar)
    {
        const int at = kMainStepsOffset + (track * 4 + bar) * 2;
        const uint16_t v = (uint16_t) (bits >> (16 * bar));
        p[(size_t) at] = (uint8_t) (v & 0xff);
        p[(size_t) at + 1] = (uint8_t) (v >> 8);
    }
    // 16 is stored as 0, the default length
    p[(size_t) (kLengthOffset + track)] = e.length == 16 ? 0 : e.length;
}

StepData getStep (const PatternBytes& p, int track, int step)
{
    const int at = stepAt (track, step);
    const uint8_t timing = p[(size_t) timingAt (track, step)];
    StepData d;
    d.velocity = (uint8_t) (p[(size_t) at] & 0x7f);
    d.prob = p[(size_t) at + 1];
    d.note = (uint8_t) (p[(size_t) at + 2] & 0x7f);
    d.dest = { destFromSeq (p[(size_t) at + 3]), destFromSeq (p[(size_t) at + 5]) };
    d.value = { p[(size_t) at + 4], p[(size_t) at + 6] };
    d.flam = std::min<uint8_t> ((uint8_t) (timing & 0x0f), 5);
    d.shift = (int8_t) std::clamp<int> ((int) (timing >> 4) - 7, -7, 7);
    return d;
}

void setStep (PatternBytes& p, int track, int step, const StepData& d)
{
    const int at = stepAt (track, step);
    // keep the sub step active bit
    p[(size_t) at] = (uint8_t) ((p[(size_t) at] & 0x80) | std::min<uint8_t> (d.velocity, 127));
    p[(size_t) at + 1] = std::min<uint8_t> (d.prob, 100);
    p[(size_t) at + 2] = std::min<uint8_t> (d.note, 127);
    p[(size_t) at + 3] = destToSeq (d.dest[0]);
    p[(size_t) at + 4] = std::min<uint8_t> (d.value[0], 127);
    p[(size_t) at + 5] = destToSeq (d.dest[1]);
    p[(size_t) at + 6] = std::min<uint8_t> (d.value[1], 127);
    const int8_t shift = std::clamp<int8_t> (d.shift, -7, 7);
    p[(size_t) timingAt (track, step)] = (uint8_t) (std::min<uint8_t> (d.flam, 5) | (uint8_t) ((shift + 7) << 4));
}

uint8_t trackLength (const PatternBytes& p, int track)
{
    const uint8_t n = p[(size_t) (kLengthOffset + track)];
    return n == 0 ? 16 : std::min<uint8_t> (n, 64);
}

void setTrackLength (PatternBytes& p, int track, uint8_t length)
{
    p[(size_t) (kLengthOffset + track)] = std::clamp<uint8_t> (length, 1, 64);
}

void clearTrack (PatternBytes& p, int track)
{
    const PatternBytes empty = emptyPattern();
    const int at = 14 + track * kTrackBytes;
    std::copy_n (empty.begin() + at, kTrackBytes, p.begin() + at);
    const int mainAt = kMainStepsOffset + track * 8;
    std::fill_n (p.begin() + mainAt, 8, (uint8_t) 0);
    p[(size_t) (kLengthOffset + track)] = 16;
}

void copyTrack (PatternBytes& p, int from, int to)
{
    if (from == to)
        return;
    const int src = 14 + from * kTrackBytes;
    const int dst = 14 + to * kTrackBytes;
    std::copy_n (p.begin() + src, kTrackBytes, p.begin() + dst);
    const int mainSrc = kMainStepsOffset + from * 8;
    const int mainDst = kMainStepsOffset + to * 8;
    std::copy_n (p.begin() + mainSrc, 8, p.begin() + mainDst);
    p[(size_t) (kLengthOffset + to)] = p[(size_t) (kLengthOffset + from)];
}

int doublePattern (PatternBytes& p)
{
    int changed = 0;
    for (int track = 0; track < kNumTracks; ++track)
    {
        const int length = (int) trackLength (p, track);
        if (length * 2 > kSteps)
            continue;
        for (int step = 0; step < length; ++step)
            copyStep (p, track, step, step + length);
        setTrackLength (p, track, (uint8_t) (length * 2));
        ++changed;
    }
    return changed;
}

int halvePattern (PatternBytes& p)
{
    int changed = 0;
    for (int track = 0; track < kNumTracks; ++track)
    {
        const uint8_t length = trackLength (p, track);
        if (length > 1)
        {
            setTrackLength (p, track, (uint8_t) (length / 2));
            ++changed;
        }
    }
    return changed;
}

void clearPattern (PatternBytes& p)
{
    for (int track = 0; track < kNumTracks; ++track)
        clearTrack (p, track);
}

int kitNumber (const PatternBytes& p) { return p[(size_t) kKitOffset]; }

void setKitNumber (PatternBytes& p, int kit)
{
    p[(size_t) kKitOffset] = (uint8_t) std::clamp (kit, 0, kNumPatterns - 1);
}

bool isEmpty (const PatternBytes& p)
{
    for (int i = 0; i < kNumTracks * 4; ++i)
        if (p[(size_t) (kMainStepsOffset + i * 2)] != 0 || p[(size_t) (kMainStepsOffset + i * 2 + 1)] != 0)
            return false;
    return true;
}

void lockNotes (PatternBytes& p)
{
    for (int track = 0; track < kNumTracks; ++track)
        for (int step = 0; step < kSteps; ++step)
            p[(size_t) (stepAt (track, step) + 2)] = kDefaultNote;
}

void transposeNotes (PatternBytes& p, int semitones)
{
    if (semitones == 0)
        return;
    for (int track = 0; track < kNumTracks; ++track)
    {
        for (int step = 0; step < kSteps; ++step)
        {
            uint8_t& note = p[(size_t) (stepAt (track, step) + 2)];
            note = (uint8_t) std::clamp ((int) note + semitones, 0, 127);
        }
    }
}

PatternModel::PatternModel()
{
    for (auto& p : patterns)
        p = emptyPattern();
    kitPresets.fill (-1);
    loadedProjectIndex = -1;
    for (auto& s : step)
        s.store (0, std::memory_order_relaxed);
    dirty.store (0, std::memory_order_relaxed);
}

void PatternModel::pushUndoLocked (HistoryEntry&& entry)
{
    if (undoStack.size() >= kMaxPatternHistory)
        undoStack.pop_front();
    undoStack.push_back (std::move (entry));
    redoStack.clear();
}

void PatternModel::beginEdit (int nr)
{
    if (nr < 0 || nr >= kNumPatterns)
        return;
    std::lock_guard<std::mutex> lock (patternsMutex);
    HistoryEntry entry;
    entry.slots.emplace_back (nr, patterns[(size_t) nr]);
    pushUndoLocked (std::move (entry));
}

void PatternModel::beginEditAll()
{
    std::lock_guard<std::mutex> lock (patternsMutex);
    HistoryEntry entry;
    entry.all = true;
    entry.kits = kitPresets;
    entry.project = loadedProjectIndex;
    entry.slots.reserve (kNumPatterns);
    for (int nr = 0; nr < kNumPatterns; ++nr)
        entry.slots.emplace_back (nr, patterns[(size_t) nr]);
    pushUndoLocked (std::move (entry));
}

void PatternModel::clearHistory()
{
    std::lock_guard<std::mutex> lock (patternsMutex);
    undoStack.clear();
    redoStack.clear();
}

bool PatternModel::canUndo() const
{
    std::lock_guard<std::mutex> lock (patternsMutex);
    return ! undoStack.empty();
}

bool PatternModel::canRedo() const
{
    std::lock_guard<std::mutex> lock (patternsMutex);
    return ! redoStack.empty();
}

bool PatternModel::undo()
{
    std::lock_guard<std::mutex> lock (patternsMutex);
    if (undoStack.empty())
        return false;
    HistoryEntry action = std::move (undoStack.back());
    undoStack.pop_back();
    HistoryEntry inverse;
    inverse.all = action.all;
    inverse.kits = kitPresets;
    inverse.project = loadedProjectIndex;
    inverse.slots.reserve (action.slots.size());
    for (const auto& slot : action.slots)
    {
        inverse.slots.emplace_back (slot.first, patterns[(size_t) slot.first]);
        patterns[(size_t) slot.first] = slot.second;
    }
    if (action.all)
    {
        kitPresets = action.kits;
        loadedProjectIndex = action.project;
        markAllDirty();
    }
    else
    {
        for (const auto& slot : action.slots)
            markDirty (slot.first);
    }
    if (redoStack.size() >= kMaxPatternHistory)
        redoStack.pop_front();
    redoStack.push_back (std::move (inverse));
    return true;
}

bool PatternModel::redo()
{
    std::lock_guard<std::mutex> lock (patternsMutex);
    if (redoStack.empty())
        return false;
    HistoryEntry action = std::move (redoStack.back());
    redoStack.pop_back();
    HistoryEntry inverse;
    inverse.all = action.all;
    inverse.kits = kitPresets;
    inverse.project = loadedProjectIndex;
    inverse.slots.reserve (action.slots.size());
    for (const auto& slot : action.slots)
    {
        inverse.slots.emplace_back (slot.first, patterns[(size_t) slot.first]);
        patterns[(size_t) slot.first] = slot.second;
    }
    if (action.all)
    {
        kitPresets = action.kits;
        loadedProjectIndex = action.project;
        markAllDirty();
    }
    else
    {
        for (const auto& slot : action.slots)
            markDirty (slot.first);
    }
    if (undoStack.size() >= kMaxPatternHistory)
        undoStack.pop_front();
    undoStack.push_back (std::move (inverse));
    return true;
}

void PatternModel::setPatternKitPreset (int nr, int presetIndex)
{
    if (nr < 0 || nr >= kNumPatterns)
        return;
    std::lock_guard<std::mutex> lock (patternsMutex);
    kitPresets[(size_t) nr] = presetIndex;
}

void PatternModel::setPatternKitPresets (const std::array<int, kNumPatterns>& presets)
{
    std::lock_guard<std::mutex> lock (patternsMutex);
    kitPresets = presets;
}

int PatternModel::patternKitPreset (int nr) const
{
    if (nr < 0 || nr >= kNumPatterns)
        return -1;
    std::lock_guard<std::mutex> lock (patternsMutex);
    return kitPresets[(size_t) nr];
}

std::array<int, kNumPatterns> PatternModel::getPatternKitPresets() const
{
    std::lock_guard<std::mutex> lock (patternsMutex);
    return kitPresets;
}

int PatternModel::loadedProject() const
{
    std::lock_guard<std::mutex> lock (patternsMutex);
    return loadedProjectIndex;
}

void PatternModel::setLoadedProject (int project)
{
    std::lock_guard<std::mutex> lock (patternsMutex);
    loadedProjectIndex = project;
}

void PatternModel::markDirty (int nr)
{
    if (nr >= 0 && nr < kNumPatterns)
        dirty.fetch_or ((uint64_t) 1 << nr, std::memory_order_acq_rel);
}

uint64_t PatternModel::takeDirty()
{
    return dirty.exchange (0, std::memory_order_acq_rel);
}

void PatternModel::markAllDirty()
{
    dirty.fetch_or (~(uint64_t) 0, std::memory_order_acq_rel);
}

void PatternModel::requestPattern (int nr, bool immediate, bool suppressKitFollow)
{
    if (nr < 0 || nr >= kNumPatterns)
        return;
    // Low 6 bits: pattern 0..63; bit 7: switch immediately while running.
    uint8_t value = (uint8_t) nr;
    if (immediate)
        value |= 0x80;
    // Store the one-shot kit-follow suppression before publishing the request
    // so the audio thread sees it when it consumes `select`.
    kitFollowSuppressPattern.store (suppressKitFollow ? nr : -1, std::memory_order_release);
    select.store (value, std::memory_order_release);
}

int PatternModel::takeKitFollowSuppressPattern()
{
    return kitFollowSuppressPattern.exchange (-1, std::memory_order_acq_rel);
}

uint8_t PatternModel::takeRequest()
{
    const uint8_t value = select.exchange (kNoSelect, std::memory_order_acq_rel);
    return value == kNoSelect ? kNoSelect : (uint8_t) (value & 0x3f);
}

uint8_t PatternModel::takeRequestWithMode (bool& immediate)
{
    const uint8_t value = select.exchange (kNoSelect, std::memory_order_acq_rel);
    if (value == kNoSelect)
    {
        immediate = false;
        return kNoSelect;
    }
    immediate = (value & 0x80) != 0;
    return (uint8_t) (value & 0x3f);
}

uint8_t PatternModel::firedTriggers()
{
    return fired.exchange (0, std::memory_order_acq_rel);
}

void PatternModel::publish (uint8_t activeNr, uint8_t pendingNr, bool isRunningNow,
                            const std::array<uint8_t, kNumTracks>& steps)
{
    active.store (activeNr, std::memory_order_release);
    pending.store (pendingNr, std::memory_order_release);
    running.store (isRunningNow, std::memory_order_release);
    for (int t = 0; t < kNumTracks; ++t)
        step[(size_t) t].store (steps[(size_t) t], std::memory_order_release);
}
} // namespace schlag

// Standalone unit test for src/model/PatternModel.* (no JUCE, no framework).
// Mirrors the semantics and the tests of LXR-02/src/seq.rs (Pattern-Byteformat PatV03).
//
// Build (from the repo root, after vcvars64):
//   cl /nologo /std:c++20 /EHsc /W3 /I src tests\PatternModelTest.cpp src\model\PatternModel.cpp /Fe:PatternModelTest.exe
//
// Exit code 0 = all checks passed, 1 = at least one check failed.

#include "model/PatternModel.h"

#include <array>
#include <bit>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <mutex>

using namespace schlag;

namespace
{
// Pattern byte layout (PatV03), same offsets as in seq.rs.
constexpr int kMainStepsOffset = 8 + 6 + kNumTracks * kSteps * 8;
constexpr int kShuffleOffset = kMainStepsOffset + kNumTracks * 4 * 2;
constexpr int kLengthOffset = kShuffleOffset + 1;
constexpr int kKitOffset = kPatternBytes - 1;
constexpr int kTrackBytes = kSteps * 8;
constexpr int kStepBytes = 7;

constexpr int stepAt (int track, int step) { return 14 + track * kTrackBytes + step * kStepBytes; }
constexpr int timingAt (int track, int step) { return 14 + track * kTrackBytes + kSteps * kStepBytes + step; }

int gPassed = 0;
int gFailed = 0;

void checkImpl (bool ok, const char* expr, int line)
{
    if (ok)
        ++gPassed;
    else
    {
        ++gFailed;
        std::printf ("FAIL line %d: %s\n", line, expr);
    }
}

#define CHECK(expr) checkImpl (static_cast<bool> (expr), #expr, __LINE__)

bool allNotesAre (const PatternBytes& p, uint8_t expected)
{
    for (int t = 0; t < kNumTracks; ++t)
        for (int s = 0; s < kSteps; ++s)
            if (getStep (p, t, s).note != expected)
                return false;
    return true;
}

void testEmptyPattern()
{
    const PatternBytes p = emptyPattern();
    CHECK (p.size() == 3663);
    CHECK (kPatternBytes == 3663);
    CHECK (kNumPatterns == 64 && kNumTracks == 7 && kSteps == 64 && kDefaultNote == 60);
    CHECK (kNoAutomation == 0xff);

    bool first8Zero = true;
    for (int i = 0; i < 8; ++i)
        first8Zero = first8Zero && p[(size_t) i] == 0;
    CHECK (first8Zero);
    CHECK (std::memcmp (p.data() + 8, "PatV03", 6) == 0);
    CHECK (p[8] == 'P' && p[9] == 'a' && p[10] == 't' && p[11] == 'V' && p[12] == '0' && p[13] == '3');

    CHECK (isEmpty (p));
    CHECK (kitNumber (p) == 0);
    CHECK (p[kKitOffset] == 0);
    CHECK (shuffleOf (p) == 0);
    CHECK (p[kShuffleOffset] == 0);

    for (int t = 0; t < kNumTracks; ++t)
    {
        CHECK (trackLength (p, t) == 16);
        CHECK (p[kLengthOffset + t] == 16);
    }

    bool mainZero = true;
    for (int i = 0; i < kNumTracks * 4 * 2; ++i)
        mainZero = mainZero && p[kMainStepsOffset + i] == 0;
    CHECK (mainZero);

    for (int t = 0; t < kNumTracks; ++t)
    {
        bool stepsOk = true;
        bool timingOk = true;
        for (int s = 0; s < kSteps; ++s)
        {
            const int at = stepAt (t, s);
            const uint8_t volume = s % 8 == 0 ? (uint8_t) (0x80 | 127) : (uint8_t) 127;
            stepsOk = stepsOk && p[at] == volume && p[at + 1] == 100 && p[at + 2] == 60
                      && p[at + 3] == 0xff && p[at + 4] == 0 && p[at + 5] == 0xff && p[at + 6] == 0;
            timingOk = timingOk && p[timingAt (t, s)] == 0x70;
        }
        CHECK (stepsOk);
        CHECK (timingOk);
    }

    const StepData def;
    CHECK (def.velocity == 127 && def.note == 60 && def.prob == 100 && def.flam == 0 && def.shift == 0);
    CHECK (def.dest == (std::array<int, 2>{ -1, -1 }));
    CHECK (def.value == (std::array<uint8_t, 2>{ 0, 0 }));

    for (int t = 0; t < kNumTracks; ++t)
    {
        bool ok = true;
        for (int s = 0; s < kSteps; ++s)
        {
            const StepData d = getStep (p, t, s);
            ok = ok && d.velocity == 127 && d.prob == 100 && d.note == 60
                 && d.dest == (std::array<int, 2>{ -1, -1 })
                 && d.value == (std::array<uint8_t, 2>{ 0, 0 })
                 && d.flam == 0 && d.shift == 0;
        }
        CHECK (ok);
    }
}

void testToggleSteps()
{
    // Raw bit positions, all 4 bars of track 0 and the start of track 1.
    {
        PatternBytes p = emptyPattern();
        toggleStep (p, 0, 0);
        CHECK (stepOn (p, 0, 0));
        CHECK (p[kMainStepsOffset] == 0x01 && p[kMainStepsOffset + 1] == 0x00);
        toggleStep (p, 0, 15);
        CHECK (stepOn (p, 0, 15));
        CHECK (p[kMainStepsOffset] == 0x01 && p[kMainStepsOffset + 1] == 0x80);
        toggleStep (p, 0, 16); // bar 1
        CHECK (stepOn (p, 0, 16));
        CHECK (p[kMainStepsOffset + 2] == 0x01 && p[kMainStepsOffset + 3] == 0x00);
        toggleStep (p, 0, 63); // bar 3, bit 15
        CHECK (stepOn (p, 0, 63));
        CHECK (p[kMainStepsOffset + 6] == 0x00 && p[kMainStepsOffset + 7] == 0x80);
        toggleStep (p, 1, 0); // track 1 bar 0
        CHECK (stepOn (p, 1, 0));
        CHECK (p[kMainStepsOffset + 8] == 0x01 && p[kMainStepsOffset + 9] == 0x00);
        CHECK (stepOn (p, 0, 0) && stepOn (p, 0, 15) && stepOn (p, 0, 16) && stepOn (p, 0, 63));
        CHECK (!isEmpty (p));
    }

    const PatternBytes empty = emptyPattern();

    // Every step of every track and bar, independence of tracks, toggle -> toggle roundtrip.
    for (int t = 0; t < kNumTracks; ++t)
    {
        PatternBytes p = empty;
        for (int s = 0; s < kSteps; ++s)
            toggleStep (p, t, s);
        bool ownOn = true;
        for (int s = 0; s < kSteps; ++s)
            ownOn = ownOn && stepOn (p, t, s);
        CHECK (ownOn);

        bool othersOff = true;
        for (int ot = 0; ot < kNumTracks; ++ot)
            if (ot != t)
                for (int s = 0; s < kSteps; ++s)
                    othersOff = othersOff && !stepOn (p, ot, s);
        CHECK (othersOff);

        for (int s = 0; s < kSteps; ++s)
            toggleStep (p, t, s);
        CHECK (p == empty); // roundtrip toggle -> toggle
        CHECK (isEmpty (p));
    }

    // Tracks independent from each other.
    {
        PatternBytes p = empty;
        for (int t = 0; t < kNumTracks; ++t)
            toggleStep (p, t, t * 9);
        bool ok = true;
        for (int t = 0; t < kNumTracks; ++t)
            for (int s = 0; s < kSteps; ++s)
                ok = ok && stepOn (p, t, s) == (s == t * 9);
        CHECK (ok);
    }
}

void testEuclid()
{
    auto bits = [] (int l, int s, int r)
    {
        return euclidBits (Euclid{ (uint8_t) l, (uint8_t) s, (uint8_t) r });
    };

    const Euclid def;
    CHECK (def.length == 16 && def.steps == 4 && def.rotation == 0);
    CHECK (bits (16, 4, 0) == 0x1111ull); // four on the floor
    CHECK (bits (16, 4, 0) == euclidBits (Euclid{}));
    CHECK (std::popcount (bits (8, 3, 0)) == 3u); // tresillo has 3 hits in 8
    CHECK (bits (16, 16, 0) == 0xffffull);
    CHECK (std::popcount (bits (5, 2, 0)) == 2u);

    // Rotation keeps the hit count and stays inside the length.
    for (int r = 0; r < 16; ++r)
    {
        CHECK (std::popcount (bits (16, 5, r)) == 5u);
        CHECK ((bits (13, 5, r) >> 13) == 0);
        CHECK (std::popcount (bits (13, 5, r)) == 5u);
    }

    // Rotation 0 and rotation == multiple of the length leave the pattern unchanged.
    for (int l = 1; l <= 16; ++l)
    {
        const int s = l < 4 ? l : 4;
        const uint64_t base = bits (l, s, 0);
        CHECK (bits (l, s, 0) == base);
        CHECK (bits (l, s, l) == base); // rotation == length
        if (2 * l <= 255)
            CHECK (bits (l, s, 2 * l) == base);
        if (16 % l == 0)
            CHECK (bits (l, s, 16) == base);
    }

    // Actual shift on a known rhythm: 0x1111 rotated left by 1 is 0x2222.
    CHECK (bits (16, 4, 1) == 0x2222ull);
    CHECK (bits (16, 4, 4) == 0x1111ull); // period 4
    CHECK (bits (8, 3, 8) == bits (8, 3, 0));
    CHECK (bits (13, 5, 13) == bits (13, 5, 0));

    // Steps above length clamp to length; length 0 is treated as 1.
    CHECK (std::popcount (bits (8, 20, 0)) == 8u);
    CHECK ((bits (8, 20, 0) >> 8) == 0);
    CHECK (bits (0, 0, 0) == 1ull);
    CHECK (bits (1, 1, 5) == 1ull);

    // Full sweep: length 1..16 x steps 1..length x rotation 0..15.
    for (int l = 1; l <= 16; ++l)
    {
        for (int s = 1; s <= l; ++s)
        {
            for (int r = 0; r < 16; ++r)
            {
                const uint64_t b = bits (l, s, r);
                CHECK (std::popcount (b) == (unsigned) (s < l ? s : l));
                CHECK ((b >> l) == 0);
            }
        }
    }
}

void testApplyEuclid()
{
    const PatternBytes empty = emptyPattern();
    PatternBytes p = empty;
    toggleStep (p, 2, 40);

    const Euclid e{ 12, 5, 2 };
    applyEuclid (p, 3, e);
    const uint64_t expected = euclidBits (e);

    bool steps = true;
    for (int s = 0; s < kSteps; ++s)
        steps = steps && stepOn (p, 3, s) == (((expected >> s) & 1ull) != 0);
    CHECK (steps);

    bool raw = true;
    for (int bar = 0; bar < 4; ++bar)
    {
        const int at = kMainStepsOffset + (3 * 4 + bar) * 2;
        const uint16_t v = (uint16_t) (expected >> (16 * bar));
        raw = raw && p[at] == (uint8_t) (v & 0xff) && p[at + 1] == (uint8_t) (v >> 8);
    }
    CHECK (raw);

    CHECK (stepOn (p, 2, 40)); // other tracks keep their steps
    CHECK (p[kLengthOffset + 3] == 12);
    CHECK (trackLength (p, 3) == 12);
    CHECK (p[kLengthOffset + 2] == 16);

    // Only track 3's main step bits and length byte changed.
    PatternBytes ref = empty;
    toggleStep (ref, 2, 40);
    for (int bar = 0; bar < 4; ++bar)
    {
        const int at = kMainStepsOffset + (3 * 4 + bar) * 2;
        const uint16_t v = (uint16_t) (expected >> (16 * bar));
        ref[at] = (uint8_t) (v & 0xff);
        ref[at + 1] = (uint8_t) (v >> 8);
    }
    ref[kLengthOffset + 3] = 12;
    CHECK (p == ref);

    // 16 is stored as the default length 0.
    applyEuclid (p, 3, Euclid{});
    CHECK (p[kLengthOffset + 3] == 0);
    CHECK (trackLength (p, 3) == 16);
    bool defaultBits = true;
    for (int s = 0; s < kSteps; ++s)
        defaultBits = defaultBits && stepOn (p, 3, s) == (((0x1111ull >> s) & 1ull) != 0);
    CHECK (defaultBits);
}

void testShuffle()
{
    PatternBytes p = emptyPattern();
    setShuffle (p, 200);
    CHECK (shuffleOf (p) == 127);
    CHECK (p[kShuffleOffset] == 127);
    PatternBytes ref = emptyPattern();
    ref[kShuffleOffset] = 127;
    CHECK (p == ref);
    setShuffle (p, 64);
    CHECK (shuffleOf (p) == 64);
    setShuffle (p, 127);
    CHECK (shuffleOf (p) == 127);
    setShuffle (p, 0);
    CHECK (shuffleOf (p) == 0);
}

void testStepData()
{
    const PatternBytes empty = emptyPattern();
    const StepData d{ 90, 64, 50, 3, -4, { 8, 200 }, { 100, 3 } };

    PatternBytes q = empty;
    const PatternBytes before = empty;
    setStep (q, 4, 17, d);
    CHECK (getStep (q, 4, 17) == d);
    CHECK (getStep (q, 4, 18) == getStep (before, 4, 18));
    CHECK (getStep (q, 4, 16) == getStep (before, 4, 16));
    CHECK ((q[stepAt (4, 17)] & 0x80) == (before[stepAt (4, 17)] & 0x80)); // sub step bit kept
    CHECK (q[stepAt (4, 17)] == 90);
    CHECK (q[stepAt (4, 17) + 1] == 50);
    CHECK (q[stepAt (4, 17) + 2] == 64);
    CHECK (q[stepAt (4, 17) + 3] == 9); // front parameter 8 is 9 in the sequencer's numbering
    CHECK (q[stepAt (4, 17) + 4] == 100);
    CHECK (q[stepAt (4, 17) + 5] == 200);
    CHECK (q[stepAt (4, 17) + 6] == 3);
    CHECK (q[timingAt (4, 17)] == (uint8_t) (3 | (3 << 4))); // flam 3, shift -4 + 7 = 3

    // No other byte changed.
    bool onlyStep = true;
    for (int i = 0; i < (int) q.size(); ++i)
    {
        const bool inStep = i >= stepAt (4, 17) && i < stepAt (4, 17) + kStepBytes;
        const bool inTiming = i == timingAt (4, 17);
        if (!inStep && !inTiming)
            onlyStep = onlyStep && q[i] == before[i];
    }
    CHECK (onlyStep);

    // Sub step active bit (0x80 in the velocity byte) survives set_step.
    {
        PatternBytes r = empty;
        CHECK ((r[stepAt (2, 16)] & 0x80) == 0x80); // step 16 % 8 == 0
        StepData d2 = d;
        setStep (r, 2, 16, d2);
        CHECK ((r[stepAt (2, 16)] & 0x80) == 0x80);
        CHECK ((r[stepAt (2, 16)] & 0x7f) == 90);
        CHECK (getStep (r, 2, 16) == d2);
        setStep (r, 2, 17, d2); // step 17 % 8 != 0: no sub step bit
        CHECK ((r[stepAt (2, 17)] & 0x80) == 0);
        CHECK (getStep (r, 2, 17) == d2);
    }

    // Empty step: no automation, no shift.
    {
        const StepData es = getStep (empty, 0, 0);
        CHECK (es.dest == (std::array<int, 2>{ -1, -1 }));
        CHECK (es.shift == 0);
        CHECK (es.value == (std::array<uint8_t, 2>{ 0, 0 }));
    }

    // Raw byte decoding: dest numbering, masked velocity/note, clamped timing nibbles.
    {
        PatternBytes r = empty;
        r[stepAt (0, 5) + 3] = 0;
        r[stepAt (0, 5) + 5] = 1;
        StepData s = getStep (r, 0, 5);
        CHECK (s.dest[0] == -1);
        CHECK (s.dest[1] == 0);
        r[stepAt (0, 5) + 3] = 128;
        r[stepAt (0, 5) + 5] = 129;
        s = getStep (r, 0, 5);
        CHECK (s.dest[0] == 128); // raw 128 = first CC2 target (param 128)
        CHECK (s.dest[1] == 129);
        r[stepAt (0, 5) + 3] = 0xff;
        CHECK (getStep (r, 0, 5).dest[0] == -1);

        r[stepAt (0, 6)] = 0xff;
        r[stepAt (0, 6) + 2] = (uint8_t) (0x80 | 60);
        r[timingAt (0, 6)] = 0xff; // flam nibble 15, shift nibble 15 -> 8
        s = getStep (r, 0, 6);
        CHECK (s.velocity == 127);
        CHECK (s.note == 60);
        CHECK (s.flam == 5);
        CHECK (s.shift == 7);

        // dest_to_seq: 0 and -1 -> 0xff, < 128 -> +1, >= 128 stays (max 254).
        const StepData w{ 127, 60, 100, 0, 0, { 0, 127 }, { 0, 0 } };
        setStep (r, 0, 7, w);
        CHECK (r[stepAt (0, 7) + 3] == 0xff);
        CHECK (r[stepAt (0, 7) + 5] == 128);
        CHECK (getStep (r, 0, 7).dest == (std::array<int, 2>{ -1, 128 }));

        const StepData w2{ 127, 60, 100, 0, 0, { 1, 129 }, { 0, 0 } };
        setStep (r, 0, 8, w2);
        CHECK (r[stepAt (0, 8) + 3] == 2);
        CHECK (r[stepAt (0, 8) + 5] == 129);
        CHECK (getStep (r, 0, 8).dest == (std::array<int, 2>{ 1, 129 }));

        const StepData w3{ 127, 60, 100, 0, 0, { -1, 254 }, { 0, 0 } };
        setStep (r, 0, 9, w3);
        CHECK (r[stepAt (0, 9) + 3] == 0xff);
        CHECK (r[stepAt (0, 9) + 5] == 254);
        CHECK (getStep (r, 0, 9).dest == (std::array<int, 2>{ -1, 254 }));
    }

    // Clamps on write: prob 100, velocity/note/value 127, flam 5, shift -7..7.
    {
        PatternBytes r = empty;
        StepData c = d;
        c.velocity = 200;
        c.prob = 150;
        c.note = 200;
        c.flam = 9;
        c.shift = 20;
        c.dest = { 8, 200 };
        c.value = { 200, 250 };
        setStep (r, 0, 1, c);
        const StepData got = getStep (r, 0, 1);
        CHECK (got.velocity == 127);
        CHECK (got.prob == 100);
        CHECK (got.note == 127);
        CHECK (got.flam == 5);
        CHECK (got.shift == 7);
        CHECK (got.value == (std::array<uint8_t, 2>{ 127, 127 }));
        CHECK (got.dest == (std::array<int, 2>{ 8, 200 }));
        CHECK ((r[stepAt (0, 1)] & 0x7f) == 127);
        CHECK (r[stepAt (0, 1) + 1] == 100);
        CHECK (r[stepAt (0, 1) + 2] == 127);
        CHECK (r[stepAt (0, 1) + 4] == 127 && r[stepAt (0, 1) + 6] == 127);
        CHECK (r[timingAt (0, 1)] == (uint8_t) (5 | (14 << 4)));

        StepData low = d;
        low.shift = -20;
        low.flam = 0;
        low.velocity = 0;
        low.prob = 0;
        low.note = 0;
        low.value = { 0, 0 };
        setStep (r, 0, 2, low);
        const StepData gotLow = getStep (r, 0, 2);
        CHECK (gotLow.shift == -7);
        CHECK (gotLow.flam == 0);
        CHECK (gotLow.velocity == 0 && gotLow.prob == 0 && gotLow.note == 0);
        CHECK (r[timingAt (0, 2)] == 0x00);

        StepData fl = d;
        fl.flam = 5;
        setStep (r, 0, 3, fl);
        CHECK (getStep (r, 0, 3).flam == 5);
        CHECK ((r[timingAt (0, 3)] & 0x0f) == 5);
        fl.flam = 6;
        setStep (r, 0, 4, fl);
        CHECK (getStep (r, 0, 4).flam == 5);

        StepData sh = d;
        sh.shift = -7;
        setStep (r, 0, 5, sh);
        CHECK (getStep (r, 0, 5).shift == -7);
        CHECK ((r[timingAt (0, 5)] >> 4) == 0);
        sh.shift = 7;
        setStep (r, 0, 6, sh);
        CHECK (getStep (r, 0, 6).shift == 7);
        CHECK ((r[timingAt (0, 6)] >> 4) == 14);
    }
}

void testTrackLength()
{
    const PatternBytes empty = emptyPattern();
    PatternBytes p = empty;
    CHECK (trackLength (p, 0) == 16);

    setTrackLength (p, 0, 13);
    CHECK (trackLength (p, 0) == 13);
    CHECK (p[kLengthOffset + 0] == 13);

    setTrackLength (p, 0, 0);
    CHECK (trackLength (p, 0) == 1); // clamp 1..64
    CHECK (p[kLengthOffset + 0] == 1);

    setTrackLength (p, 0, 1);
    CHECK (trackLength (p, 0) == 1);

    setTrackLength (p, 0, 64);
    CHECK (trackLength (p, 0) == 64);

    setTrackLength (p, 0, 200);
    CHECK (trackLength (p, 0) == 64);
    CHECK (p[kLengthOffset + 0] == 64);

    setTrackLength (p, 0, 33);
    CHECK (trackLength (p, 0) == 33);
    CHECK (p[kLengthOffset + 0] == 33);

    // Stored 0 means 16, raw values above 64 clamp on read.
    PatternBytes r = empty;
    r[kLengthOffset + 1] = 0;
    CHECK (trackLength (r, 1) == 16);
    r[kLengthOffset + 1] = 100;
    CHECK (trackLength (r, 1) == 64);
    r[kLengthOffset + 1] = 64;
    CHECK (trackLength (r, 1) == 64);
    r[kLengthOffset + 1] = 1;
    CHECK (trackLength (r, 1) == 1);

    CHECK (trackLength (p, 1) == 16); // other tracks untouched
    PatternBytes ref = empty;
    ref[kLengthOffset + 0] = 33;
    CHECK (p == ref);
}

void testClearTrack()
{
    const PatternBytes empty = emptyPattern();
    const StepData d{ 90, 64, 50, 3, -4, { 8, 200 }, { 100, 3 } };

    PatternBytes q = empty;
    setTrackLength (q, 2, 13);
    setStep (q, 4, 17, d);
    setTrackLength (q, 4, 9);
    toggleStep (q, 4, 3);
    CHECK (stepOn (q, 4, 3));
    toggleStep (q, 6, 40); // other track that has to survive
    setStep (q, 6, 40, d);

    clearTrack (q, 4);
    CHECK (!stepOn (q, 4, 3));
    CHECK (getStep (q, 4, 17) == getStep (empty, 4, 17));
    CHECK (trackLength (q, 2) == 13); // other tracks untouched
    CHECK (trackLength (q, 4) == 16);
    CHECK (q[kLengthOffset + 4] == 16);
    CHECK (stepOn (q, 6, 40));
    CHECK (getStep (q, 6, 40) == d);

    PatternBytes ref = empty;
    ref[kLengthOffset + 2] = 13;
    toggleStep (ref, 6, 40);
    setStep (ref, 6, 40, d);
    CHECK (q == ref);
}

void testClearPattern()
{
    const PatternBytes empty = emptyPattern();
    const StepData d{ 90, 64, 50, 3, -4, { 8, 200 }, { 100, 3 } };

    // clear_pattern on a freshly modified pattern equals empty_pattern.
    PatternBytes q = empty;
    setTrackLength (q, 2, 13);
    setStep (q, 4, 17, d);
    toggleStep (q, 4, 3);
    toggleStep (q, 6, 63);
    setTrackLength (q, 6, 40);
    clearPattern (q);
    CHECK (q == empty);
    CHECK (isEmpty (q));

    // Shuffle and kit stay.
    PatternBytes s = empty;
    setShuffle (s, 77);
    setKitNumber (s, 12);
    toggleStep (s, 1, 5);
    setStep (s, 1, 5, d);
    setTrackLength (s, 1, 5);
    setTrackLength (s, 3, 64);
    clearPattern (s);
    PatternBytes ref = empty;
    ref[kShuffleOffset] = 77;
    ref[kKitOffset] = 12;
    CHECK (s == ref);
    CHECK (shuffleOf (s) == 77);
    CHECK (kitNumber (s) == 12);
    CHECK (isEmpty (s));
}

void testCopyTrack()
{
    const PatternBytes empty = emptyPattern();
    const StepData d{ 90, 64, 50, 3, -4, { 8, 200 }, { 100, 3 } };

    PatternBytes q = empty;
    setStep (q, 1, 9, d);
    toggleStep (q, 1, 9);
    setTrackLength (q, 1, 12);

    // Dirty the destination so the overwrite is visible.
    toggleStep (q, 6, 2);
    setStep (q, 6, 2, StepData{ 10, 20, 30, 1, 1, { 4, 5 }, { 6, 7 } });
    setTrackLength (q, 6, 33);

    copyTrack (q, 1, 6);
    CHECK (stepOn (q, 6, 9));
    CHECK (getStep (q, 6, 9) == d);
    CHECK (trackLength (q, 6) == 12);
    CHECK (stepOn (q, 1, 9)); // the source stays
    CHECK (getStep (q, 1, 9) == d);
    CHECK (!stepOn (q, 6, 2));
    CHECK (getStep (q, 6, 2) == StepData{});

    bool sameSteps = true;
    for (int i = 0; i < kTrackBytes; ++i)
        sameSteps = sameSteps && q[14 + 6 * kTrackBytes + i] == q[14 + 1 * kTrackBytes + i];
    CHECK (sameSteps);
    bool sameMain = true;
    for (int i = 0; i < 8; ++i)
        sameMain = sameMain && q[kMainStepsOffset + 6 * 8 + i] == q[kMainStepsOffset + 1 * 8 + i];
    CHECK (sameMain);

    // Only tracks 1 and 6 differ from the empty pattern.
    PatternBytes ref = empty;
    setStep (ref, 1, 9, d);
    toggleStep (ref, 1, 9);
    ref[kLengthOffset + 1] = 12;
    setStep (ref, 6, 9, d);
    toggleStep (ref, 6, 9);
    ref[kLengthOffset + 6] = 12;
    CHECK (q == ref);

    // Copy onto itself is a no-op.
    const PatternBytes before = q;
    copyTrack (q, 1, 1);
    CHECK (q == before);
}

void testDoubleHalve()
{
    const PatternBytes empty = emptyPattern();
    const StepData d{ 90, 64, 50, 3, -4, { 8, 200 }, { 100, 3 } };

    PatternBytes r = empty;
    setTrackLength (r, 6, 40);
    setTrackLength (r, 2, 3);
    toggleStep (r, 2, 1);
    setStep (r, 2, 1, d);
    toggleStep (r, 0, 20); // past the end of a 16 step track: overwritten by step 4

    CHECK (doublePattern (r) == 6); // the 40 step track has no room
    const std::array<uint8_t, kNumTracks> afterDouble{
        trackLength (r, 0), trackLength (r, 1), trackLength (r, 2), trackLength (r, 3),
        trackLength (r, 4), trackLength (r, 5), trackLength (r, 6)
    };
    CHECK (afterDouble == (std::array<uint8_t, kNumTracks>{ 32, 32, 6, 32, 32, 32, 40 }));
    CHECK (trackLength (r, 0) == 32 && trackLength (r, 2) == 6 && trackLength (r, 6) == 40);
    CHECK (stepOn (r, 2, 1));
    CHECK (stepOn (r, 2, 4));
    CHECK (!stepOn (r, 2, 3));
    CHECK (!stepOn (r, 2, 5));
    CHECK (getStep (r, 2, 4) == d);
    CHECK (getStep (r, 2, 1) == d);
    CHECK (r[timingAt (2, 4)] == r[timingAt (2, 1)]);
    CHECK (r[timingAt (2, 4)] == 0x33);
    CHECK (!stepOn (r, 0, 20));

    // The 40 step track stayed as it was.
    bool track6Same = true;
    for (int i = 0; i < kTrackBytes; ++i)
        track6Same = track6Same && r[14 + 6 * kTrackBytes + i] == empty[14 + 6 * kTrackBytes + i];
    for (int s = 0; s < kSteps; ++s)
        track6Same = track6Same && stepOn (r, 6, s) == stepOn (empty, 6, s);
    CHECK (track6Same);

    CHECK (halvePattern (r) == 7);
    const std::array<uint8_t, kNumTracks> afterHalve{
        trackLength (r, 0), trackLength (r, 1), trackLength (r, 2), trackLength (r, 3),
        trackLength (r, 4), trackLength (r, 5), trackLength (r, 6)
    };
    CHECK (afterHalve == (std::array<uint8_t, kNumTracks>{ 16, 16, 3, 16, 16, 16, 20 }));
    CHECK (trackLength (r, 0) == 16 && trackLength (r, 2) == 3 && trackLength (r, 6) == 20);
    CHECK (stepOn (r, 2, 4)); // steps past the end are kept
    CHECK (stepOn (r, 2, 1));
    CHECK (getStep (r, 2, 4) == d);

    // Boundary: 32 steps double to 64, 33 steps have no room.
    PatternBytes r2 = empty;
    setTrackLength (r2, 0, 32);
    toggleStep (r2, 0, 31);
    setTrackLength (r2, 1, 33);
    CHECK (doublePattern (r2) == 6);
    CHECK (trackLength (r2, 0) == 64);
    CHECK (trackLength (r2, 1) == 33);
    CHECK (trackLength (r2, 2) == 32);
    CHECK (stepOn (r2, 0, 31));
    CHECK (stepOn (r2, 0, 63));
    CHECK (!stepOn (r2, 0, 30));
    CHECK (!stepOn (r2, 0, 62));

    CHECK (halvePattern (r2) == 7);
    CHECK (trackLength (r2, 0) == 32);
    CHECK (trackLength (r2, 1) == 16);
    CHECK (trackLength (r2, 2) == 16);

    // Halving stops at length 1.
    PatternBytes r3 = empty;
    setTrackLength (r3, 0, 1);
    setTrackLength (r3, 1, 2);
    CHECK (halvePattern (r3) == 6);
    CHECK (trackLength (r3, 0) == 1);
    CHECK (trackLength (r3, 1) == 1);
    CHECK (trackLength (r3, 2) == 8);
}

void testKit()
{
    PatternBytes p = emptyPattern();
    CHECK (kitNumber (p) == 0);

    setKitNumber (p, 12);
    CHECK (kitNumber (p) == 12);
    PatternBytes ref = emptyPattern();
    ref[kKitOffset] = 12;
    CHECK (p == ref);

    setKitNumber (p, 63);
    CHECK (kitNumber (p) == 63);
    setKitNumber (p, 200);
    CHECK (kitNumber (p) == 63);
    CHECK (p[kKitOffset] == 63);
    setKitNumber (p, 64);
    CHECK (kitNumber (p) == 63);
    setKitNumber (p, 0);
    CHECK (kitNumber (p) == 0);
    CHECK (p[kKitOffset] == 0);

    setKitNumber (p, -5);
    CHECK (kitNumber (p) == 0);
    CHECK (p[kKitOffset] == 0);
}

void testNoteLockAndTranspose()
{
    const uint8_t kDefault = 60;

    // lock_notes: every step at the kit's own pitch, everything else unchanged.
    PatternBytes p = emptyPattern();
    auto setNote = [] (PatternBytes& pat, int track, int step, uint8_t note)
    {
        StepData d = getStep (pat, track, step);
        d.note = note;
        setStep (pat, track, step, d);
    };
    setNote (p, 0, 0, 63);
    setNote (p, 5, 7, 92);
    setNote (p, 6, 63, 0);
    const PatternBytes before = p;
    lockNotes (p);

    for (int t = 0; t < kNumTracks; ++t)
        for (int s = 0; s < kSteps; ++s)
            CHECK (getStep (p, t, s).note == kDefault);

    PatternBytes expected = before;
    for (int t = 0; t < kNumTracks; ++t)
        for (int s = 0; s < kSteps; ++s)
            expected[stepAt (t, s) + 2] = kDefault;
    CHECK (p == expected); // only note bytes changed, raw value 60

    // transpose_notes: 0 is a no-op.
    PatternBytes q = emptyPattern();
    const PatternBytes qBefore = q;
    transposeNotes (q, 0);
    CHECK (q == qBefore);

    // Move every step's note, only note bytes changed.
    PatternBytes q5 = emptyPattern();
    transposeNotes (q5, 5);
    CHECK (allNotesAre (q5, 65));
    PatternBytes exp5 = qBefore;
    for (int t = 0; t < kNumTracks; ++t)
        for (int s = 0; s < kSteps; ++s)
            exp5[stepAt (t, s) + 2] = 65;
    CHECK (q5 == exp5);

    transposeNotes (q5, -10);
    CHECK (allNotesAre (q5, 55));
    transposeNotes (q5, 100);
    CHECK (allNotesAre (q5, 127)); // clamp 0..127
    transposeNotes (q5, -127);
    CHECK (allNotesAre (q5, 0));
    transposeNotes (q5, -1);
    CHECK (allNotesAre (q5, 0));
    bool rawZero = true;
    for (int t = 0; t < kNumTracks; ++t)
        for (int s = 0; s < kSteps; ++s)
            rawZero = rawZero && q5[stepAt (t, s) + 2] == 0;
    CHECK (rawZero);

    PatternBytes hi = emptyPattern();
    transposeNotes (hi, 200);
    CHECK (allNotesAre (hi, 127));

    PatternBytes q120 = emptyPattern();
    setNote (q120, 3, 33, 120);
    transposeNotes (q120, 20);
    CHECK (getStep (q120, 3, 33).note == 127);
    CHECK (getStep (q120, 0, 0).note == 80); // 60 + 20

    PatternBytes q3 = emptyPattern();
    setNote (q3, 4, 17, 3);
    transposeNotes (q3, -10);
    CHECK (getStep (q3, 4, 17).note == 0);
    CHECK (getStep (q3, 0, 0).note == 50);
}

void testPatternModel()
{
    PatternModel m;
    const PatternBytes empty = emptyPattern();

    // All patterns start empty, published state and flags default cleared.
    bool allEmpty = true;
    for (int nr = 0; nr < kNumPatterns; ++nr)
        allEmpty = allEmpty && m.pattern (nr) == empty && isEmpty (m.pattern (nr));
    CHECK (allEmpty);
    CHECK (m.activePattern() == 0);
    CHECK (m.pendingPattern() == 0);
    CHECK (!m.isRunning());
    bool stepsZero = true;
    for (int t = 0; t < kNumTracks; ++t)
        stepsZero = stepsZero && m.stepIndex (t) == 0;
    CHECK (stepsZero);
    CHECK (m.mutes.load() == 0);
    CHECK (m.record.load() == false);
    CHECK (m.takeDirty() == 0);
    CHECK (m.takeRequest() == PatternModel::kNoSelect);
    CHECK (PatternModel::kNoSelect == 0xff);
    CHECK (m.firedTriggers() == 0);

    // markDirty / takeDirty bit mask (several patterns, above bit 32).
    m.markDirty (0);
    m.markDirty (31);
    m.markDirty (32);
    m.markDirty (63);
    const uint64_t expected = (1ull << 0) | (1ull << 31) | (1ull << 32) | (1ull << 63);
    CHECK (m.takeDirty() == expected);
    CHECK (m.takeDirty() == 0); // takeDirty clears the bits
    m.markDirty (5);
    m.markDirty (5);
    CHECK (m.takeDirty() == (1ull << 5));
    CHECK (m.takeDirty() == 0);
    m.markDirty (-1);
    m.markDirty (64);
    m.markDirty (1000);
    CHECK (m.takeDirty() == 0); // out of range ignored
    for (int nr = 0; nr < kNumPatterns; ++nr)
        m.markDirty (nr);
    CHECK (m.takeDirty() == ~(uint64_t) 0);
    CHECK (m.takeDirty() == 0);

    // markAllDirty sets every bit.
    m.markDirty (7);
    m.markAllDirty();
    CHECK (m.takeDirty() == ~(uint64_t) 0);
    CHECK (m.takeDirty() == 0);

    // requestPattern / takeRequest: one shot, afterwards kNoSelect.
    CHECK (m.takeRequest() == PatternModel::kNoSelect);
    m.requestPattern (42);
    CHECK (m.takeRequest() == 42);
    CHECK (m.takeRequest() == PatternModel::kNoSelect);
    m.requestPattern (0);
    CHECK (m.takeRequest() == 0);
    CHECK (m.takeRequest() == PatternModel::kNoSelect);
    m.requestPattern (5);
    m.requestPattern (17);
    CHECK (m.takeRequest() == 17);
    CHECK (m.takeRequest() == PatternModel::kNoSelect);
    m.requestPattern (63);
    CHECK (m.takeRequest() == 63);
    CHECK (m.takeRequest() == PatternModel::kNoSelect);

    // publish / getters.
    m.publish (3, 5, true, { 0, 1, 2, 3, 4, 5, 6 });
    CHECK (m.activePattern() == 3);
    CHECK (m.pendingPattern() == 5);
    CHECK (m.isRunning());
    for (int t = 0; t < kNumTracks; ++t)
        CHECK (m.stepIndex (t) == t);
    m.publish (10, 12, false, { 9, 8, 7, 6, 5, 4, 3 });
    CHECK (m.activePattern() == 10);
    CHECK (m.pendingPattern() == 12);
    CHECK (!m.isRunning());
    for (int t = 0; t < kNumTracks; ++t)
        CHECK (m.stepIndex (t) == 9 - t);

    // mutes / record atomics.
    m.mutes.store (0x55);
    CHECK (m.mutes.load() == 0x55);
    m.mutes = 0;
    CHECK (m.mutes.load() == 0);
    m.record = true;
    CHECK (m.record.load() == true);
    m.record = false;
    CHECK (m.record.load() == false);

    // Editor-side pattern access under the mutex.
    {
        std::lock_guard<std::mutex> lock (m.getMutex());
        PatternBytes& p = m.pattern (7);
        CHECK (p == empty);
        toggleStep (p, 6, 12);
        setStep (p, 6, 12, StepData{ 90, 64, 50, 3, -4, { 8, 200 }, { 100, 3 } });
        CHECK (stepOn (p, 6, 12));
    }
    CHECK (!isEmpty (m.pattern (7)));
    CHECK (getStep (m.pattern (7), 6, 12) == (StepData{ 90, 64, 50, 3, -4, { 8, 200 }, { 100, 3 } }));
    bool othersUntouched = true;
    for (int nr = 0; nr < kNumPatterns; ++nr)
        if (nr != 7)
            othersUntouched = othersUntouched && m.pattern (nr) == empty;
    CHECK (othersUntouched);
}

void testUndoRedo()
{
    PatternModel m;
    CHECK (!m.canUndo());
    CHECK (!m.canRedo());
    CHECK (!m.undo());
    CHECK (!m.redo());

    // One edit step per snapshot; undo restores, redo re-applies.
    m.beginEdit (1);
    toggleStep (m.pattern (1), 2, 5);
    m.markDirty (1);
    CHECK (m.canUndo() && !m.canRedo());
    CHECK (m.takeDirty() == (1ull << 1));
    CHECK (m.undo());
    CHECK (!stepOn (m.pattern (1), 2, 5));
    CHECK ((m.takeDirty() & (1ull << 1)) != 0);
    CHECK (m.canRedo());
    CHECK (m.redo());
    CHECK (stepOn (m.pattern (1), 2, 5));
    CHECK ((m.takeDirty() & (1ull << 1)) != 0);

    // A new edit clears the redo stack; undo brings the redo entry back.
    CHECK (stepOn (m.pattern (1), 2, 5));
    m.beginEdit (1);
    toggleStep (m.pattern (1), 2, 5);
    CHECK (!m.canRedo());
    CHECK (m.undo());
    CHECK (stepOn (m.pattern (1), 2, 5));
    CHECK (m.canRedo());
    CHECK (m.redo());
    CHECK (!stepOn (m.pattern (1), 2, 5));
    CHECK (m.undo());
    CHECK (stepOn (m.pattern (1), 2, 5));

    // Whole-set snapshot (pattern set load): all 64 slots and the kit map.
    m.setPatternKitPreset (3, 17);
    m.beginEditAll();
    for (int nr = 0; nr < kNumPatterns; ++nr)
        toggleStep (m.pattern (nr), 0, 0);
    m.setPatternKitPreset (3, 42);
    m.markAllDirty();
    m.takeDirty();
    CHECK (m.undo());
    CHECK (m.takeDirty() == ~(uint64_t) 0);
    CHECK (m.patternKitPreset (3) == 17);
    bool allCleared = true;
    for (int nr = 0; nr < kNumPatterns; ++nr)
        allCleared = allCleared && !stepOn (m.pattern (nr), 0, 0);
    CHECK (allCleared);
    CHECK (m.redo());
    CHECK (m.takeDirty() == ~(uint64_t) 0);
    CHECK (m.patternKitPreset (3) == 42);
    bool allSet = true;
    for (int nr = 0; nr < kNumPatterns; ++nr)
        allSet = allSet && stepOn (m.pattern (nr), 0, 0);
    CHECK (allSet);

    m.clearHistory();
    CHECK (!m.canUndo() && !m.canRedo());

    // Out-of-range pattern numbers are ignored.
    m.beginEdit (-1);
    m.beginEdit (64);
    CHECK (!m.canUndo());
    m.setPatternKitPreset (-1, 5);
    m.setPatternKitPreset (64, 5);
    CHECK (m.patternKitPreset (3) == 42);
}
} // namespace

int main()
{
    testEmptyPattern();
    testToggleSteps();
    testEuclid();
    testApplyEuclid();
    testShuffle();
    testStepData();
    testTrackLength();
    testClearTrack();
    testClearPattern();
    testCopyTrack();
    testDoubleHalve();
    testKit();
    testNoteLockAndTranspose();
    testPatternModel();
    testUndoRedo();

    std::printf ("PatternModelTest: %d passed, %d failed\n", gPassed, gFailed);
    return gFailed == 0 ? 0 : 1;
}

#pragma once

// Clocks the firmware sequencer from the host's musical position: one tick per
// 1/96 beat, a step every 24 ticks. Every second step is delayed by the pattern's
// shuffle (up to 16 ticks), as the firmware's own clock does.
// Port of LXR-02/src/engine.rs (SeqClock).

#include <cmath>
#include <cstdint>

#include "LxrEngine.h"

class SeqClock
{
public:
    static constexpr double kTicksPerBeat = 96.0;

    bool isRunning() const { return running; }

    // Starts at `beat`, silently skipping the steps before it so patterns line up with the host.
    void start (LxrEngine& engine, double beat);
    void stop (LxrEngine& engine);

    // Called at the start of a block the host is playing; restarts after a jump or loop.
    void beginBlock (LxrEngine& engine, double beat);
    void endBlock (double nextBlockBeat) { expectedBeat = nextBlockBeat; }

    // Plays every tick due at or before `beat`; `onBeat` runs right before the first tick of each
    // host beat with the beat's number.
    template <typename OnBeat>
    void advanceTo (LxrEngine& engine, double beat, OnBeat&& onBeat)
    {
        while (running && tickTime (engine, nextTick) <= beat)
        {
            if (nextTick % (int64_t) kTicksPerBeat == 0)
                onBeat (engine, nextTick / (int64_t) kTicksPerBeat);
            engine.seqTick();
            ++nextTick;
        }
    }

private:
    static double tickTime (const LxrEngine& engine, int64_t tick);

    bool running = false;
    // next tick to play, counted from the host's beat 0
    int64_t nextTick = 0;
    // where the next block should start if the host keeps playing
    double expectedBeat = 0.0;
};

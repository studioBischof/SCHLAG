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
        // Micro-optimised tick loop: nextTick is always >= 0, so the floor
        // division reduces to integer division and the tick time is computed
        // inline with the exact same arithmetic as before.
        while (running)
        {
            const int64_t step = nextTick / 24;
            const double grid = (double) nextTick / kTicksPerBeat;
            double when = grid;
            if ((step & 1) != 0)
            {
                const double delay = (double) engine.seqShuffle() * 16.0;
                const double delayed = (double) (step * 24) / kTicksPerBeat
                                       + delay / kTicksPerBeat;
                if (delayed > when)
                    when = delayed;
            }
            if (when > beat)
                break;
            if (step % 4 == 0 && (nextTick % 24) == 0)
                onBeat (engine, step / 4);
            engine.seqTick();
            ++nextTick;
        }
    }

private:
    bool running = false;
    // next tick to play, counted from the host's beat 0
    int64_t nextTick = 0;
    // where the next block should start if the host keeps playing
    double expectedBeat = 0.0;
};

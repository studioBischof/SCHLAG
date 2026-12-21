#include "SeqClock.h"

#include "LxrEngine.h"

#include <algorithm>

namespace
{
int64_t floorDiv (int64_t a, int64_t b)
{
    const int64_t q = a / b;
    return ((a % b != 0) && ((a < 0) != (b < 0))) ? q - 1 : q;
}
} // namespace

void SeqClock::start (LxrEngine& engine, double beat)
{
    engine.seqStart();
    const double raw = beat * kTicksPerBeat - 1e-6;
    const double ceiled = std::ceil (raw);
    const int64_t t0 = (int64_t) std::max (0.0, ceiled);
    const int64_t stepsDone = (t0 + 23) / 24;
    engine.seqSkipSteps ((uint32_t) stepsDone, (uint8_t) ((t0 % 24 + 24) % 24));
    nextTick = t0;
    running = true;
}

void SeqClock::stop (LxrEngine& engine)
{
    if (running)
    {
        engine.seqStop();
        running = false;
    }
}

void SeqClock::beginBlock (LxrEngine& engine, double beat)
{
    if (! running || std::abs (beat - expectedBeat) > 0.5 / kTicksPerBeat)
    {
        stop (engine);
        start (engine, beat);
    }
}

double SeqClock::tickTime (const LxrEngine& engine, int64_t tick)
{
    const double grid = (double) tick / kTicksPerBeat;
    const int64_t step = floorDiv (tick, 24);
    if (step % 2 == 1)
    {
        const double delay = (double) engine.seqShuffle() * 16.0;
        return std::max (grid, (double) (step * 24) / kTicksPerBeat + delay / kTicksPerBeat);
    }
    return grid;
}

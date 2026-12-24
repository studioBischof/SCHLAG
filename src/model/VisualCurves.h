#pragma once

// Reine Mathematik für UI-Darstellungen:
//  - AEG-Hüllkurve (SlopeEg2) wie in der Firmware
//  - Betrag des Filter-Frequenzgangs (ResonantFilter) wie in der Firmware
//
// Header-only, nur Standard-C++, keine JUCE-/Firmware-Abhängigkeiten.

#include <algorithm>
#include <cmath>
#include <complex>
#include <vector>

namespace schlag::visualcurves
{

namespace detail
{
constexpr double kPi = 3.141592653589793238462643383279502884;
constexpr double kSampleRate = 44140.0;
constexpr double kBlockSize = 64.0;
constexpr double kUpdateRate = kSampleRate / kBlockSize; // 689.6875 Updates/s

// SlopeEg2.c: TIME_AMOUNT_ATTACK / TIME_AMOUNT_DECAY
constexpr double kTimeAmountAttack = 0.99;
constexpr double kTimeAmountDecay = 0.999;
constexpr double kTimeKAttack = 2.0 * kTimeAmountAttack / (1.0 - kTimeAmountAttack);
constexpr double kTimeKDecay = 2.0 * kTimeAmountDecay / (1.0 - kTimeAmountDecay);

constexpr double kAegMaxDuration = 6.0;
constexpr double kAegMinDuration = 0.02;

inline double clampd (double v, double lo, double hi)
{
    return std::max (lo, std::min (hi, v));
}

inline int clampParam (int v)
{
    return std::max (0, std::min (127, v));
}

// slopeEg2_calcTime() mit USE_BIG_SAMPLE_BUFFER=1 (Faktor 2, Clamp auf 1.0).
inline double aegCalcTime (int data2, double amount)
{
    const double val = static_cast<double> (clampParam (data2)) / 127.0;
    double ret = (1.0 - ((1.0 + amount) * val / (1.0 + amount * std::fabs (val)))) * 2.0;
    ret = std::min (ret, 1.0);
    ret = std::max (ret, 0.0);
    return ret;
}

// slopeEg2_calcSlopeValue()
inline double aegSlopeValue (double val, double slope)
{
    return (1.0 + slope) * val / (1.0 + slope * std::fabs (val));
}

// valueShaperF2F()
inline double valueShaperF2F (double val, double shape)
{
    const double k = 2.0 * shape / (1.0001 - shape);
    return ((1.0 + k) * val / (1.0 + k * std::fabs (val)));
}
} // namespace detail

struct AegCurve
{
    std::vector<float> values; // genau `points` Werte, Zeit linear über [0, durationSeconds]
    double durationSeconds = 0.0;
};

// `logMinSeconds > 0` samples the values on a logarithmic time axis from
// logMinSeconds to maxDurationSeconds (used for the compact AEG display so
// exponential Attack/Decay knob moves stay visible across 1 ms .. 30 s);
// otherwise values are linear over the actual envelope duration.
inline AegCurve aegCurve (int attack, int decay, int slope, int repeat, int points = 128,
                          double maxDurationSeconds = 6.0, double logMinSeconds = 0.0)
{
    AegCurve curve;
    if (points <= 0)
        return curve;

    const double maxDuration = std::max (0.02, maxDurationSeconds);
    const bool logTime = logMinSeconds > 0.0 && maxDuration > logMinSeconds;

    const double attackInc = detail::aegCalcTime (attack, detail::kTimeKAttack);
    const double decayInc = detail::aegCalcTime (decay, detail::kTimeKDecay);

    const int slopeParam = detail::clampParam (slope);
    const double amount = ((static_cast<double> (slopeParam) / 127.0) - 0.5) * 1.999;
    const double slopeValue = 2.0 * amount / (1.0 - amount);
    const double invAmount = -amount;
    const double invSlope = 2.0 * invAmount / (1.0 - invAmount);

    const int repeatParam = detail::clampParam (repeat);

    struct Sample
    {
        double t = 0.0;
        double value = 0.0;
    };

    std::vector<Sample> sim;
    const int maxSteps = static_cast<int> (std::floor (maxDuration * detail::kUpdateRate));
    sim.reserve (static_cast<std::size_t> (maxSteps + 2));

    enum class State
    {
        Attack,
        Decay,
        Repeat
    };

    State state = State::Attack;
    double value = 0.0;
    int repeatCnt = repeatParam;

    // slopeEg2_trigger(): frisch getriggert
    if (repeatParam > 0)
    {
        state = State::Repeat;
        value = 1.0;
    }
    else
    {
        state = State::Attack;
        value = 0.0;
    }

    const auto outputFor = [&] (double v, double shape) -> double
    {
        // Die Firmware kann bei Unterschreitung von 0 minimal negativ werden.
        // Für die Anzeige als Amp-EG auf [0, 1] begrenzen.
        return detail::clampd (detail::aegSlopeValue (v, shape), 0.0, 1.0);
    };

    const double initialOut = (state == State::Repeat) ? outputFor (value, slopeValue)
                                                       : outputFor (value, invSlope);
    sim.push_back (Sample { 0.0, initialOut });

    const double dt = 1.0 / detail::kUpdateRate;
    bool finished = false;
    double elapsed = 0.0;

    for (int step = 1; step <= maxSteps; ++step)
    {
        elapsed = static_cast<double> (step) * dt;
        double out = 0.0;

        switch (state)
        {
            case State::Attack:
                value += attackInc;
                if (value >= 1.0)
                {
                    value = 1.0;
                    state = State::Decay;
                }
                out = outputFor (value, invSlope);
                break;

            case State::Decay:
                if (value > 0.0)
                {
                    value -= decayInc;
                    if (value <= 0.0)
                    {
                        // Entspricht dem abschließenden 0-Durchlauf in slopeEg2_calc().
                        out = 0.0;
                        finished = true;
                    }
                    else
                    {
                        out = outputFor (value, slopeValue);
                    }
                }
                else
                {
                    value = 0.0;
                    out = 0.0;
                    finished = true;
                }
                break;

            case State::Repeat:
                if (value > 0.0)
                {
                    value -= attackInc;
                }
                else
                {
                    --repeatCnt;
                    if (repeatCnt > 0)
                    {
                        value = 1.0; // weiter im Repeat-Zyklus
                    }
                    else
                    {
                        state = State::Decay;
                        value = 1.0;
                    }
                }
                out = outputFor (value, slopeValue);
                break;
        }

        sim.push_back (Sample { elapsed, out });
        if (finished)
            break;
    }

    // attack==0 (EG_A erreicht nie 1) oder decay==0 (EG_D erreicht nie 0)
    // landen hier nach maxDuration. Sehr kurze Hüllkurven bekommen eine
    // minimale Anzeigedauer, damit die Kurve nicht auf 0 s zusammenfällt.
    const double simulatedEnd = finished ? elapsed : maxDuration;
    curve.durationSeconds = logTime
                                ? maxDuration
                                : std::min (maxDuration,
                                            std::max (simulatedEnd, detail::kAegMinDuration));

    curve.values.resize (static_cast<std::size_t> (points));

    if (logTime)
    {
        // Start at the real trigger point (0), then sample the envelope on a
        // log time axis. Values use the block-hold the engine actually renders
        // (the first amp update happens before the first block), so Attack 0
        // jumps to full scale within the first tick instead of starting mid-way.
        curve.values[0] = static_cast<float> (detail::clampd (initialOut, 0.0, 1.0));
        const double dt = 1.0 / detail::kUpdateRate;
        for (int i = 1; i < points; ++i)
        {
            const double u = points > 2
                                 ? static_cast<double> (i - 1) / static_cast<double> (points - 2)
                                 : 0.0;
            const double t = std::exp (std::log (logMinSeconds)
                                       + (std::log (maxDuration) - std::log (logMinSeconds)) * u);
            std::size_t index = static_cast<std::size_t> (std::floor (t / dt)) + 1;
            if (! sim.empty() && index >= sim.size())
                index = sim.size() - 1;
            const double v = sim.empty() ? 0.0 : sim[index].value;
            curve.values[static_cast<std::size_t> (i)] =
                static_cast<float> (detail::clampd (v, 0.0, 1.0));
        }
        return curve;
    }

    std::size_t seg = 0;

    for (int i = 0; i < points; ++i)
    {
        const double u = (points == 1)
                             ? 0.0
                             : static_cast<double> (i) / static_cast<double> (points - 1);
        const double t = curve.durationSeconds * u;

        double v = 0.0;
        if (t <= sim.front().t)
        {
            v = sim.front().value;
        }
        else if (t >= sim.back().t)
        {
            v = sim.back().value;
        }
        else
        {
            while (seg + 1 < sim.size() && sim[seg + 1].t < t)
                ++seg;

            const Sample& a = sim[seg];
            const Sample& b = sim[seg + 1];
            const double uu = (b.t > a.t) ? detail::clampd ((t - a.t) / (b.t - a.t), 0.0, 1.0) : 0.0;
            v = a.value + (b.value - a.value) * uu;
        }

        curve.values[static_cast<std::size_t> (i)] =
            static_cast<float> (detail::clampd (v, 0.0, 1.0));
    }

    return curve;
}

// Linearer Betrag des Filter-Frequenzgangs für die UI.
// typeChoice 0..7: {"LP","HP","BP","UBP","Nch","Pek","LP2","off"}
// cutoff/resonance: 0..127 wie die Firmware-Parameter.
struct AegGraph
{
    struct Point
    {
        float x = 0.0f; // normalised display x (log time axis)
        float y = 0.0f; // 0..1 envelope level
    };
    std::vector<Point> points;
};

// Normalised x position of a time on the same log-time axis that aegGraph()
// uses (1 ms .. 30 s, 256 base samples): 0 = trigger origin, 1 = maxDuration.
inline float aegLogX (double t, int basePoints = 256,
                      double maxDurationSeconds = 30.0,
                      double logMinSeconds = 0.001)
{
    basePoints = std::max (2, basePoints);
    if (! std::isfinite (t) || t <= 0.0)
        return 0.0f;
    const double maxDuration = std::max (0.02, maxDurationSeconds);
    const double logMin = std::max (1.0e-6, std::min (logMinSeconds, maxDuration * 0.5));
    const double logSpan = std::log (maxDuration / logMin);
    const double u = logSpan > 0.0
                         ? detail::clampd (std::log (t / logMin) / logSpan, 0.0, 1.0)
                         : 0.0;
    return static_cast<float> ((1.0 + u * static_cast<double> (basePoints - 2))
                               / static_cast<double> (basePoints - 1));
}

// Envelope polyline for the display. Base samples follow the logarithmic
// 1 ms..maxDuration axis; Repeat cycles additionally get their own sampled
// points at their real times so even very short / late repeat ramps are drawn
// without gaps or aliasing.
inline AegGraph aegGraph (int attack, int decay, int slope, int repeat,
                          int basePoints = 192, double maxDurationSeconds = 30.0,
                          double logMinSeconds = 0.001)
{
    AegGraph graph;
    basePoints = std::max (2, basePoints);
    const double maxDuration = std::max (0.02, maxDurationSeconds);
    const double logMin = std::max (1.0e-6, std::min (logMinSeconds, maxDuration * 0.5));
    const double logSpan = std::log (maxDuration / logMin);

    const double attackInc = detail::aegCalcTime (attack, detail::kTimeKAttack);
    const double decayInc = detail::aegCalcTime (decay, detail::kTimeKDecay);

    const int slopeParam = detail::clampParam (slope);
    const double amount = ((static_cast<double> (slopeParam) / 127.0) - 0.5) * 1.999;
    const double slopeVal = 2.0 * amount / (1.0 - amount);
    const double invAmount = -amount;
    const double invSlope = 2.0 * invAmount / (1.0 - invAmount);

    const int repeatParam = detail::clampParam (repeat);
    enum class State
    {
        Attack,
        Decay,
        Repeat
    };

    State state = repeatParam > 0 ? State::Repeat : State::Attack;
    double value = repeatParam > 0 ? 1.0 : 0.0;
    int repeatCnt = repeatParam;

    struct Block
    {
        double t = 0.0;
        double v = 0.0;
    };

    const auto outputFor = [&] (double v, double shape) -> double
    {
        return detail::clampd (detail::aegSlopeValue (v, shape), 0.0, 1.0);
    };

    std::vector<Block> sim;
    std::vector<std::vector<Block>> cycleBlocks;
    const double dt = 1.0 / detail::kUpdateRate;
    const int maxSteps = static_cast<int> (std::floor (maxDuration * detail::kUpdateRate));
    sim.reserve (static_cast<std::size_t> (maxSteps + 2));

    const double initialOut = outputFor (value, state == State::Repeat ? slopeVal : invSlope);
    sim.push_back (Block { 0.0, initialOut });
    if (state == State::Repeat)
    {
        cycleBlocks.emplace_back();
        cycleBlocks.back().push_back (sim.back());
    }

    for (int step = 1; step <= maxSteps; ++step)
    {
        const double t = static_cast<double> (step) * dt;
        const State previousState = state;
        double out = 0.0;
        bool finished = false;
        bool newCycle = false;
        bool toDecay = false;

        switch (state)
        {
            case State::Attack:
                value += attackInc;
                if (value >= 1.0)
                {
                    value = 1.0;
                    state = State::Decay;
                }
                out = outputFor (value, invSlope);
                break;

            case State::Repeat:
                if (value > 0.0)
                {
                    value -= attackInc;
                }
                else
                {
                    --repeatCnt;
                    if (repeatCnt > 0)
                    {
                        value = 1.0;
                        newCycle = true;
                    }
                    else
                    {
                        state = State::Decay;
                        value = 1.0;
                        toDecay = true;
                    }
                }
                out = outputFor (value, slopeVal);
                break;

            case State::Decay:
                if (value > 0.0)
                {
                    value -= decayInc;
                    if (value <= 0.0)
                    {
                        value = 0.0;
                        out = 0.0;
                        finished = true;
                    }
                    else
                    {
                        out = outputFor (value, slopeVal);
                    }
                }
                else
                {
                    value = 0.0;
                    out = 0.0;
                    finished = true;
                }
                break;
        }

        sim.push_back (Block { t, detail::clampd (out, 0.0, 1.0) });

        if (previousState == State::Repeat && ! cycleBlocks.empty())
        {
            if (newCycle)
            {
                cycleBlocks.emplace_back();
                cycleBlocks.back().push_back (sim.back());
            }
            else if (! toDecay)
            {
                cycleBlocks.back().push_back (sim.back());
            }
        }

        if (finished)
            break;
    }

    const auto xForTime = [&] (double t) -> float
    {
        if (t <= 0.0)
            return 0.0f;
        const double u = detail::clampd (std::log (t / logMin) / logSpan, 0.0, 1.0);
        return static_cast<float> ((1.0 + u * static_cast<double> (basePoints - 2))
                                   / static_cast<double> (basePoints - 1));
    };

    const auto evalAt = [&] (double t) -> float
    {
        if (t <= 0.0 || sim.size() <= 1)
            return static_cast<float> (detail::clampd (initialOut, 0.0, 1.0));
        std::size_t index = static_cast<std::size_t> (std::floor (t / dt)) + 1;
        if (index >= sim.size())
            index = sim.size() - 1;
        return static_cast<float> (detail::clampd (sim[index].v, 0.0, 1.0));
    };

    for (int i = 0; i < basePoints; ++i)
    {
        if (i == 0)
        {
            graph.points.push_back ({ 0.0f, static_cast<float> (detail::clampd (initialOut, 0.0, 1.0)) });
            continue;
        }
        const double u = static_cast<double> (i - 1)
                         / static_cast<double> (basePoints - 2);
        const double t = logMin * std::exp (logSpan * u);
        graph.points.push_back ({ static_cast<float> (static_cast<double> (i)
                                                      / static_cast<double> (basePoints - 1)),
                                  evalAt (t) });
    }

    // Explicit samples per repeat cycle keep the saw-tooth ramps intact even
    // when many short repeats would be skipped by the coarse base grid.
    for (const auto& cycle : cycleBlocks)
    {
        if (cycle.empty())
            continue;
        const int count = (int) cycle.size();
        const int wanted = std::min (count, 8);
        for (int k = 0; k < wanted; ++k)
        {
            const int index = wanted == 1
                                  ? 0
                                  : (int) std::lround ((double) k * (double) (count - 1)
                                                       / (double) (wanted - 1));
            const auto& b = cycle[(size_t) index];
            graph.points.push_back ({ xForTime (b.t),
                                      static_cast<float> (detail::clampd (b.v, 0.0, 1.0)) });
        }
    }

    std::stable_sort (graph.points.begin(), graph.points.end(),
                      [] (const AegGraph::Point& a, const AegGraph::Point& b)
                      {
                          return a.x < b.x;
                      });
    return graph;
}

inline float filterMagnitude (int typeChoice, int cutoff, int resonance,
                              double frequencyHz, int drive = 0)
{
    const int type = std::max (0, std::min (7, typeChoice));
    if (type == 7) // "off"
        return 1.0f;

    if (! std::isfinite (frequencyHz))
        frequencyHz = 20.0;
    frequencyHz = detail::clampd (frequencyHz, 20.0, 20000.0);

    const int cut = detail::clampParam (cutoff);
    const int res = detail::clampParam (resonance);

    const double val = static_cast<double> (cut) / 127.0;
    const double shaped = detail::valueShaperF2F (val, -0.9);
    const double f = shaped * 0.45;
    const double g = std::tan (detail::kPi * f);

    const double feedback = static_cast<double> (res) / 127.0;
    double q = 1.0 - feedback;
    if (q < 0.1)
        q = 0.02;
    const double R = (f >= 0.4499) ? 1.0 : q;

    using Complex = std::complex<double>;
    const double w = 2.0 * detail::kPi * frequencyHz / detail::kSampleRate;
    const Complex p = std::polar (1.0, -w);
    const Complex one (1.0, 0.0);

    double mag = 0.0;

    if (type == 6) // FILTER_NAIVE_2_POLE (LP2)
    {
        // Lineare Zustandsgleichungen; f_lp2 für stabile Anzeige begrenzen.
        const double fLp2 = detail::clampd (f * 2.21, 0.0, 0.99);
        const double qn = (1.0 - R) * 1.4 + (1.0 - R) / (1.0 - fLp2);
        const double c1 = 2.0 * fLp2 - 2.0 - fLp2 * qn + fLp2 * fLp2 * qn;
        const double c2 = (1.0 - fLp2) * (1.0 - fLp2 + fLp2 * qn);
        const Complex denom = one + c1 * p + c2 * p * p;
        const Complex h = (fLp2 * fLp2) / denom;
        mag = std::abs (h);
    }
    else
    {
        // Linearer ZDF-SVF (t0=t1=1). Exakte Auswertung der Übertragungs-
        // funktionen bei z=e^{jw}, ohne Samples zu simulieren.
        const double ff = g * g;
        const double twoR = 2.0 * R;
        const Complex denom = (1.0 + ff + twoR * g)
                              + 2.0 * (ff - 1.0) * p
                              + (1.0 + ff - twoR * g) * p * p;
        const Complex onePlusP = one + p;
        const Complex y1 = (g * g) * onePlusP * onePlusP / denom;
        const Complex y0 = g * (one - p * p) / denom;
        const Complex ugb = twoR * y0; // 2*R*y0

        Complex h;
        switch (type)
        {
            case 0: // LP: y1
                h = y1;
                break;
            case 1: // HP: x - 2*R*y0 - y1
                h = one - ugb - y1;
                break;
            case 2: // BP: y0
                h = y0;
                break;
            case 3: // UBP: 2*R*y0
                h = ugb;
                break;
            case 4: // Nch: x - 2*R*y0
                h = one - ugb;
                break;
            case 5: // Pek: y1 - (x - 2*R*y0 - y1)
                h = y1 - (one - ugb - y1);
                break;
            default:
                h = one;
                break;
        }
        mag = std::abs (h);
    }

    if (! std::isfinite (mag))
        return std::isnan (mag) ? 0.0f : 100.0f;

    // Filter Drive scales the input into the filter's soft clipper
    // (drive = 0.4 + d^2 * 6 in the firmware). Display it relative to the
    // default drive setting (0 dB at drive 0, up to ~+24 dB at drive 127) as
    // a visual hint; the nonlinear harmonic saturation itself is not modelled.
    const double d = static_cast<double> (detail::clampParam (drive)) / 127.0;
    const double relativeDriveGain = (0.4 + d * d * 6.0) / 0.4;
    mag *= relativeDriveGain;

    return static_cast<float> (detail::clampd (mag, 0.0, 100.0));
}

// Optional: gleicher Wert in dB (für Skalen/Beschriftungen).
inline double filterMagnitudeDb (int typeChoice, int cutoff, int resonance,
                                 double frequencyHz, int drive = 0)
{
    const double mag = static_cast<double> (
        filterMagnitude (typeChoice, cutoff, resonance, frequencyHz, drive));
    return 20.0 * std::log10 (std::max (mag, 1.0e-6));
}

} // namespace schlag::visualcurves

#pragma once

// Output safety stage for SCHLAG: zero-latency, gated 20 Hz subsonic/DC guard
// (4 cascaded second-order stages, 48 dB/oct while engaged) followed by a
// stereo-linked soft ceiling just below 0 dBFS. Below the guard thresholds and
// the ceiling knee the signal passes bit-identically. Constants are generated
// from tools/audio-safety-limits.json into AudioSafetyLimits.h.

#include "AudioSafetyLimits.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace schlag
{
class SafetyStage
{
public:
    static constexpr int kMaxChannels = 8;

    void prepare (double sampleRate)
    {
        rate = sampleRate > 1.0 ? sampleRate : 48000.0;
        constexpr double kPi = 3.14159265358979323846;
        constexpr double kQ = 0.7071067811865476;
        const double w0 = 2.0 * kPi * schlag_safety::hpfHz / rate;
        const double cosW = std::cos (w0);
        const double alpha = std::sin (w0) / (2.0 * kQ);
        const double a0 = 1.0 + alpha;

        hpB0 = (1.0 + cosW) * 0.5 / a0;
        hpB1 = -(1.0 + cosW) / a0;
        hpB2 = hpB0;
        hpA1 = -2.0 * cosW / a0;
        hpA2 = (1.0 - alpha) / a0;

        lpB0 = (1.0 - cosW) * 0.5 / a0;
        lpB1 = (1.0 - cosW) / a0;
        lpB2 = lpB0;
        reset();
    }

    void reset() noexcept
    {
        channels = {};
        for (auto& ch : channels)
            ch = ChannelState {};
    }

    inline float subsonicGuard (int channel, float sample) noexcept
    {
        if (channel < 0 || channel >= kMaxChannels)
            return std::isfinite (sample) ? sample : 0.0f;
        if (! std::isfinite (sample))
            sample = 0.0f;

        auto& ch = channels[(size_t) channel];
        const double x = (double) sample;

        const double hp1 = hpB0 * x + hpB1 * ch.hpf1.x1 + hpB2 * ch.hpf1.x2
                           - hpA1 * ch.hpf1.y1 - hpA2 * ch.hpf1.y2;
        push (ch.hpf1, x, hp1);
        const double hp2 = hpB0 * hp1 + hpB1 * ch.hpf2.x1 + hpB2 * ch.hpf2.x2
                           - hpA1 * ch.hpf2.y1 - hpA2 * ch.hpf2.y2;
        push (ch.hpf2, hp1, hp2);
        const double hp3 = hpB0 * hp2 + hpB1 * ch.hpf3.x1 + hpB2 * ch.hpf3.x2
                           - hpA1 * ch.hpf3.y1 - hpA2 * ch.hpf3.y2;
        push (ch.hpf3, hp2, hp3);
        const double hp4 = hpB0 * hp3 + hpB1 * ch.hpf4.x1 + hpB2 * ch.hpf4.x2
                           - hpA1 * ch.hpf4.y1 - hpA2 * ch.hpf4.y2;
        push (ch.hpf4, hp3, hp4);

        const double lpOut = lpB0 * x + lpB1 * ch.lp.x1 + lpB2 * ch.lp.x2
                             - hpA1 * ch.lp.y1 - hpA2 * ch.lp.y2;
        push (ch.lp, x, lpOut);

        ch.dcEstimate += 0.01 * (std::abs (lpOut) - ch.dcEstimate);
        const double target = ch.dcEstimate > schlag_safety::dcGuardThreshold
                                  ? 1.0
                                  : (ch.dcEstimate < schlag_safety::dcGuardRelease
                                         ? 0.0
                                         : ch.gate);
        ch.gate += 0.005 * (target - ch.gate);
        if (ch.gate < 1.0e-4 && target == 0.0)
            ch.gate = 0.0;

        const double y = x + (hp4 - x) * ch.gate;
        return std::isfinite (y) ? (float) y : 0.0f;
    }

    inline void softCeilingStereo (float& left, float& right) noexcept
    {
        if (! std::isfinite (left))
            left = 0.0f;
        if (! std::isfinite (right))
            right = 0.0f;

        constexpr float kneeStart = (float) schlag_safety::kneeStart;
        constexpr float ceiling = (float) schlag_safety::ceilingLinear;
        constexpr float span = ceiling - kneeStart;
        const float peak = std::max (std::abs (left), std::abs (right));
        if (peak > kneeStart)
        {
            const float shaped = kneeStart + span * std::tanh ((peak - kneeStart) / span);
            const float gain = shaped / peak;
            left *= gain;
            right *= gain;
        }
        left = std::clamp (left, -ceiling, ceiling);
        right = std::clamp (right, -ceiling, ceiling);
    }

    inline float softCeilingMono (float sample) noexcept
    {
        if (! std::isfinite (sample))
            sample = 0.0f;
        constexpr float kneeStart = (float) schlag_safety::kneeStart;
        constexpr float ceiling = (float) schlag_safety::ceilingLinear;
        constexpr float span = ceiling - kneeStart;
        const float peak = std::abs (sample);
        if (peak > kneeStart)
        {
            const float shaped = kneeStart + span * std::tanh ((peak - kneeStart) / span);
            sample *= shaped / peak;
        }
        return std::clamp (sample, -ceiling, ceiling);
    }

private:
    struct BiquadState
    {
        double x1 = 0.0, x2 = 0.0, y1 = 0.0, y2 = 0.0;
    };

    struct ChannelState
    {
        BiquadState hpf1, hpf2, hpf3, hpf4, lp;
        double dcEstimate = 0.0;
        double gate = 0.0;
    };

    static inline void push (BiquadState& s, double x, double y) noexcept
    {
        s.x2 = s.x1;
        s.x1 = x;
        s.y2 = s.y1;
        s.y1 = y;
    }

    double rate = 48000.0;
    double hpB0 = 1.0, hpB1 = 0.0, hpB2 = 0.0, hpA1 = 0.0, hpA2 = 0.0;
    double lpB0 = 0.0, lpB1 = 0.0, lpB2 = 0.0;
    std::array<ChannelState, kMaxChannels> channels {};
};
} // namespace schlag

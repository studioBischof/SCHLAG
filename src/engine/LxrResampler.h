#pragma once

// Resamples the LXR engine's fixed 44.14 kHz / 64-frame blocks to the host
// sample rate with a windowed-sinc (Blackman, 64 taps, 512 phases).
// Port of LXR-02/src/engine.rs (Resampler).
//
// Channels: [0] out1 L, [1] out1 R, [2] out2 L, [3] out2 R (both folded into
// the main stereo mix), [4..9] the six decimated mono voice blocks for
// SCHLAG's per-voice Multi-Out channels.

#include <array>
#include <vector>

class LxrEngine;

class LxrResampler
{
public:
    static constexpr int kChannels = 10;

    explicit LxrResampler (double hostRate = 48000.0);

    void setHostRate (double hostRate);
    double getHostRate() const { return rate; }

    void reset();

    // Pops the next frame at the host rate: 4 stereo channels + 6 direct voices.
    std::array<float, kChannels> next (LxrEngine& engine);

private:
    void buildTable();

    double rate = 48000.0;
    double pos = 0.0;
    double step = 1.0;
    std::vector<std::array<float, kChannels>> frames;
    std::vector<float> table;
};

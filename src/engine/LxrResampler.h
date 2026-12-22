#pragma once

// Resamples the LXR engine's fixed 44.14 kHz / 64-frame blocks to the host
// sample rate with a windowed-sinc (Blackman, 64 taps, 512 phases).
// Port of LXR-02/src/engine.rs (Resampler).
//
// Channels: [0] out1 L, [1] out1 R, [2] out2 L, [3] out2 R (both folded into
// the main stereo mix), [4..9] the six decimated mono voice blocks for
// SCHLAG's per-voice Multi-Out channels.

#include <array>
#include <cstdint>
#include <functional>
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
    // directMask selects which direct voice channels (bits 0..5) need FIR
    // filtering; the frame history still stores all channels so toggling the
    // routing later stays sample-identical.
    std::array<float, kChannels> next (LxrEngine& engine, uint8_t directMask = 0x3f);

    // Called on the audio thread right after a new 64-frame engine block was
    // rendered (used for the visual scope taps; must stay allocation-free).
    std::function<void()> onBlockRendered;

private:
    void buildTable();

    static constexpr size_t kRingSize = 4096; // power of two, > retained window + kBlockFrames

    double rate = 48000.0;
    double pos = 0.0;
    double step = 1.0;
    std::array<std::array<float, kChannels>, kRingSize> ring {};
    uint64_t produced = 0; // total frames rendered into the ring
    uint64_t base = 0;     // absolute index of the oldest retained frame
    std::vector<float> table;
};

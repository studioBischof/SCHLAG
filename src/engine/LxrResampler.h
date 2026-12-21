#pragma once

// Resamples the LXR engine's fixed 44.14 kHz / 64-frame blocks to the host
// sample rate with a windowed-sinc (Blackman, 64 taps, 512 phases).
// Port of LXR-02/src/engine.rs (Resampler).

#include <array>
#include <vector>

class LxrEngine;

class LxrResampler
{
public:
    explicit LxrResampler (double hostRate = 48000.0);

    void setHostRate (double hostRate);
    double getHostRate() const { return rate; }

    void reset();

    // Pops the next frame at the host rate: [out1 L, out1 R, out2 L, out2 R].
    std::array<float, 4> next (LxrEngine& engine);

private:
    void buildTable();

    double rate = 48000.0;
    double pos = 0.0;
    double step = 1.0;
    std::vector<std::array<float, 4>> frames;
    std::vector<float> table;
};

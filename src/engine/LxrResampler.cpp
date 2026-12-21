#include "LxrResampler.h"

#include "LxrEngine.h"

#include <algorithm>
#include <cmath>

namespace
{
// Taps on each side of the read position (the kernel is 2 * HALF samples wide).
constexpr int kHalf = 32;
constexpr int kTaps = kHalf * 2;
constexpr int kPhases = 512;

double sinc (double x)
{
    if (std::abs (x) < 1e-9)
        return 1.0;
    const double px = 3.14159265358979323846 * x;
    return std::sin (px) / px;
}
} // namespace

LxrResampler::LxrResampler (double hostRate)
{
    setHostRate (hostRate);
}

void LxrResampler::setHostRate (double hostRate)
{
    rate = hostRate > 0.0 ? hostRate : 48000.0;
    step = LxrEngine::kEngineRate / rate;
    buildTable();
    reset();
}

void LxrResampler::buildTable()
{
    // Cut at the lower Nyquist frequency, with a little margin for the transition band.
    const double cutoff = 0.5 * std::min (step, 1.0) * 0.94;
    table.assign ((size_t) kPhases * (size_t) kTaps, 0.0f);

    for (int ph = 0; ph < kPhases; ++ph)
    {
        const double frac = (double) ph / (double) kPhases;
        double sum = 0.0;
        for (int j = 0; j < kTaps; ++j)
        {
            const double x = (double) j - (double) (kHalf - 1) - frac;
            const double n = (double) j / (double) (kTaps - 1);
            const double window = 0.42 - 0.5 * std::cos (2.0 * 3.14159265358979323846 * n)
                                  + 0.08 * std::cos (4.0 * 3.14159265358979323846 * n);
            const double w = 2.0 * cutoff * sinc (2.0 * cutoff * x) * window;
            table[(size_t) ph * (size_t) kTaps + (size_t) j] = (float) w;
            sum += w;
        }
        if (std::abs (sum) > 1e-9)
        {
            for (int j = 0; j < kTaps; ++j)
                table[(size_t) ph * (size_t) kTaps + (size_t) j] /= (float) sum; // unity gain at DC
        }
    }
}

void LxrResampler::reset()
{
    frames.clear();
    frames.reserve (4096);
    // HALF frames of history in front of the first rendered frame
    for (int i = 0; i < kHalf; ++i)
        frames.push_back ({});
    pos = (double) (kHalf - 1);
}

std::array<float, LxrResampler::kChannels> LxrResampler::next (LxrEngine& engine)
{
    const size_t i = (size_t) pos;
    while (i + (size_t) kHalf >= frames.size())
    {
        const size_t oldSize = frames.size();
        frames.resize (oldSize + (size_t) LxrEngine::kBlockFrames);
        // The engine renders four separate stereo channel buffers; render into a
        // scratch block and interleave, plus the six decimated mono voices.
        std::array<float, LxrEngine::kBlockFrames> l {}, r {}, l2 {}, r2 {};
        engine.render (l.data(), r.data(), l2.data(), r2.data());
        std::array<std::array<float, LxrEngine::kBlockFrames>, 6> direct {};
        for (uint8_t v = 0; v < 6; ++v)
            engine.getDirectBlock (v, direct[v].data());
        for (int f = 0; f < LxrEngine::kBlockFrames; ++f)
        {
            auto& frame = frames[oldSize + (size_t) f];
            frame[0] = l[(size_t) f];
            frame[1] = r[(size_t) f];
            frame[2] = l2[(size_t) f];
            frame[3] = r2[(size_t) f];
            for (int v = 0; v < 6; ++v)
                frame[(size_t) (4 + v)] = direct[(size_t) v][(size_t) f];
        }
    }

    const float frac = (float) (pos - (double) i);
    const size_t ph = std::min ((size_t) ((double) frac * (double) kPhases), (size_t) kPhases - 1);
    const float* w = &table[ph * (size_t) kTaps];

    std::array<float, kChannels> out {};
    for (int j = 0; j < kTaps; ++j)
    {
        const auto& f = frames[i + (size_t) j + 1 - (size_t) kHalf];
        for (int c = 0; c < kChannels; ++c)
            out[(size_t) c] += f[(size_t) c] * w[j];
    }

    pos += step;
    // Drop consumed frames, keeping HALF frames of history.
    const size_t consumed = (size_t) pos - (size_t) (kHalf - 1);
    if (consumed >= 1024)
    {
        frames.erase (frames.begin(), frames.begin() + (std::ptrdiff_t) consumed);
        pos -= (double) consumed;
    }
    return out;
}

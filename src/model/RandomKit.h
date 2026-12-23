#pragma once

// "I feel lucky": musically constrained random kit for the six voices.
//
// The naive full-range randomizer produced unusable kits: decays up to several
// seconds and gains/drive/FM all at once. This generator instead follows the
// archetype recipes of the open-source CLATTER project (src/sound/kitgen.ts:
// kick / tom / perc / snare / clap / hat / cymbal, each narrowed by a flavour:
// machine, electro, acoustic, industrial, glitch, dub), ported to the
// SCHLAG/LXR-02 parameter numbers. On top of the famous "never too wild"
// draw it applies hard loudness/length guards (calibrated decay ranges,
// moderate voice volumes, capped drive/resonance/FM).

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <initializer_list>

#include <juce_audio_processors/juce_audio_processors.h>

#include "SchlagData.h"

namespace schlag
{
namespace randomkit
{
enum class Key : uint8_t
{
    Wave, Coarse, Fine, Pwm,
    FmAmt, FmFreq, FmWave, FmMode,
    M1Wave, M1Freq, M1Amt, M2Wave, M2Freq, M2Amt,
    NoiseFreq, NoiseMix,
    PDecay, PSlope, PAmt,
    Attack, Decay, DecayOpen, Slope, Repeat,
    TWave, TVol, TFreq,
    Cutoff, Reso, FType, FDrive,
    LfoRate, LfoSync, LfoDepth, LfoWave, LfoRetrig, LfoPhase, LfoTarget,
    VelAmt, VelVol, Vol, Pan, Rate, Drive,
    Count
};

inline int paramOfKey (int voice, Key key)
{
    if (voice < 0 || voice > 5)
        return -1;

    static constexpr int wave[6] = { 1, 2, 3, 4, 6, 7 };
    static constexpr int coarse[6] = { 8, 10, 12, 14, 16, 18 };
    static constexpr int fine[6] = { 9, 11, 13, 15, 17, 19 };
    static constexpr int pwm[6] = { 228, 229, 230, 231, 232, 233 };
    static constexpr int fmAmt[3] = { 82, 84, 86 };
    static constexpr int fmFreq[3] = { 83, 85, 87 };
    static constexpr int fmWave[3] = { 20, 21, 22 };
    static constexpr int fmMode[3] = { 134, 135, 136 };
    static constexpr int m1Wave[6] = { -1, -1, -1, -1, 23, 25 };
    static constexpr int m1Freq[6] = { -1, -1, -1, -1, 29, 33 };
    static constexpr int m1Amt[6] = { -1, -1, -1, -1, 31, 35 };
    static constexpr int m2Wave[6] = { -1, -1, -1, -1, 24, 26 };
    static constexpr int m2Freq[6] = { -1, -1, -1, -1, 30, 34 };
    static constexpr int m2Amt[6] = { -1, -1, -1, -1, 32, 36 };
    static constexpr int pDecay[4] = { 70, 71, 72, 73 };
    static constexpr int pSlope[4] = { 78, 79, 80, 81 };
    static constexpr int pAmt[4] = { 74, 75, 76, 77 };
    static constexpr int attack[6] = { 49, 51, 53, 55, 57, 59 };
    static constexpr int decay[6] = { 50, 52, 54, 56, 58, 60 };
    static constexpr int slope[6] = { 62, 63, 64, 65, 66, 67 };
    static constexpr int repeat[6] = { -1, -1, -1, 68, 69, -1 };
    static constexpr int tWave[6] = { 203, 204, 205, 206, 207, 208 };
    static constexpr int tVol[6] = { 197, 198, 199, 200, 201, 202 };
    static constexpr int tFreq[6] = { 209, 210, 211, 212, 213, 214 };
    static constexpr int cutoff[6] = { 37, 38, 39, 40, 41, 42 };
    static constexpr int reso[6] = { 43, 44, 45, 46, 47, 48 };
    static constexpr int ftype[6] = { 191, 192, 193, 194, 195, 196 };
    static constexpr int fdrive[6] = { 128, 129, 130, 131, 132, 133 };
    static constexpr int pan[6] = { 94, 95, 96, 99, 100, 101 };

    switch (key)
    {
        case Key::Wave: return wave[voice];
        case Key::Coarse: return coarse[voice];
        case Key::Fine: return fine[voice];
        case Key::Pwm: return pwm[voice];
        case Key::FmAmt: return voice < 3 ? fmAmt[voice] : -1;
        case Key::FmFreq: return voice < 3 ? fmFreq[voice] : -1;
        case Key::FmWave: return voice < 3 ? fmWave[voice] : -1;
        case Key::FmMode: return voice < 3 ? fmMode[voice] : -1;
        case Key::M1Wave: return m1Wave[voice];
        case Key::M1Freq: return m1Freq[voice];
        case Key::M1Amt: return m1Amt[voice];
        case Key::M2Wave: return m2Wave[voice];
        case Key::M2Freq: return m2Freq[voice];
        case Key::M2Amt: return m2Amt[voice];
        case Key::NoiseFreq: return voice == 3 ? 27 : -1;
        case Key::NoiseMix: return voice == 3 ? 28 : -1;
        case Key::PDecay: return voice < 4 ? pDecay[voice] : -1;
        case Key::PSlope: return voice < 4 ? pSlope[voice] : -1;
        case Key::PAmt: return voice < 4 ? pAmt[voice] : -1;
        case Key::Attack: return attack[voice];
        case Key::Decay: return decay[voice];
        case Key::DecayOpen: return voice == 5 ? 61 : -1;
        case Key::Slope: return slope[voice];
        case Key::Repeat: return repeat[voice];
        case Key::TWave: return tWave[voice];
        case Key::TVol: return tVol[voice];
        case Key::TFreq: return tFreq[voice];
        case Key::Cutoff: return cutoff[voice];
        case Key::Reso: return reso[voice];
        case Key::FType: return ftype[voice];
        case Key::FDrive: return fdrive[voice];
        case Key::LfoRate: return 115 + voice;
        case Key::LfoSync: return 179 + voice;
        case Key::LfoDepth: return 121 + voice;
        case Key::LfoWave: return 155 + voice;
        case Key::LfoRetrig: return 173 + voice;
        case Key::LfoPhase: return 185 + voice;
        case Key::LfoTarget: return 167 + voice;
        case Key::VelAmt: return 143 + voice;
        case Key::VelVol: return 137 + voice;
        case Key::Vol: return 88 + voice;
        case Key::Pan: return pan[voice];
        case Key::Rate: return 108 + voice;
        case Key::Drive: return 102 + voice;
        default: return -1;
    }
}

enum class Archetype : uint8_t { Kick, Tom, Perc, Snare, Clap, Hat, Cymbal };
enum class Flavour : uint8_t { Machine, Electro, Acoustic, Industrial, Glitch, Dub };

struct Spec
{
    uint8_t kind = 0; // 0 none, 1 range, 2 weighted pick list
    int16_t lo = 0;
    int16_t hi = 0;
    std::array<uint8_t, 8> picks {};
    uint8_t count = 0;
};

inline Spec range (int lo, int hi)
{
    Spec s;
    s.kind = 1;
    s.lo = (int16_t) lo;
    s.hi = (int16_t) hi;
    return s;
}

inline Spec pick (std::initializer_list<int> list)
{
    Spec s;
    s.kind = 2;
    int n = 0;
    for (int v : list)
        if (n < (int) s.picks.size())
            s.picks[(size_t) n++] = (uint8_t) v;
    s.count = (uint8_t) n;
    return s;
}

struct Rng
{
    uint32_t state;

    explicit Rng (uint32_t seed) : state (seed != 0 ? seed : 0x6D2B79F5u) {}

    uint32_t next()
    {
        uint32_t x = state;
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        state = x;
        return x;
    }

    int range (int lo, int hi)
    {
        if (hi <= lo)
            return lo;
        return lo + (int) (next() % (uint32_t) (hi - lo + 1));
    }

    float unit()
    {
        return (float) (next() >> 8) * (1.0f / 16777216.0f);
    }

    bool chance (float probability)
    {
        return probability > 0.0f && unit() < probability;
    }
};

struct KeySpec
{
    Key key;
    Spec spec;
};

class Recipe
{
public:
    void set (Key k, Spec s) { specs[(size_t) k] = s; }
    void apply (std::initializer_list<KeySpec> list)
    {
        for (const auto& e : list)
            set (e.key, e.spec);
    }
    const Spec& operator[] (Key k) const { return specs[(size_t) k]; }

private:
    std::array<Spec, (size_t) Key::Count> specs {};
};

// Base recipes: values live in the engine's 0..127 parameter space. They follow
// CLATTER's ARCHETYPES table (kitgen.ts), which was calibrated against the
// LXR-02 firmware (decay 10 ~ 125 ms, 20 ~ 275 ms, 40 ~ 670 ms).
inline void setBaseRecipe (Recipe& r, Archetype a)
{
    using K = Key;
    switch (a)
    {
        case Archetype::Kick:
            r.apply ({
                { K::Wave, pick ({ 0, 0, 0, 1 }) },
                { K::Coarse, range (24, 36) },
                { K::Fine, range (58, 68) },
                { K::PAmt, range (45, 110) },
                { K::PDecay, range (12, 40) },
                { K::PSlope, range (10, 60) },
                { K::Attack, range (0, 2) },
                { K::Decay, range (16, 34) },
                { K::Slope, range (20, 70) },
                { K::FmAmt, range (0, 22) },
                { K::FmFreq, range (30, 70) },
                { K::FmWave, pick ({ 0, 1 }) },
                { K::FmMode, pick ({ 0 }) },
                { K::TWave, pick ({ 0, 2, 3, 5, 10, 13 }) },
                { K::TVol, range (20, 80) },
                { K::TFreq, range (25, 60) },
                { K::Cutoff, range (70, 127) },
                { K::Reso, range (0, 30) },
                { K::FType, pick ({ 0, 0, 6 }) },
                { K::Drive, range (0, 40) },
            });
            break;

        case Archetype::Tom:
            r.apply ({
                { K::Wave, pick ({ 0, 0, 1 }) },
                { K::Coarse, range (38, 60) },
                { K::Fine, range (55, 72) },
                { K::PAmt, range (18, 60) },
                { K::PDecay, range (16, 45) },
                { K::PSlope, range (10, 50) },
                { K::Attack, range (0, 2) },
                { K::Decay, range (14, 28) },
                { K::Slope, range (10, 50) },
                { K::FmAmt, range (0, 40) },
                { K::FmFreq, range (40, 90) },
                { K::FmWave, pick ({ 0, 1, 2 }) },
                { K::FmMode, pick ({ 0, 0, 1 }) },
                { K::TWave, pick ({ 0, 2, 12, 6 }) },
                { K::TVol, range (10, 60) },
                { K::TFreq, range (25, 70) },
                { K::Cutoff, range (75, 127) },
                { K::Reso, range (0, 50) },
                { K::FType, pick ({ 0, 0, 6 }) },
                { K::Drive, range (0, 35) },
            });
            break;

        case Archetype::Perc:
            r.apply ({
                { K::Wave, pick ({ 0, 1, 2, 3, 5 }) },
                { K::Coarse, range (58, 90) },
                { K::Fine, range (40, 88) },
                { K::Pwm, range (10, 110) },
                { K::PAmt, range (0, 50) },
                { K::PDecay, range (4, 25) },
                { K::PSlope, range (0, 60) },
                { K::Attack, range (0, 3) },
                { K::Decay, range (5, 16) },
                { K::Slope, range (0, 40) },
                { K::FmAmt, range (30, 110) },
                { K::FmFreq, range (50, 110) },
                { K::FmWave, pick ({ 0, 1, 2, 3, 4 }) },
                { K::FmMode, pick ({ 0, 0, 1 }) },
                { K::TWave, pick ({ 4, 6, 2, 8, 9 }) },
                { K::TVol, range (10, 70) },
                { K::TFreq, range (30, 100) },
                { K::Cutoff, range (60, 127) },
                { K::Reso, range (0, 80) },
                { K::FType, pick ({ 0, 1, 2, 3, 5 }) },
                { K::Drive, range (0, 60) },
            });
            break;

        case Archetype::Snare:
            r.apply ({
                { K::Wave, pick ({ 0, 1, 1 }) },
                { K::Coarse, range (42, 62) },
                { K::Fine, range (50, 76) },
                { K::NoiseFreq, range (90, 127) },
                { K::NoiseMix, range (92, 127) },
                { K::PAmt, range (20, 80) },
                { K::PDecay, range (8, 30) },
                { K::PSlope, range (0, 40) },
                { K::Attack, range (0, 2) },
                { K::Decay, range (8, 20) },
                { K::Slope, range (0, 40) },
                { K::Repeat, pick ({ 0 }) },
                { K::TWave, pick ({ 0, 11, 2, 6, 13 }) },
                { K::TVol, range (20, 80) },
                { K::TFreq, range (30, 70) },
                { K::Cutoff, range (85, 127) },
                { K::Reso, range (0, 50) },
                { K::FType, pick ({ 0, 1, 2, 3 }) },
                { K::Drive, range (10, 60) },
            });
            break;

        case Archetype::Clap:
            r.apply ({
                { K::Wave, pick ({ 0, 1 }) },
                { K::Coarse, range (50, 70) },
                { K::NoiseFreq, range (105, 127) },
                { K::NoiseMix, range (100, 127) },
                { K::PAmt, range (0, 30) },
                { K::PDecay, range (6, 20) },
                { K::Attack, range (0, 2) },
                { K::Decay, range (9, 18) },
                { K::Slope, range (0, 30) },
                { K::Repeat, range (3, 6) },
                { K::TWave, pick ({ 9, 0, 2 }) },
                { K::TVol, range (10, 60) },
                { K::TFreq, range (30, 70) },
                { K::Cutoff, range (60, 110) },
                { K::Reso, range (10, 60) },
                { K::FType, pick ({ 2, 3, 1 }) },
                { K::Drive, range (10, 50) },
            });
            break;

        case Archetype::Hat:
            r.apply ({
                { K::Wave, pick ({ 3, 3, 0, 2, 5 }) },
                { K::Coarse, range (70, 110) },
                { K::Fine, range (40, 88) },
                { K::Pwm, range (20, 100) },
                { K::M1Wave, pick ({ 3, 0, 2, 5 }) },
                { K::M1Freq, range (70, 127) },
                { K::M1Amt, range (60, 127) },
                { K::M2Wave, pick ({ 4, 4, 3 }) },
                { K::M2Freq, range (80, 127) },
                { K::M2Amt, range (70, 127) },
                { K::Attack, range (0, 1) },
                { K::Decay, range (2, 8) },
                { K::DecayOpen, range (12, 32) },
                { K::Slope, range (0, 30) },
                { K::TWave, pick ({ 8, 4, 0, 2 }) },
                { K::TVol, range (0, 50) },
                { K::TFreq, range (40, 100) },
                { K::Cutoff, range (70, 118) },
                { K::Reso, range (0, 60) },
                { K::FType, pick ({ 1, 1, 2, 3 }) },
                { K::Drive, range (0, 40) },
            });
            break;

        case Archetype::Cymbal:
            r.apply ({
                { K::Wave, pick ({ 3, 4, 0, 2, 5 }) },
                { K::Coarse, range (60, 112) },
                { K::Fine, range (40, 88) },
                { K::Pwm, range (20, 100) },
                { K::M1Wave, pick ({ 3, 0, 2, 4 }) },
                { K::M1Freq, range (60, 127) },
                { K::M1Amt, range (50, 127) },
                { K::M2Wave, pick ({ 4, 3, 0 }) },
                { K::M2Freq, range (60, 127) },
                { K::M2Amt, range (50, 127) },
                { K::Attack, range (0, 3) },
                { K::Decay, range (40, 80) },
                { K::Slope, range (0, 40) },
                { K::Repeat, pick ({ 0 }) },
                { K::TWave, pick ({ 8, 4, 0 }) },
                { K::TVol, range (0, 50) },
                { K::TFreq, range (40, 100) },
                { K::Cutoff, range (55, 110) },
                { K::Reso, range (0, 60) },
                { K::FType, pick ({ 1, 1, 2, 3 }) },
                { K::Drive, range (0, 40) },
            });
            break;
    }
}

// Flavour tunings: CLATTER's FLAVOUR_TUNING table, replacing ranges/menus per
// archetype so the characters really differ (not just scale one recipe).
inline void applyFlavour (Recipe& r, Archetype a, Flavour f)
{
    using K = Key;
    switch (f)
    {
        case Flavour::Machine:
            switch (a)
            {
                case Archetype::Kick: r.apply ({{ K::Wave, pick ({ 0 }) }, { K::PAmt, range (55, 95) }, { K::PDecay, range (14, 30) }, { K::Decay, range (16, 26) }, { K::FmAmt, range (0, 6) }, { K::Drive, range (0, 14) }, { K::TWave, pick ({ 5, 10, 2 }) }, { K::FType, pick ({ 0 }) }}); break;
                case Archetype::Tom: r.apply ({{ K::Wave, pick ({ 0 }) }, { K::FmAmt, range (0, 10) }, { K::Decay, range (14, 24) }, { K::Drive, range (0, 12) }}); break;
                case Archetype::Snare: r.apply ({{ K::Wave, pick ({ 1 }) }, { K::NoiseMix, range (95, 125) }, { K::Decay, range (9, 16) }, { K::Drive, range (0, 25) }, { K::Coarse, range (48, 60) }}); break;
                case Archetype::Clap: r.apply ({{ K::Decay, range (9, 14) }, { K::Repeat, range (3, 5) }}); break;
                case Archetype::Hat: r.apply ({{ K::Wave, pick ({ 3 }) }, { K::M1Wave, pick ({ 3 }) }, { K::M2Wave, pick ({ 4 }) }, { K::Decay, range (2, 5) }, { K::DecayOpen, range (14, 26) }, { K::Drive, range (0, 12) }, { K::Cutoff, range (85, 118) }}); break;
                case Archetype::Cymbal: r.apply ({{ K::Decay, range (40, 60) }, { K::Drive, range (0, 15) }}); break;
                case Archetype::Perc: break;
            }
            break;

        case Flavour::Electro:
            switch (a)
            {
                case Archetype::Kick: r.apply ({{ K::Wave, pick ({ 0, 0, 1 }) }, { K::Coarse, range (22, 30) }, { K::PAmt, range (60, 100) }, { K::PDecay, range (24, 44) }, { K::Decay, range (26, 42) }, { K::Slope, range (30, 70) }, { K::FmAmt, range (0, 8) }, { K::TWave, pick ({ 0, 5, 13 }) }, { K::Cutoff, range (85, 127) }, { K::FType, pick ({ 0, 6 }) }, { K::Drive, range (0, 28) }}); break;
                case Archetype::Tom: r.apply ({{ K::Wave, pick ({ 0, 1 }) }, { K::Coarse, range (40, 58) }, { K::PAmt, range (35, 70) }, { K::PDecay, range (24, 50) }, { K::Decay, range (20, 34) }}); break;
                case Archetype::Snare: r.apply ({{ K::Wave, pick ({ 0, 1, 1 }) }, { K::Coarse, range (44, 56) }, { K::NoiseMix, range (92, 120) }, { K::NoiseFreq, range (80, 115) }, { K::Decay, range (12, 24) }, { K::PAmt, range (30, 80) }, { K::PDecay, range (10, 28) }, { K::Cutoff, range (95, 127) }, { K::FType, pick ({ 0, 0, 2 }) }}); break;
                case Archetype::Clap: r.apply ({{ K::Decay, range (12, 22) }, { K::Repeat, range (2, 5) }, { K::NoiseFreq, range (95, 125) }, { K::FType, pick ({ 2, 2, 3 }) }}); break;
                case Archetype::Hat: r.apply ({{ K::Wave, pick ({ 2, 3, 5 }) }, { K::M1Wave, pick ({ 2, 3 }) }, { K::M2Wave, pick ({ 4, 3 }) }, { K::Decay, range (3, 9) }, { K::DecayOpen, range (16, 36) }, { K::Cutoff, range (70, 105) }, { K::FType, pick ({ 1, 2 }) }}); break;
                case Archetype::Cymbal: r.apply ({{ K::Decay, range (50, 80) }, { K::Cutoff, range (55, 100) }}); break;
                case Archetype::Perc: break;
            }
            break;

        case Flavour::Acoustic:
            switch (a)
            {
                case Archetype::Kick: r.apply ({{ K::Wave, pick ({ 0, 1 }) }, { K::Coarse, range (28, 40) }, { K::PAmt, range (30, 65) }, { K::PDecay, range (8, 20) }, { K::Decay, range (10, 20) }, { K::FmAmt, range (0, 4) }, { K::TVol, range (40, 100) }, { K::TWave, pick ({ 2, 5, 6, 10 }) }, { K::Drive, range (0, 12) }}); break;
                case Archetype::Tom: r.apply ({{ K::Wave, pick ({ 0, 1 }) }, { K::PAmt, range (20, 45) }, { K::PDecay, range (8, 20) }, { K::Decay, range (10, 18) }, { K::FmAmt, range (0, 6) }, { K::TWave, pick ({ 12, 6, 2 }) }}); break;
                case Archetype::Snare: r.apply ({{ K::Wave, pick ({ 1 }) }, { K::NoiseMix, range (100, 127) }, { K::NoiseFreq, range (100, 127) }, { K::Decay, range (6, 13) }, { K::PAmt, range (10, 40) }, { K::TWave, pick ({ 11, 6, 2 }) }, { K::TVol, range (50, 100) }, { K::Drive, range (0, 25) }}); break;
                case Archetype::Clap: r.apply ({{ K::Decay, range (7, 12) }, { K::Repeat, range (3, 6) }, { K::NoiseMix, range (100, 127) }}); break;
                case Archetype::Hat: r.apply ({{ K::Wave, pick ({ 3 }) }, { K::M1Amt, range (40, 90) }, { K::M2Amt, range (70, 127) }, { K::M2Wave, pick ({ 4 }) }, { K::Decay, range (2, 5) }, { K::DecayOpen, range (10, 22) }, { K::Cutoff, range (80, 118) }, { K::Drive, range (0, 6) }}); break;
                case Archetype::Cymbal: r.apply ({{ K::Decay, range (35, 55) }, { K::M2Wave, pick ({ 4 }) }}); break;
                case Archetype::Perc: break;
            }
            break;

        case Flavour::Industrial:
            switch (a)
            {
                case Archetype::Kick: r.apply ({{ K::Wave, pick ({ 1, 2, 3, 0 }) }, { K::Coarse, range (24, 38) }, { K::PAmt, range (70, 127) }, { K::PDecay, range (8, 24) }, { K::Decay, range (14, 28) }, { K::FmAmt, range (25, 80) }, { K::FmFreq, range (20, 90) }, { K::FmWave, pick ({ 2, 3, 4 }) }, { K::Drive, range (30, 90) }, { K::FDrive, range (25, 80) }}); break;
                case Archetype::Tom: r.apply ({{ K::Wave, pick ({ 1, 2, 3 }) }, { K::FmAmt, range (30, 90) }, { K::Drive, range (30, 85) }, { K::FDrive, range (20, 70) }}); break;
                case Archetype::Snare: r.apply ({{ K::Wave, pick ({ 2, 3, 1 }) }, { K::NoiseMix, range (95, 127) }, { K::NoiseFreq, range (60, 110) }, { K::Decay, range (10, 26) }, { K::Drive, range (40, 95) }, { K::FType, pick ({ 2, 3, 4, 5 }) }, { K::Reso, range (30, 85) }, { K::Cutoff, range (70, 120) }, { K::FDrive, range (20, 70) }}); break;
                case Archetype::Clap: r.apply ({{ K::Drive, range (40, 90) }, { K::FType, pick ({ 2, 3, 4 }) }, { K::Reso, range (30, 80) }, { K::FDrive, range (20, 60) }}); break;
                case Archetype::Hat: r.apply ({{ K::M1Amt, range (90, 127) }, { K::M2Amt, range (90, 127) }, { K::M1Freq, range (40, 127) }, { K::M2Freq, range (40, 127) }, { K::Wave, pick ({ 3, 2, 5 }) }, { K::FType, pick ({ 2, 4, 5 }) }, { K::Drive, range (30, 90) }, { K::Decay, range (2, 10) }, { K::Reso, range (25, 80) }}); break;
                case Archetype::Cymbal: r.apply ({{ K::M1Amt, range (90, 127) }, { K::M2Amt, range (90, 127) }, { K::Decay, range (40, 75) }, { K::Drive, range (30, 90) }, { K::FType, pick ({ 2, 4, 5 }) }, { K::Reso, range (25, 80) }}); break;
                case Archetype::Perc: break;
            }
            break;

        case Flavour::Glitch:
            switch (a)
            {
                case Archetype::Kick: r.apply ({{ K::Wave, pick ({ 0, 3, 5 }) }, { K::PAmt, range (85, 127) }, { K::PDecay, range (4, 14) }, { K::Decay, range (6, 14) }, { K::FmAmt, range (30, 100) }, { K::FmFreq, range (60, 127) }, { K::FmWave, pick ({ 0, 3, 4 }) }, { K::TWave, pick ({ 2, 4, 7, 13 }) }, { K::TVol, range (50, 110) }, { K::Drive, range (10, 60) }}); break;
                case Archetype::Tom: r.apply ({{ K::PAmt, range (60, 127) }, { K::PDecay, range (4, 16) }, { K::Decay, range (5, 13) }, { K::FmAmt, range (30, 100) }, { K::FmFreq, range (50, 127) }}); break;
                case Archetype::Snare: r.apply ({{ K::Wave, pick ({ 3, 5, 1 }) }, { K::Decay, range (4, 11) }, { K::NoiseMix, range (85, 127) }, { K::Repeat, pick ({ 0, 1, 2, 3 }) }, { K::TWave, pick ({ 4, 13, 2 }) }, { K::TVol, range (50, 110) }, { K::Drive, range (20, 70) }}); break;
                case Archetype::Clap: r.apply ({{ K::Decay, range (4, 9) }, { K::Repeat, range (4, 8) }}); break;
                case Archetype::Hat: r.apply ({{ K::Decay, range (1, 3) }, { K::DecayOpen, range (6, 14) }, { K::M1Freq, range (30, 127) }, { K::M2Freq, range (30, 127) }, { K::Wave, pick ({ 5, 3 }) }}); break;
                case Archetype::Cymbal: r.apply ({{ K::Decay, range (22, 40) }, { K::Wave, pick ({ 5, 3 }) }}); break;
                case Archetype::Perc: break;
            }
            break;

        case Flavour::Dub:
            switch (a)
            {
                case Archetype::Kick: r.apply ({{ K::Wave, pick ({ 0 }) }, { K::Coarse, range (20, 30) }, { K::PAmt, range (40, 80) }, { K::PDecay, range (26, 50) }, { K::Decay, range (28, 48) }, { K::Slope, range (40, 80) }, { K::FmAmt, range (0, 6) }, { K::Cutoff, range (70, 100) }, { K::FType, pick ({ 0, 6 }) }, { K::Drive, range (0, 20) }}); break;
                case Archetype::Tom: r.apply ({{ K::Wave, pick ({ 0 }) }, { K::Decay, range (22, 36) }, { K::PAmt, range (30, 60) }, { K::PDecay, range (28, 55) }, { K::Cutoff, range (60, 95) }}); break;
                case Archetype::Snare: r.apply ({{ K::Wave, pick ({ 0, 1 }) }, { K::Coarse, range (38, 52) }, { K::NoiseMix, range (85, 115) }, { K::NoiseFreq, range (60, 100) }, { K::Decay, range (16, 30) }, { K::Cutoff, range (70, 105) }, { K::FType, pick ({ 0, 2 }) }, { K::Drive, range (0, 25) }}); break;
                case Archetype::Clap: r.apply ({{ K::Decay, range (13, 24) }, { K::Cutoff, range (50, 90) }, { K::FType, pick ({ 2, 2, 0 }) }}); break;
                case Archetype::Hat: r.apply ({{ K::Decay, range (3, 7) }, { K::DecayOpen, range (18, 38) }, { K::Cutoff, range (55, 95) }, { K::FType, pick ({ 1, 2 }) }, { K::M1Amt, range (40, 90) }, { K::M2Amt, range (50, 100) }, { K::Drive, range (0, 10) }}); break;
                case Archetype::Cymbal: r.apply ({{ K::Decay, range (55, 80) }, { K::Cutoff, range (45, 85) }}); break;
                case Archetype::Perc: break;
            }
            break;
    }
}

struct Lean
{
    float decay;
    float drive;
    float fm;
    bool hasRate;
    int rateLo;
    int rateHi;
    float lfo;
};

inline Lean leanFor (Flavour f)
{
    switch (f)
    {
        case Flavour::Machine: return { 0.90f, 0.0f, 0.0f, false, 127, 127, 0.10f };
        case Flavour::Electro: return { 1.25f, 5.0f, 1.1f, false, 127, 127, 0.15f };
        case Flavour::Acoustic: return { 1.00f, 10.0f, 0.7f, false, 127, 127, 0.05f };
        case Flavour::Industrial: return { 1.10f, 40.0f, 1.3f, true, 60, 127, 0.30f };
        case Flavour::Glitch: return { 0.70f, 20.0f, 1.4f, true, 20, 127, 0.55f };
        case Flavour::Dub: return { 1.35f, 5.0f, 0.8f, false, 127, 127, 0.20f };
    }
    return { 1.0f, 0.0f, 0.0f, false, 127, 127, 0.10f };
}

inline Flavour pickFlavour (Rng& rng)
{
    static const Flavour table[13] = {
        Flavour::Machine, Flavour::Machine, Flavour::Machine,
        Flavour::Electro, Flavour::Electro, Flavour::Electro,
        Flavour::Acoustic, Flavour::Acoustic, Flavour::Acoustic,
        Flavour::Dub, Flavour::Dub,
        Flavour::Industrial, Flavour::Glitch
    };
    return table[(size_t) (rng.next() % 13u)];
}

inline float widthAt (float w)
{
    return w < 0.5f ? 0.4f + 1.2f * w : 1.0f + 1.8f * (w - 0.5f);
}

inline bool isNoWiden (Key k)
{
    switch (k)
    {
        case Key::Vol:
        case Key::Drive:
        case Key::FDrive:
        case Key::Reso:
        case Key::Pan:
        case Key::Rate:
        case Key::VelAmt:
        case Key::VelVol:
        case Key::LfoDepth:
        case Key::Attack:
            return true;
        default:
            return false;
    }
}

inline int wildMenuSize (Key k)
{
    switch (k)
    {
        case Key::Wave:
        case Key::FmWave:
        case Key::M1Wave:
        case Key::M2Wave: return 6;
        case Key::TWave: return 14;
        case Key::FType: return 8;
        case Key::FmMode: return 2;
        default: return 0;
    }
}

inline int drawAt (Key k, const Spec& spec, Rng& rng, float w)
{
    if (spec.kind == 1)
    {
        int lo = spec.lo;
        int hi = spec.hi;
        if (! isNoWiden (k))
        {
            const float c = 0.5f * (float) (lo + hi);
            const float h = 0.5f * (float) (hi - lo) * widthAt (w);
            lo = std::max (0, std::min (127, (int) std::lround (c - h)));
            hi = std::max (0, std::min (127, (int) std::lround (c + h)));
            if (lo > hi)
                std::swap (lo, hi);
        }
        return rng.range (lo, hi);
    }

    if (spec.kind == 2 && spec.count > 0)
    {
        const int menu = wildMenuSize (k);
        if (menu > 0 && w > 0.65f && rng.chance ((w - 0.65f) * 1.7f))
            return rng.range (0, menu - 1);

        if (w < 0.35f)
        {
            // "Usual" picks: the most frequent choices of the weighted list.
            int best = 0;
            int counts[8] = {};
            for (uint8_t i = 0; i < spec.count; ++i)
            {
                int match = 0;
                for (uint8_t j = 0; j < spec.count; ++j)
                    if (spec.picks[j] == spec.picks[i])
                        ++match;
                counts[i] = match;
                best = std::max (best, match);
            }
            std::array<uint8_t, 8> usual {};
            int n = 0;
            for (uint8_t i = 0; i < spec.count; ++i)
                if (counts[i] == best)
                    usual[(size_t) n++] = spec.picks[i];
            if (n > 0)
                return (int) usual[(size_t) rng.range (0, n - 1)];
        }
        return (int) spec.picks[(size_t) rng.range (0, (int) spec.count - 1)];
    }

    return -1;
}

inline int clampRange (int v, int lo, int hi)
{
    return std::max (lo, std::min (hi, v));
}

inline int lfoTargetFor (int voice, Archetype a, Rng& rng)
{
    // Targets that musically make sense for the instrument (engine parameter ids).
    int candidates[6] = {};
    int n = 0;
    candidates[n++] = 37 + voice; // filter frequency
    if (voice < 3)
    {
        candidates[n++] = 8 + 2 * voice; // coarse
        candidates[n++] = 50 + 2 * voice; // amp decay
        candidates[n++] = 74 + voice; // pitch mod amount
        candidates[n++] = 82 + 2 * voice; // FM amount
    }
    else if (voice == 3)
    {
        candidates[n++] = 14; // snare coarse
        candidates[n++] = 56; // decay
        candidates[n++] = 77; // pitch mod amount
        candidates[n++] = 28; // noise mix
    }
    else if (voice == 4)
    {
        candidates[n++] = 16; // cymbal coarse
        candidates[n++] = 58; // decay
        candidates[n++] = 29; // mod osc 1 freq
        candidates[n++] = 31; // mod osc 1 gain
    }
    else
    {
        candidates[n++] = 18; // hat coarse
        candidates[n++] = 60; // decay closed
        candidates[n++] = 33; // mod osc 1 freq
        candidates[n++] = 35; // mod osc 1 gain
    }
    juce::ignoreUnused (a);
    return candidates[rng.range (0, n - 1)];
}

inline void generateVoice (int voice, Rng& rng, float wildness,
                           std::array<int, (size_t) Key::Count>& values)
{
    Archetype a = Archetype::Perc;
    switch (voice)
    {
        case 0: a = Archetype::Kick; break;
        case 1: a = Archetype::Tom; break;
        case 2: a = Archetype::Perc; break;
        case 3: a = rng.chance (0.25f + wildness * 0.15f) ? Archetype::Clap : Archetype::Snare; break;
        case 4: a = Archetype::Cymbal; break;
        default: a = Archetype::Hat; break;
    }

    const Flavour flavour = pickFlavour (rng);
    const Lean lean = leanFor (flavour);
    const float w = wildness;

    Recipe recipe;
    setBaseRecipe (recipe, a);
    applyFlavour (recipe, a, flavour);

    values.fill (0);
    std::array<bool, (size_t) Key::Count> has {};
    has.fill (false);

    for (size_t i = 0; i < (size_t) Key::Count; ++i)
    {
        const auto k = (Key) i;
        if (paramOfKey (voice, k) < 0 || recipe[k].kind == 0)
            continue;
        const int v = drawAt (k, recipe[k], rng, w);
        if (v >= 0)
        {
            values[i] = v;
            has[i] = true;
        }
    }

    auto hasKey = [&has] (Key k) { return has[(size_t) k]; };
    auto get = [&values] (Key k) { return values[(size_t) k]; };
    auto set = [&values, &has] (Key k, int v)
    {
        values[(size_t) k] = v;
        has[(size_t) k] = true;
    };

    // Defaults for anything a recipe leaves open.
    if (! hasKey (Key::Attack)) set (Key::Attack, 0);
    if (! hasKey (Key::Fine)) set (Key::Fine, rng.range (56, 70));
    if (! hasKey (Key::Pwm)) set (Key::Pwm, rng.range (0, 90));
    if (! hasKey (Key::Repeat)) set (Key::Repeat, 0);
    if (! hasKey (Key::FDrive)) set (Key::FDrive, rng.chance (0.6f * w) ? rng.range (0, 35) : 0);

    // Flavour leanings (from CLATTER's designVoice): decay multiplier, a small
    // extra drive amount, FM scaling and optional rate reduction.
    if (hasKey (Key::Decay))
        set (Key::Decay, (int) std::lround ((double) get (Key::Decay) * (double) lean.decay));
    if (hasKey (Key::DecayOpen))
        set (Key::DecayOpen, (int) std::lround ((double) get (Key::DecayOpen) * (double) lean.decay));
    if (hasKey (Key::Drive))
        set (Key::Drive, (int) std::lround ((double) get (Key::Drive) + (double) lean.drive * (double) rng.unit()));

    const float fmFactor = (lean.fm > 0.0f ? lean.fm : 1.0f) * (0.6f + 0.8f * w);
    for (Key fk : { Key::FmAmt, Key::M1Amt, Key::M2Amt })
        if (hasKey (fk))
            set (fk, (int) std::lround ((double) get (fk) * (double) fmFactor));

    set (Key::Rate, (lean.hasRate && rng.chance (0.8f * w))
                        ? rng.range (lean.rateLo, lean.rateHi)
                        : 127);

    // A moderate, musically placed LFO on some rolls; otherwise fully off.
    const float lfoChance = std::min (0.9f, lean.lfo * (0.3f + 1.4f * w));
    if (rng.chance (lfoChance))
    {
        set (Key::LfoWave, rng.range (0, 7));
        static constexpr int syncChoices[4] = { 4, 6, 8, 10 };
        set (Key::LfoSync, rng.chance (0.6f) ? syncChoices[rng.range (0, 3)] : 0);
        set (Key::LfoRate, rng.range (10, 45));
        set (Key::LfoDepth, rng.range (8, 22));
        set (Key::LfoRetrig, rng.chance (0.6f) ? voice + 1 : 0);
        set (Key::LfoPhase, 0);
        set (Key::LfoTarget, lfoTargetFor (voice, a, rng));
    }
    else
    {
        set (Key::LfoWave, 0);
        set (Key::LfoSync, 0);
        set (Key::LfoRate, 0);
        set (Key::LfoDepth, 0);
        set (Key::LfoRetrig, 0);
        set (Key::LfoPhase, 0);
        set (Key::LfoTarget, 0);
    }

    // Velocity controls volume; no velocity mod routing.
    set (Key::VelVol, 1);
    set (Key::VelAmt, 0);

    // Gentle stereo placement; kick/snare/clap stay centred.
    int panValue = 63;
    if (a == Archetype::Tom)
        panValue = rng.range (56, 70);
    else if (a == Archetype::Perc || a == Archetype::Cymbal)
        panValue = rng.range (48, 78);
    else if (a == Archetype::Hat)
        panValue = rng.range (54, 72);
    set (Key::Pan, panValue);

    // Keep noise voices audible: a closed low-pass over a noise source would
    // swallow the snare/clap (CLATTER's guard).
    if ((a == Archetype::Snare || a == Archetype::Clap) && flavour != Flavour::Dub
        && w < 0.8f && (get (Key::FType) == 0 || get (Key::FType) == 6)
        && get (Key::Cutoff) < 100)
        set (Key::Cutoff, 100);
    if ((get (Key::FType) == 0 || get (Key::FType) == 6) && get (Key::Cutoff) < 35)
        set (Key::Cutoff, 35);
    if (get (Key::FType) == 1 && get (Key::Cutoff) > 118)
        set (Key::Cutoff, 118);

    // Hard length limits per instrument, so no roll rings for seconds.
    int maxDecay = 50;
    switch (a)
    {
        case Archetype::Kick: maxDecay = 50; break;
        case Archetype::Tom: maxDecay = 45; break;
        case Archetype::Perc: maxDecay = 26; break;
        case Archetype::Snare: maxDecay = 36; break;
        case Archetype::Clap: maxDecay = 30; break;
        case Archetype::Hat: maxDecay = 9; break;
        case Archetype::Cymbal: maxDecay = 85; break;
    }
    set (Key::Decay, clampRange (get (Key::Decay), 1, maxDecay));
    if (hasKey (Key::DecayOpen))
        set (Key::DecayOpen, clampRange (get (Key::DecayOpen), 5, 42));

    // Loudness guards: moderate volumes per instrument, capped drive,
    // resonance, FM depth and transient levels. Volume is a linear gain.
    struct VolRange { int lo, hi; };
    static constexpr VolRange safeVol[7] = {
        { 94, 108 }, // Kick
        { 84, 98 },  // Tom
        { 78, 92 },  // Perc
        { 86, 100 }, // Snare
        { 86, 100 }, // Clap
        { 72, 88 },  // Hat
        { 64, 82 },  // Cymbal
    };
    int volume = rng.range (safeVol[(size_t) a].lo, safeVol[(size_t) a].hi);
    const int decayForVol = get (Key::Decay);
    if (decayForVol > 28 && a != Archetype::Cymbal)
        volume -= std::min (10, (decayForVol - 28) / 3);
    set (Key::Vol, clampRange (volume, 40, 110));
    set (Key::Drive, clampRange (get (Key::Drive), 0, 55));
    set (Key::FDrive, clampRange (get (Key::FDrive), 0, 45));
    set (Key::Reso, clampRange (get (Key::Reso), 0, 70));
    set (Key::FmAmt, clampRange (get (Key::FmAmt), 0, 90));
    set (Key::M1Amt, clampRange (get (Key::M1Amt), 0, 115));
    set (Key::M2Amt, clampRange (get (Key::M2Amt), 0, 115));
    set (Key::TVol, clampRange (get (Key::TVol), 0, 90));
    set (Key::Attack, clampRange (get (Key::Attack), 0, 20));
    set (Key::Cutoff, clampRange (get (Key::Cutoff), 0, 127));
    set (Key::Coarse, clampRange (get (Key::Coarse), 0, 127));
    set (Key::Fine, clampRange (get (Key::Fine), 0, 127));
    set (Key::Pan, clampRange (get (Key::Pan), 0, 127));
    set (Key::NoiseFreq, clampRange (get (Key::NoiseFreq), 0, 127));
    set (Key::NoiseMix, clampRange (get (Key::NoiseMix), 0, 127));
}

inline int offsetForParam (int index)
{
    if (index < 0 || index > 320)
        return 0;
    static const std::array<int8_t, 321> offsets = []()
    {
        std::array<int8_t, 321> table {};
        for (const auto& def : mockParams())
            if (def.index >= 0 && def.index < (int) table.size())
                table[(size_t) def.index] = (int8_t) (def.kind == 1 ? def.offset : 0);
        return table;
    }();
    return (int) offsets[(size_t) index];
}
} // namespace randomkit

inline void randomizeVoices (juce::AudioProcessorValueTreeState& apvts, uint32_t seed)
{
    using namespace randomkit;

    // Respect the RANDOM card's Selected Voices switches: roll only the
    // selected voices. All six OFF means no voice is randomized.
    uint8_t voiceMask = 0;
    for (int i = 0; i < 6; ++i)
        if (const auto* v = apvts.getRawParameterValue ("morphVoice" + juce::String (i + 1)))
            if (v->load() > 0.5f)
                voiceMask |= (uint8_t) (1u << i);

    Rng rng (seed);
    const float wildness = 0.25f + rng.unit() * 0.45f; // 0.25 .. 0.70

    for (int voice = 0; voice < 6; ++voice)
    {
        if ((voiceMask & (1u << voice)) == 0)
            continue;

        std::array<int, (size_t) Key::Count> values {};
        generateVoice (voice, rng, wildness, values);

        for (size_t i = 0; i < (size_t) Key::Count; ++i)
        {
            const auto k = (Key) i;
            const int index = paramOfKey (voice, k);
            if (index < 0)
                continue;
            auto* param = apvts.getParameter ("p" + juce::String (index));
            if (param == nullptr)
                continue;
            const int stored = values[i] - offsetForParam (index);
            const float target = param->convertTo0to1 ((float) stored);
            if (std::abs (param->getValue() - target) > 1e-6f)
                param->setValueNotifyingHost (target);
        }
    }

    // The random sound is the new base (kit A) for morph: clear Master and
    // per-voice amounts too.
    if (auto* morph = apvts.getParameter ("morph"))
        morph->setValueNotifyingHost (morph->convertTo0to1 (0.0f));
    for (int i = 1; i <= 6; ++i)
        if (auto* v = apvts.getParameter ("voiceMorph" + juce::String (i)))
            v->setValueNotifyingHost (v->convertTo0to1 (0.0f));
}
} // namespace schlag

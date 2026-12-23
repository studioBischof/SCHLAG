#pragma once

// Oscillator waveform choice parameters extended with user-sample slots.
// Values 0..5 are the stock waveforms (Sin, Tri, Saw, Rec, Noi, PWM);
// values 6..6+247 index the engine's user-sample ROM (OSC_SAMPLE_START = 6).

namespace schlag
{
inline constexpr int kOscWaveStockCount = 6;
inline constexpr int kOscWaveSampleSlots = 248;
inline constexpr int kOscWaveMaxValue = kOscWaveStockCount + kOscWaveSampleSlots - 1;

inline bool isOscWaveParamIndex (int index)
{
    switch (index)
    {
        case 1:  // Drum 1 Osc Wave
        case 2:  // Drum 2 Osc Wave
        case 3:  // Drum 3 Osc Wave
        case 4:  // Snare Osc Wave
        case 6:  // Cymbal Osc Wave
        case 7:  // Hihat Osc Wave
        case 20: // Drum 1 FM Wave (mod osc)
        case 21: // Drum 2 FM Wave
        case 22: // Drum 3 FM Wave
        case 23: // Cymbal Mod Osc 1 Wave
        case 24: // Cymbal Mod Osc 2 Wave
        case 25: // Hihat Mod Osc 1 Wave
        case 26: // Hihat Mod Osc 2 Wave
            return true;
        default:
            return false;
    }
}
} // namespace schlag

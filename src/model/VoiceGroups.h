#pragma once

// Voice copy/paste groups: the six sound voice parameter groups from the LXR-02
// parameter table (LXR-02 src/param_table.rs, group column, table order).
// Drum 1-3 share one kind (copy between the drum voices); Snare, Cymbal and
// Hihat each form their own kind.

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace schlag
{
inline int voiceKind (int voice)
{
    if (voice >= 0 && voice <= 2)
        return 0; // Drum 1..3
    switch (voice)
    {
        case 3: return 1; // Snare
        case 4: return 2; // Cymbal
        case 5: return 3; // Hihat
        default: return -1;
    }
}

inline bool sameVoiceKind (int a, int b)
{
    const int ka = voiceKind (a);
    return ka >= 0 && ka == voiceKind (b);
}

inline const std::vector<int>& voiceGroupParams (int voice)
{
    static const std::vector<int> drum1 = {
        1, 8, 9, 20, 37, 43, 49, 50, 62, 70, 74, 78, 82, 83, 88, 94, 102, 108,
        115, 121, 128, 134, 137, 143, 149, 155, 161, 167, 173, 179, 185, 191,
        197, 203, 209, 215, 228
    };
    static const std::vector<int> drum2 = {
        2, 10, 11, 21, 38, 44, 51, 52, 63, 71, 75, 79, 84, 85, 89, 95, 103, 109,
        116, 122, 129, 135, 138, 144, 150, 156, 162, 168, 174, 180, 186, 192,
        198, 204, 210, 216, 229
    };
    static const std::vector<int> drum3 = {
        3, 12, 13, 22, 39, 45, 53, 54, 64, 72, 76, 80, 86, 87, 90, 96, 104, 110,
        117, 123, 130, 136, 139, 145, 151, 157, 163, 169, 175, 181, 187, 193,
        199, 205, 211, 217, 230
    };
    static const std::vector<int> snare = {
        4, 14, 15, 27, 28, 40, 46, 55, 56, 65, 68, 73, 77, 81, 91, 99, 105, 111,
        118, 124, 131, 140, 146, 152, 158, 164, 170, 176, 182, 188, 194, 200,
        206, 212, 218, 231
    };
    static const std::vector<int> cymbal = {
        6, 16, 17, 23, 24, 29, 30, 31, 32, 41, 47, 57, 58, 66, 69, 92, 100, 106,
        112, 119, 125, 132, 141, 147, 153, 159, 165, 171, 177, 183, 189, 195,
        201, 207, 213, 219, 232
    };
    static const std::vector<int> hihat = {
        7, 18, 19, 25, 26, 33, 34, 35, 36, 42, 48, 59, 60, 61, 67, 93, 101, 107,
        113, 120, 126, 133, 142, 148, 154, 160, 166, 172, 178, 184, 190, 196,
        202, 208, 214, 220, 233
    };
    static const std::vector<int> none;

    switch (voice)
    {
        case 0: return drum1;
        case 1: return drum2;
        case 2: return drum3;
        case 3: return snare;
        case 4: return cymbal;
        case 5: return hihat;
        default: return none;
    }
}

// Parameter index -> voice 0..5 (Drum1..Hihat), or -1 when the parameter does
// not belong to any sound voice group. Built once from the six group lists.
inline int voiceOfParam (int index)
{
    static const std::array<int8_t, 256> table = []()
    {
        std::array<int8_t, 256> t {};
        t.fill (-1);
        for (int voice = 0; voice < 6; ++voice)
            for (int paramIndex : voiceGroupParams (voice))
                if (paramIndex >= 0 && paramIndex < 256)
                    t[(size_t) paramIndex] = (int8_t) voice;
        return t;
    }();
    if (index < 0 || index >= 256)
        return -1;
    return (int) table[(size_t) index];
}
} // namespace schlag

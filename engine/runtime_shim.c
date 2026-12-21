// Compiler runtime helpers for the zig-compiled (clang, x86_64-windows-msvc) LXR engine.
//
// The firmware's reverb, delay and FX buffers store audio as __fp16. Clang lowers the
// half <-> float conversions to calls of __extendhfsf2 / __truncsfhf2, and for this
// target it passes and returns half values in the low 16 bits of xmm0. These definitions
// therefore use _Float16 as parameter / return type (clang does not allow __fp16 as a
// parameter or return type here) so the calling convention matches the generated call
// sites (pinsrw xmm0 / pextrw xmm0).
//
// This file has to be compiled by the same zig cc toolchain as the engine sources; MSVC
// cl does not support _Float16.
//
// The bit conversions are implemented by hand (IEEE 754 binary16, round to nearest even)
// so the bodies never convert halves themselves and cannot recurse into these helpers.

#include <stdint.h>
#include <string.h>

int _fltused = 1;

static float bitsToFloat (uint32_t bits)
{
    float f;
    memcpy (&f, &bits, sizeof f);
    return f;
}

static uint32_t floatToBits (float f)
{
    uint32_t u;
    memcpy (&u, &f, sizeof u);
    return u;
}

float __extendhfsf2 (_Float16 h)
{
    uint16_t in;
    memcpy (&in, &h, sizeof in);

    const uint32_t sign = (uint32_t) (in & 0x8000u) << 16;
    const uint32_t exp = (in >> 10) & 0x1Fu;
    uint32_t mant = in & 0x3FFu;
    uint32_t bits;

    if (exp == 0)
    {
        if (mant == 0)
        {
            bits = sign;
        }
        else
        {
            int e = 113;
            while ((mant & 0x400u) == 0)
            {
                mant <<= 1;
                --e;
            }
            mant &= 0x3FFu;
            bits = sign | ((uint32_t) e << 23) | (mant << 13);
        }
    }
    else if (exp == 31)
    {
        bits = sign | 0x7F800000u | (mant << 13); // inf / nan
    }
    else
    {
        bits = sign | ((exp + 112u) << 23) | (mant << 13);
    }
    return bitsToFloat (bits);
}

_Float16 __truncsfhf2 (float f)
{
    const uint32_t bits = floatToBits (f);
    const uint32_t sign = (bits >> 16) & 0x8000u;
    const uint32_t exp = (bits >> 23) & 0xFFu;
    const uint32_t mant = bits & 0x7FFFFFu;
    uint16_t out;

    if (exp == 0xFFu)
    {
        out = (uint16_t) (sign | 0x7C00u | (mant ? (0x200u | (mant >> 13)) : 0u));
    }
    else
    {
        int e = (int) exp - 112;
        if (e >= 31)
        {
            out = (uint16_t) (sign | 0x7C00u);
        }
        else if (e <= 0)
        {
            if (e < -10)
            {
                out = (uint16_t) sign;
            }
            else
            {
                const uint32_t full = mant | 0x800000u;
                const int shift = 14 - e;
                uint32_t m = full >> shift;
                const uint32_t rem = full & ((1u << shift) - 1u);
                const uint32_t half = 1u << (shift - 1);
                if (rem > half || (rem == half && (m & 1u) != 0))
                    ++m;
                out = (uint16_t) (sign | m);
            }
        }
        else
        {
            uint32_t m = mant >> 13;
            const uint32_t rem = mant & 0x1FFFu;
            if (rem > 0x1000u || (rem == 0x1000u && (m & 1u) != 0))
            {
                ++m;
                if (m == 0x400u)
                {
                    m = 0;
                    ++e;
                    if (e >= 31)
                    {
                        out = (uint16_t) (sign | 0x7C00u);
                        goto done;
                    }
                }
            }
            out = (uint16_t) (sign | ((uint32_t) e << 10) | m);
        }
    }

done:
    {
        _Float16 res;
        memcpy (&res, &out, sizeof res);
        return res;
    }
}

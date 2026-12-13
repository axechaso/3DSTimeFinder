/*
 * This file is part of 3DSTimeFinder
 * Copyright (C) 2019-2024 by Admiral_Fish
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 3
 * of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301, USA.
 */

#include "MT.hpp"
#include <Core/RNG/SIMD.hpp>
#include <algorithm>

namespace
{
    u32 temperHighBits(u32 value)
    {
        value ^= value >> 11;
        value ^= (value << 7) & 0x9D2C5680;
        value ^= (value << 15) & 0xEFC60000;
        return value;
    }

    bool isPerfectIV(u32 value)
    {
        // MT's final right shift cannot affect the highest five bits.
        return (temperHighBits(value) >> 27) == 31;
    }
}

MT::MT(u32 seed, u32 frames)
{
    initialize(seed);
    advanceFrames(frames);
}

void MT::initialize(u32 seed)
{
    mt[0] = seed;

    for (index = 1; index < 624; index++)
    {
        seed = 0x6C078965 * (seed ^ (seed >> 30)) + index;
        mt[index] = seed;
    }
}

void MT::advanceFrames(u32 frames)
{
    u64 remaining = static_cast<u64>(frames) + index;
    while (remaining >= 624)
    {
        shuffle();
        remaining -= 624;
    }
    index = remaining;
}

u32 MT::next()
{
    if (index == 624)
    {
        index = 0;
        shuffle();
    }

    u32 y = temperHighBits(mt[index++]);
    return y ^ (y >> 18);
}

bool MT::containsPerfectIVs(u64 offset, u64 count, const std::atomic_bool &cancelled)
{
    // Skip whole blocks with cancellation checks even when the starting frame is large.
    while (offset >= static_cast<u64>(624 - index))
    {
        if (cancelled.load(std::memory_order_relaxed))
        {
            return false;
        }
        offset -= 624 - index;
        shuffle();
        index = 0;
    }
    index += static_cast<u16>(offset);

    int suffix = 0;
    while (count != 0 && !cancelled.load(std::memory_order_relaxed))
    {
        const int begin = index;
        const int end = begin + static_cast<int>(std::min<u64>(count, 624 - begin));
        count -= end - begin;

        // A run crossing a block boundary starts in the previous block's suffix.
        for (int i = begin; suffix != 0 && i < end && isPerfectIV(mt[i]); i++)
        {
            if (++suffix == 6)
            {
                return true;
            }
        }

        // Every six-word window inside this block contains one sampled word.
        for (int i = begin + 5; i < end; i += 6)
        {
            if (!isPerfectIV(mt[i]))
            {
                continue;
            }

            int first = i;
            while (first > i - 5 && isPerfectIV(mt[first - 1]))
            {
                --first;
            }
            int last = i + 1;
            while (last - first < 6 && last < end && isPerfectIV(mt[last]))
            {
                ++last;
            }
            if (last - first == 6)
            {
                return true;
            }
        }

        index = static_cast<u16>(end);
        if (count != 0)
        {
            suffix = 0;
            while (suffix < 5 && end - suffix > begin && isPerfectIV(mt[end - suffix - 1]))
            {
                ++suffix;
            }
            shuffle();
            index = 0;
        }
    }

    return false;
}

void MT::shuffle()
{
    vuint32x4 upperMask = v32x4_set(0x80000000);
    vuint32x4 lowerMask = v32x4_set(0x7fffffff);
    vuint32x4 matrix = v32x4_set(0x9908b0df);
    vuint32x4 one = v32x4_set(1);

    for (int i = 0; i < 224; i += 4)
    {
        vuint32x4 m0 = v32x4_load(&mt[i]);
        vuint32x4 m1 = v32x4_load(&mt[i + 1]);
        vuint32x4 m2 = v32x4_load(&mt[i + 397]);

        vuint32x4 y = v32x4_or(v32x4_and(m0, upperMask), v32x4_and(m1, lowerMask));
        vuint32x4 y1 = v32x4_shr<1>(y);
        vuint32x4 mag01 = v32x4_and(v32x4_cmpeq(v32x4_and(y, one), one), matrix);

        v32x4_store(&mt[i], v32x4_xor(v32x4_xor(y1, mag01), m2));
    }

    vuint32x4 last = v32x4_insert<3>(v32x4_load(&mt[621]), mt[0]);
    {
        vuint32x4 m0 = v32x4_load(&mt[224]);
        vuint32x4 m1 = v32x4_load(&mt[225]);

        vuint32x4 y = v32x4_or(v32x4_and(m0, upperMask), v32x4_and(m1, lowerMask));
        vuint32x4 y1 = v32x4_shr<1>(y);
        vuint32x4 mag01 = v32x4_and(v32x4_cmpeq(v32x4_and(y, one), one), matrix);

        v32x4_store(&mt[224], v32x4_xor(v32x4_xor(y1, mag01), last));
    }

    for (int i = 228; i < 620; i += 4)
    {
        vuint32x4 m0 = v32x4_load(&mt[i]);
        vuint32x4 m1 = v32x4_load(&mt[i + 1]);
        vuint32x4 m2 = v32x4_load(&mt[i - 227]);

        vuint32x4 y = v32x4_or(v32x4_and(m0, upperMask), v32x4_and(m1, lowerMask));
        vuint32x4 y1 = v32x4_shr<1>(y);
        vuint32x4 mag01 = v32x4_and(v32x4_cmpeq(v32x4_and(y, one), one), matrix);

        v32x4_store(&mt[i], v32x4_xor(v32x4_xor(y1, mag01), m2));
    }

    {
        vuint32x4 m0 = v32x4_load(&mt[620]);
        vuint32x4 m2 = v32x4_load(&mt[393]);

        vuint32x4 y = v32x4_or(v32x4_and(m0, upperMask), v32x4_and(last, lowerMask));
        vuint32x4 y1 = v32x4_shr<1>(y);
        vuint32x4 mag01 = v32x4_and(v32x4_cmpeq(v32x4_and(y, one), one), matrix);

        v32x4_store(&mt[620], v32x4_xor(v32x4_xor(y1, mag01), m2));
    }
}

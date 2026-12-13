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

#include "StationarySearcher6.hpp"
#include <Core/Parents/StationaryResult.hpp>
#include <Core/RNG/MT.hpp>
#include <Core/RNG/RNGList.hpp>
#include <Core/Util/SearchRange.hpp>
#include <Core/Util/SearchResults.hpp>

StationarySearcher6::StationarySearcher6(u32 startSeed, u32 endSeed, u32 startFrame, u32 endFrame, bool ivCount, u8 ability,
                                         u8 synchNature, u8 gender, bool alwaysSynch, bool shinyLocked, const Profile6 &profile,
                                         const StationaryFilter &filter) :
    profile(profile),
    filter(filter),
    startSeed(startSeed),
    endSeed(endSeed),
    startFrame(startFrame),
    endFrame(endFrame),
    ivCount(ivCount ? 3 : 0),
    ability(ability),
    synchNature(synchNature),
    pidCount(profile.getShinyCharm() ? 3 : 1),
    gender(gender),
    alwaysSynch(alwaysSynch),
    shinyLocked(shinyLocked)
{
}

void StationarySearcher6::startSearch(int threads)
{
    SearchRange::run<1>(startSeed, endSeed, threads, [this](u64 first, u64 last) { search(first, last); });
}

void StationarySearcher6::cancelSearch()
{
    cancelled = true;
}

u64 StationarySearcher6::getProgress() const
{
    return progress;
}

u64 StationarySearcher6::getMaxProgress() const
{
    return startSeed <= endSeed ? static_cast<u64>(endSeed) - startSeed + 1 : 0;
}

std::vector<StationaryResult> StationarySearcher6::getResults()
{
    std::lock_guard<std::mutex> lock(mutex);
    auto data = std::move(results);
    return data;
}

void StationarySearcher6::search(u64 firstSeed, u64 lastSeed)
{
    SearchResults<StationaryResult> pending(results, mutex);
    u16 trainerXor = profile.getTrainerXor();

    for (u64 seed = firstSeed; seed <= lastSeed && !cancelled; seed++)
    {
        const u32 initialSeed = static_cast<u32>(seed);
        MT mt(initialSeed, startFrame);
        RNGList<u32, MT, 128> rngList(mt);

        for (u64 frame = startFrame; frame <= endFrame; frame++, rngList.advanceState())
        {
            if (frame % 1024 == 0 && cancelled)
            {
                pending.flush();
                return;
            }

            StationaryResult result(initialSeed, trainerXor);

            if (!alwaysSynch)
            {
                rngList.advanceFrames(60);
            }

            result.setEC(rngList.getValue());

            for (u8 i = 0; i < pidCount; i++)
            {
                result.setPID(rngList.getValue());
                if (result.getShiny())
                {
                    if (shinyLocked)
                    {
                        result.setPID(result.getPID() ^ 0x10000000);
                    }
                    break;
                }
                // Handle eventually ???
                /*else if (IsForcedShiny)
                {
                    rt.Shiny = true;
                    rt.PID = (uint)((((TSV << 4) ^ (rt.PID & 0xFFFF)) << 16) + (rt.PID & 0xFFFF)); // Not accurate
                }*/
            }

            if (!filter.compareShiny(result))
            {
                continue;
            }

            std::array<u8, 6> ivs { 255, 255, 255, 255, 255, 255 };
            for (u8 i = 0; i < ivCount;)
            {
                u8 tmp = static_cast<u64>(rngList.getValue()) * 6 >> 32;
                if (ivs[tmp] == 255)
                {
                    ivs[tmp] = 31;
                    i++;
                }
            }

            for (auto &iv : ivs)
            {
                if (iv == 255)
                {
                    iv = rngList.getValue() >> 27;
                }
            }
            if (!filter.compareIVs(ivs))
            {
                continue;
            }
            result.setIVs(ivs);
            result.calcHiddenPower();

            result.setAbility(ability != 255 ? ability : rngList.getValue() >> 31);

            result.setNature(alwaysSynch ? synchNature : static_cast<u64>(rngList.getValue()) * 25 >> 32);

            result.setGender((gender > 0 && gender < 254) ? (static_cast<u64>(rngList.getValue()) * 252 >> 32 < (gender - 1)) : gender);

            if (filter.compareTraits(result))
            {
                result.setFrame(static_cast<u32>(frame));

                pending.add(result);
            }
        }
        pending.flush();
        progress++;
    }
}

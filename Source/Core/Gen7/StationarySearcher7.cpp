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

#include "StationarySearcher7.hpp"
#include <Core/Parents/StationaryResult.hpp>
#include <Core/RNG/RNGList.hpp>
#include <Core/RNG/SFMT.hpp>
#include <Core/Util/Utility.hpp>
#include <Core/Util/SearchRange.hpp>
#include <Core/Util/SearchResults.hpp>

StationarySearcher7::StationarySearcher7(const DateTime &startTime, const DateTime &endTime, u32 startFrame, u32 endFrame, bool ivCount,
                                         u8 ability, u8 synchNature, u8 gender, bool alwaysSynch, bool shinyLocked, const Profile7 &profile,
                                         const StationaryFilter &filter) :
    profile(profile),
    filter(filter),
    startTime(startTime),
    endTime(endTime),
    startFrame(startFrame),
    endFrame(endFrame),
    ivCount(ivCount ? 3 : 0),
    ability(ability),
    synchNature(synchNature),
    pidCount(profile.getShinyCharm() ? 3 : 1),
    gender(gender),
    alwaysSynch(alwaysSynch),
    shinyLocked(shinyLocked),
    progress(0),
    searching(false)
{
}

void StationarySearcher7::startSearch(int threads)
{
    searching = true;

    u64 epochStart = Utility::getCitraTime(startTime, profile.getOffset());
    u64 epochEnd = Utility::getCitraTime(endTime, profile.getOffset());

    SearchRange::run(epochStart, epochEnd, threads, [this](u64 first, u64 last) { search(first, last); });
}

void StationarySearcher7::cancelSearch()
{
    searching = false;
}

int StationarySearcher7::getProgress() const
{
    return progress;
}

int StationarySearcher7::getMaxProgress() const
{
    auto val = static_cast<int>(
        (Utility::getCitraTime(endTime, profile.getOffset()) - Utility::getCitraTime(startTime, profile.getOffset())) / 1000);
    return val + 1;
}

std::vector<StationaryResult> StationarySearcher7::getResults()
{
    std::lock_guard<std::mutex> lock(mutex);
    auto data = std::move(results);
    return data;
}

void StationarySearcher7::search(u64 epochStart, u64 epochEnd)
{
    SearchResults<StationaryResult> pending(results, mutex);
    u32 tick = profile.getTick();
    u32 offset = profile.getOffset();
    u16 trainerXor = profile.getTrainerXor();

    // EC and the first PID precede the IVs. Each additional PID can move them one word.
    constexpr u32 firstIVOffset = 2;
    const bool prefilter = startFrame <= endFrame && ivCount == 0 && filter.requiresPerfectIVs();

    DateTime target(Utility::getNormalTime(epochStart, offset));
    for (u64 epoch = epochStart; epoch <= epochEnd && searching; epoch += 1000, target.addSeconds(1))
    {
        u32 initialSeed = Utility::calcInitialSeed(tick, epoch);

        SFMT sfmt(initialSeed, startFrame);
        if (prefilter && !sfmt.containsPerfectIVs(firstIVOffset, static_cast<u64>(endFrame) - startFrame + pidCount, searching))
        {
            if (!searching)
            {
                break;
            }
            progress++;
            continue;
        }

        RNGList<u64, SFMT, 64> rngList(sfmt);

        for (u64 frame = startFrame; frame <= endFrame; frame++, rngList.advanceState())
        {
            StationaryResult result(initialSeed, trainerXor);

            // TODO
            /*
            //Synchronize
            if (alwaysSynch)
                result.setSynch(true);
            else
            {
                rt.Synchronize = blink_process();
                Advance(60);
            }*/

            result.setEC(rngList.getValue() & 0xffffffff);

            for (u8 i = 0; i < pidCount; i++)
            {
                result.setPID(rngList.getValue() & 0xffffffff);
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
                u8 tmp = rngList.getValue() % 6;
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
                    iv = rngList.getValue() & 0x1f;
                }
            }
            if (!filter.compareIVs(ivs))
            {
                continue;
            }
            result.setIVs(ivs);
            result.calcHiddenPower();

            result.setAbility(ability != 255 ? ability : rngList.getValue() & 1);

            result.setNature(alwaysSynch ? synchNature : rngList.getValue() % 25);

            result.setGender((gender > 0 && gender < 254) ? (rngList.getValue() % 252 < (gender - 1)) : gender);

            if (filter.compareTraits(result))
            {
                result.setTarget(target);
                result.setFrame(static_cast<u32>(frame));

                pending.add(result);
            }
        }
        pending.flush();
        progress++;
    }
}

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

#include "EventSearcher6.hpp"
#include <Core/Parents/EventResult.hpp>
#include <Core/RNG/MT.hpp>
#include <Core/RNG/RNGList.hpp>
#include <Core/Util/Game.hpp>
#include <Core/Util/PIDType.hpp>
#include <Core/Util/SearchRange.hpp>
#include <Core/Util/SearchResults.hpp>

EventSearcher6::EventSearcher6(u32 startSeed, u32 endSeed, u32 startFrame, u32 endFrame, u8 ivCount, PIDType pidType,
                               const Profile6 &profile, const EventFilter &filter) :
    profile(profile),
    filter(filter),
    startSeed(startSeed),
    endSeed(endSeed),
    startFrame(startFrame),
    endFrame(endFrame),
    ivCount(ivCount),
    pidType(pidType)
{
}

void EventSearcher6::setLocks(bool abilityLocked, u8 ability, bool natureLocked, u8 nature, bool genderLocked, u8 gender)
{
    this->abilityLocked = abilityLocked;
    this->ability = ability;
    this->natureLocked = natureLocked;
    this->nature = nature;
    this->genderLocked = genderLocked;
    this->gender = gender;
}

void EventSearcher6::setIDs(bool checkInfo, u16 tid, u16 sid, bool ownID)
{
    this->otherInfo = checkInfo;
    this->tid = tid;
    this->sid = sid;
    this->ownID = ownID;
}

void EventSearcher6::setHidden(u32 pid, u32 ec)
{
    this->pid = pid;
    this->ec = ec;
}

void EventSearcher6::setIVTemplate(const std::array<u8, 6> &ivs)
{
    ivTemplate = ivs;
}

void EventSearcher6::startSearch(int threads)
{
    SearchRange::run<1>(startSeed, endSeed, threads, [this](u64 first, u64 last) { search(first, last); });
}

void EventSearcher6::cancelSearch()
{
    cancelled = true;
}

u64 EventSearcher6::getProgress() const
{
    return progress;
}

u64 EventSearcher6::getMaxProgress() const
{
    return startSeed <= endSeed ? static_cast<u64>(endSeed) - startSeed + 1 : 0;
}

std::vector<EventResult> EventSearcher6::getResults()
{
    std::lock_guard<std::mutex> lock(mutex);
    auto data = std::move(results);
    return data;
}

void EventSearcher6::search(u64 firstSeed, u64 lastSeed)
{
    SearchResults<EventResult> pending(results, mutex);
    u16 trainerXor = ownID ? profile.getTrainerXor() : (tid ^ sid);
    u8 counter = (profile.getVersion() & Game::ORAS) ? 2 : 1;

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

            EventResult result(initialSeed, trainerXor);

            bool matches = true;
            for (u8 j = 0; j < counter; j++)
            {
                const bool finalGift = j + 1 == counter;
                result.setEC(ec > 0 ? ec : rngList.getValue());

                switch (pidType)
                {
                case PIDType::Random:
                    result.setPID(rngList.getValue());
                    break;
                case PIDType::Nonshiny:
                    result.setPID(rngList.getValue());
                    if (result.getShiny())
                    {
                        result.setPID(result.getPID() ^ 0x10000000);
                    }
                    break;
                case PIDType::Shiny:
                    result.setPID(rngList.getValue());
                    if (otherInfo)
                    {
                        result.setPID(((tid ^ sid ^ (result.getPID() & 0xFFFF)) << 16) | (result.getPID() & 0xFFFF));
                    }
                    break;
                case PIDType::Specified:
                    result.setPID(pid);
                    break;
                }

                // ORAS generates a discarded gift first. Its RNG calls still position the final gift.
                if (finalGift && !filter.compareShiny(result))
                {
                    matches = false;
                    break;
                }

                auto ivs = ivTemplate;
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
                if (finalGift)
                {
                    if (!filter.compareIVs(ivs))
                    {
                        matches = false;
                        break;
                    }
                    result.setIVs(ivs);
                }

                result.setAbility(abilityLocked ? ability : (static_cast<u64>(rngList.getValue()) * (ability + 2) >> 32));

                result.setNature(natureLocked ? nature : static_cast<u64>(rngList.getValue()) * 25 >> 32);

                result.setGender(genderLocked ? gender : (static_cast<u64>(rngList.getValue()) * 252 >> 32) < gender);
            }

            if (!matches)
            {
                continue;
            }
            result.calcHiddenPower();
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

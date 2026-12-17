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

#ifndef RESULTFILTER_HPP
#define RESULTFILTER_HPP

#include <Core/Parents/Result.hpp>
#include <Core/Util/Global.hpp>
#include <array>
#include <vector>

class ResultFilter
{
public:
    ResultFilter(const std::array<u8, 6> &minIV, const std::array<u8, 6> &maxIV, const std::vector<bool> &nature,
           const std::vector<bool> &hiddenPower, u8 ability, u8 shiny, u8 gender) :
        minIV(minIV), maxIV(maxIV), nature(nature), hiddenPower(hiddenPower), ability(ability), gender(gender), shiny(shiny)
    {
    }

    bool compareShiny(const Result &result) const
    {
        return shiny == 255 || (shiny & result.getShiny());
    }

    bool compareIVs(const std::array<u8, 6> &ivs) const
    {
        for (u8 i = 0; i < 6; i++)
        {
            if (ivs[i] < minIV[i] || ivs[i] > maxIV[i])
            {
                return false;
            }
        }
        return true;
    }

    bool requiresPerfectIVs() const
    {
        constexpr std::array<u8, 6> perfectIVs { 31, 31, 31, 31, 31, 31 };
        return minIV == perfectIVs && maxIV == perfectIVs;
    }

    bool compareTraits(const Result &result) const
    {
        return (ability == 255 || ability == result.getAbility()) && (gender == 255 || gender == result.getGender())
            && nature[result.getNature()] && hiddenPower[result.getHiddenPower()];
    }

protected:
    std::array<u8, 6> minIV, maxIV;
    std::vector<bool> nature, hiddenPower;
    u8 ability, gender, shiny;
};

#endif // RESULTFILTER_HPP

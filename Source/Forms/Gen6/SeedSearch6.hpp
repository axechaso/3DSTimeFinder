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

#ifndef SEEDSEARCH6_HPP
#define SEEDSEARCH6_HPP

#include <Core/Util/Global.hpp>
#include <Forms/Controls/Filter.hpp>
#include <QLineEdit>
#include <QMessageBox>
#include <QProgressBar>
#include <QRegularExpression>
#include <algorithm>
#include <array>
#include <limits>
#include <optional>

struct SeedRange6
{
    u32 start;
    u32 end;
};

inline std::optional<SeedRange6> readSeedRange6(QWidget *parent, QLineEdit *startBox, QLineEdit *endBox)
{
    static const QRegularExpression hexSeed(R"(\A[0-9A-Fa-f]{1,8}\z)");
    const QString startText = startBox->text();
    const QString endText = endBox->text();
    if (!hexSeed.match(startText).hasMatch() || !hexSeed.match(endText).hasMatch())
    {
        QMessageBox::warning(parent, "Invalid seed range", "Enter 1 to 8 hexadecimal digits for each seed (00000000 to FFFFFFFF).");
        return std::nullopt;
    }

    const u32 start = startText.toUInt(nullptr, 16);
    const u32 end = endText.toUInt(nullptr, 16);
    if (start > end)
    {
        QMessageBox::warning(parent, "Invalid seed range", "End Seed must be greater than or equal to Start Seed.");
        return std::nullopt;
    }
    return SeedRange6 { start, end };
}

inline bool confirmLargeSeedSearch6(QWidget *parent, const SeedRange6 &seeds, u32 frameStart, u32 frameEnd, Filter *filter)
{
    const u64 seedCount = static_cast<u64>(seeds.end) - seeds.start + 1;
    const u64 frameCount = static_cast<u64>(frameEnd) - frameStart + 1;
    constexpr u64 maxRows = std::numeric_limits<int>::max();
    if (seedCount <= maxRows / frameCount)
    {
        return true;
    }

    constexpr std::array<u8, 6> minIVs {};
    constexpr std::array<u8, 6> maxIVs { 31, 31, 31, 31, 31, 31 };
    if (filter->getAbility() != 255 || filter->getShiny() != 255 || filter->getGender() != 255
        || filter->getMinIVs() != minIVs || filter->getMaxIVs() != maxIVs
        || std::ranges::any_of(filter->getNatures(), [](bool allowed) { return !allowed; })
        || std::ranges::any_of(filter->getHiddenPowers(), [](bool allowed) { return !allowed; }))
    {
        return true;
    }

    return QMessageBox::warning(parent, "Large unfiltered search",
                                "This search may produce more results than the table can hold and may run out of memory. "
                                "Continue anyway?",
                                QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel)
        == QMessageBox::Yes;
}

inline void setupSeedProgress6(QProgressBar *bar, u64 totalSeeds)
{
    bar->setRange(0, static_cast<int>(std::min<u64>(totalSeeds, std::numeric_limits<int>::max())));
    bar->setValue(0);
}

inline void updateSeedProgress6(QProgressBar *bar, u64 completedSeeds, u64 totalSeeds)
{
    bar->setValue(static_cast<int>(completedSeeds * bar->maximum() / totalSeeds));
}

#endif // SEEDSEARCH6_HPP

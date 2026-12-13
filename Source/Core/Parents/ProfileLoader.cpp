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

#include "ProfileLoader.hpp"
#include <Core/Gen6/Profile6.hpp>
#include <Core/Gen7/Profile7.hpp>
#include <Core/Util/Game.hpp>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>
#include <sstream>

using json = nlohmann::json;

namespace
{
    std::string path;

    json readJson()
    {
        json j;

        std::ifstream read(path);
        if (read.is_open())
        {
            j = json::parse(read, nullptr, false);
        }

        return j.is_discarded() ? json() : j;
    }

    std::optional<u16> getTrainerXorOverride(const json &j)
    {
        auto tsv = j.find("tsv");
        auto trv = j.find("trv");
        if (tsv == j.end() || trv == j.end() || !tsv->is_number_integer() || !trv->is_number_integer())
        {
            return std::nullopt;
        }

        u64 tsvValue = tsv->get<u64>();
        u64 trvValue = trv->get<u64>();
        if (tsvValue > 4095 || trvValue > 15)
        {
            return std::nullopt;
        }

        return static_cast<u16>((tsvValue << 4) | trvValue);
    }

    void writeTrainerValues(json &j, const Profile &profile)
    {
        if (profile.usesTSVTRV())
        {
            j["tsv"] = profile.getTSV();
            j["trv"] = profile.getTRV();
        }
    }

    void writeJson(const json &j)
    {
        std::ofstream write(path);
        write << j.dump();
        write.close();
    }
}

namespace ProfileLoader
{
    bool init(const std::string &location)
    {
        path = location;

        bool exists = std::filesystem::exists(path);
        if (!exists)
        {
            std::ofstream json(path);
            json << "{}";
            json.close();
        }

        return exists;
    }
}

namespace ProfileLoader6
{
    namespace
    {
        Profile6 getProfile(const json &j)
        {
            std::string name = j["name"].get<std::string>();
            Game version = j["version"].get<Game>();
            u16 tid = j["tid"].get<u16>();
            u16 sid = j["sid"].get<u16>();
            bool shinyCharm = j["charm"].get<bool>();
            return Profile6(name, tid, sid, version, shinyCharm, getTrainerXorOverride(j));
        }

        json getJson(const Profile6 &profile)
        {
            json j;
            j["name"] = profile.getName();
            j["version"] = profile.getVersion();
            j["tid"] = profile.getTID();
            j["sid"] = profile.getSID();
            j["charm"] = profile.getShinyCharm();
            writeTrainerValues(j, profile);
            return j;
        }

        json::iterator findProfile(json &profiles, const Profile6 &profile, std::optional<std::size_t> row)
        {
            if (row)
            {
                if (*row < profiles.size() && getProfile(profiles[*row]) == profile)
                {
                    return profiles.begin() + *row;
                }
                return profiles.end();
            }

            return std::find_if(profiles.begin(), profiles.end(), [&](const json &j) { return getProfile(j) == profile; });
        }
    }

    std::vector<Profile6> getProfiles()
    {
        std::vector<Profile6> profiles;

        json j = readJson();
        const auto &gen6 = j["gen6"];
        std::transform(gen6.begin(), gen6.end(), std::back_inserter(profiles), [](const json &j) { return getProfile(j); });

        return profiles;
    }

    void addProfile(const Profile6 &profile)
    {
        json j = readJson();

        auto &gen6 = j["gen6"];
        json entry = getJson(profile);
        // Older versions require these fields even though seed searches do not use them.
        entry["save"] = "0";
        entry["time"] = "0";
        gen6.emplace_back(std::move(entry));

        writeJson(j);
    }

    bool removeProfile(const Profile6 &remove, std::optional<std::size_t> row)
    {
        json j = readJson();

        auto &gen6 = j["gen6"];
        auto entry = findProfile(gen6, remove, row);
        if (entry == gen6.end())
        {
            return false;
        }

        gen6.erase(entry);
        writeJson(j);
        return true;
    }

    bool updateProfile(const Profile6 &update, const Profile6 &original, std::optional<std::size_t> row)
    {
        json j = readJson();

        auto &gen6 = j["gen6"];
        auto entry = findProfile(gen6, original, row);
        if (entry == gen6.end())
        {
            return false;
        }

        if (update != original)
        {
            entry->erase("tsv");
            entry->erase("trv");
            entry->update(getJson(update));
            writeJson(j);
        }

        return true;
    }
}

namespace ProfileLoader7
{
    namespace
    {
        Profile7 getProfile(const json &j)
        {
            std::string name = j["name"].get<std::string>();
            u32 offset = j["offset"].get<u32>();
            u32 tick = std::stoul(j["tick"].get<std::string>(), nullptr, 16);
            u16 tid = j["tid"].get<u16>();
            u16 sid = j["sid"].get<u16>();
            Game version = j["version"].get<Game>();
            bool shinyCharm = j["charm"].get<bool>();
            return Profile7(name, offset, tick, tid, sid, version, shinyCharm, getTrainerXorOverride(j));
        }

        json getJson(const Profile7 &profile)
        {
            json j;
            j["name"] = profile.getName();
            j["offset"] = profile.getOffset();
            std::stringstream stream;
            stream << std::hex << profile.getTick();
            j["tick"] = stream.str();
            j["version"] = profile.getVersion();
            j["tid"] = profile.getTID();
            j["sid"] = profile.getSID();
            j["charm"] = profile.getShinyCharm();
            writeTrainerValues(j, profile);
            return j;
        }
    }

    std::vector<Profile7> getProfiles()
    {
        std::vector<Profile7> profiles;

        json j = readJson();
        const auto &gen7 = j["gen7"];
        std::transform(gen7.begin(), gen7.end(), std::back_inserter(profiles), [](const json &j) { return getProfile(j); });

        return profiles;
    }

    void addProfile(const Profile7 &profile)
    {
        json j = readJson();

        auto &gen7 = j["gen7"];
        gen7.emplace_back(getJson(profile));

        writeJson(j);
    }

    void removeProfile(const Profile7 &remove)
    {
        json j = readJson();

        auto &gen7 = j["gen7"];
        for (size_t i = 0; i < gen7.size(); i++)
        {
            Profile7 profile = getProfile(gen7[i]);

            if (profile == remove)
            {
                gen7.erase(gen7.begin() + i);

                writeJson(j);
                break;
            }
        }
    }

    void updateProfile(const Profile7 &update, const Profile7 &original)
    {
        json j = readJson();

        auto &gen7 = j["gen7"];
        for (auto &i : gen7)
        {
            Profile7 profile = getProfile(i);

            if (original == profile && original != update)
            {
                i = getJson(update);

                writeJson(j);
                break;
            }
        }
    }
}

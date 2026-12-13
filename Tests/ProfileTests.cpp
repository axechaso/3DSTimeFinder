#include <Core/Gen6/EventSearcher6.hpp>
#include <Core/Gen6/StationarySearcher6.hpp>
#include <Core/Gen7/EventSearcher7.hpp>
#include <Core/Gen7/StationarySearcher7.hpp>
#include <Core/Gen7/WildSearcher7.hpp>
#include <Core/Parents/EventResult.hpp>
#include <Core/Parents/ProfileLoader.hpp>
#include <Core/Parents/StationaryResult.hpp>
#include <Core/Parents/WildResult.hpp>
#include <Core/Util/Game.hpp>
#include <Core/Util/PIDType.hpp>
#include <Core/Util/WildType.hpp>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <type_traits>

namespace
{
    const DateTime date(2020, 1, 2, 3, 4, 5);
    constexpr u32 seed = 0xF9668934;
    const std::array<u8, 6> minIV { 0, 0, 0, 0, 0, 0 };
    const std::array<u8, 6> maxIV { 31, 31, 31, 31, 31, 31 };
    const std::vector<bool> natures(25, true);
    const std::vector<bool> hiddenPowers(16, true);

    void require(bool condition, const std::string &message)
    {
        if (!condition)
        {
            throw std::runtime_error(message);
        }
    }

    struct ProfileFixture
    {
        std::filesystem::path path = std::filesystem::temp_directory_path()
            / ("3DSTimeFinder-profile-test-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".json");

        ~ProfileFixture()
        {
            std::error_code error;
            std::filesystem::remove(path, error);
        }
    };

    void checkProfileStorage()
    {
        const ProfileFixture fixture;
        std::ofstream file(fixture.path);
        file << R"({
            "gen6": [
                {"name":"X","save":"1234","time":"5678","version":1,"tid":12345,"sid":54321,"charm":false},
                {"name":"X","save":"abcd","time":"ef01","version":1,"tid":12345,"sid":54321,"charm":false},
                {"name":"Legacy","version":1,"tid":12345,"sid":54321,"charm":false}
            ],
            "gen7": [
                {"name":"US","offset":55,"tick":"41d9cb9","version":64,"tid":12345,"sid":54321,"charm":true},
                {"name":"Partial","offset":55,"tick":"41d9cb9","version":64,"tid":12345,"sid":54321,"charm":true,"tsv":0},
                {"name":"Invalid","offset":55,"tick":"41d9cb9","version":64,"tid":12345,"sid":54321,"charm":true,"tsv":100,"trv":-1}
            ]
        })";
        file.close();

        const Profile6 original6("X", 12345, 54321, Game::X, false);
        const Profile6 legacy6("Legacy", 12345, 54321, Game::X, false);
        const Profile7 original7("US", 55, 0x41D9CB9, 12345, 54321, Game::UltraSun, true);
        require(ProfileLoader::init(fixture.path.string()), "Legacy profile fixture was not opened");
        require(ProfileLoader6::getProfiles() == std::vector { original6, original6, legacy6 }, "Legacy Gen 6 profiles changed");
        const auto gen7 = ProfileLoader7::getProfiles();
        require(gen7.size() == 3 && gen7.front() == original7, "Legacy Gen 7 profile changed");
        for (const auto &profile : gen7)
        {
            require(!profile.usesTSVTRV() && profile.getTrainerXor() == (12345 ^ 54321), "IDs must be used without a valid TSV/TRV pair");
        }

        const Profile6 shiny6("X", 12345, 54321, Game::X, false, 0xFFFF);
        const Profile7 shiny7("US", 55, 0x41D9CB9, 12345, 54321, Game::UltraSun, true, 0);
        require(ProfileLoader6::updateProfile(shiny6, original6, 1), "Editing the second Gen 6 profile failed");
        require(!ProfileLoader6::updateProfile(shiny6, original6, 1), "Editing an outdated Gen 6 profile succeeded");
        ProfileLoader7::updateProfile(shiny7, original7);

        const auto gen6 = ProfileLoader6::getProfiles();
        require(gen6 == std::vector { original6, shiny6, legacy6 }, "Editing a Gen 6 profile changed a different row");
        const auto &loaded6 = gen6.at(1);
        const auto loaded7 = ProfileLoader7::getProfiles().at(0);
        require(loaded6 == shiny6 && loaded6.getTSV() == 4095 && loaded6.getTRV() == 15, "TSV 4095 / TRV F did not round-trip");
        require(loaded7 == shiny7 && loaded7.getTSV() == 0 && loaded7.getTRV() == 0, "TSV 0 / TRV 0 did not round-trip");
        require(loaded6.getTID() == 12345 && loaded6.getSID() == 54321 && loaded7.getTID() == 12345 && loaded7.getSID() == 54321,
                "TSV/TRV overwrote saved TID/SID");

        require(ProfileLoader6::updateProfile(original6, shiny6, 1) && ProfileLoader6::getProfiles().at(1) == original6,
                "Switching to TID/SID did not clear the TSV/TRV override");
        ProfileLoader6::addProfile(Profile6("New", 12345, 54321, Game::X, false));

        auto readGen6 = [&] {
            std::ifstream saved(fixture.path);
            return nlohmann::json::parse(saved).at("gen6");
        };
        const auto saved = readGen6();
        require(saved[0].at("save") == "1234" && saved[0].at("time") == "5678" && saved[1].at("save") == "abcd"
                    && saved[1].at("time") == "ef01",
                "Editing Gen 6 profiles changed their legacy variables");
        require(saved[3].at("save") == "0" && saved[3].at("time") == "0", "New Gen 6 profile is unreadable in 1.2.0");
        require(ProfileLoader6::removeProfile(original6, 1), "Removing the second Gen 6 profile failed");
        const auto remaining = readGen6();
        require(remaining.size() == 3 && remaining[0] == saved[0] && remaining[1] == saved[2] && remaining[2] == saved[3],
                "Removing a Gen 6 profile changed a different row");
        ProfileLoader7::removeProfile(shiny7);
        require(ProfileLoader7::getProfiles().size() == 2, "Removing a TSV/TRV profile failed");
    }

    template <class Profile>
    auto searchStart()
    {
        if constexpr (std::is_same_v<Profile, Profile6>)
        {
            return seed;
        }
        else
        {
            return date;
        }
    }

    template <class Searcher, class Profile>
    auto runStationary(const Profile &profile, u8 shiny)
    {
        StationaryFilter filter(minIV, maxIV, natures, hiddenPowers, 255, shiny, 255);
        const auto start = searchStart<Profile>();
        Searcher searcher(start, start, 10, 10, false, 0, 0, 127, false, false, profile, filter);
        searcher.startSearch(1);
        return searcher.getResults();
    }

    auto runWild(const Profile7 &profile, u8 shiny)
    {
        WildFilter filter(minIV, maxIV, natures, hiddenPowers, std::vector<bool>(10, true), 255, shiny, 255);
        WildSearcher7 searcher(date, date, 10, 10, false, 0, WildType::Grass, 127, profile, filter);
        searcher.startSearch(1);
        return searcher.getResults();
    }

    template <class Search, class MakeProfile>
    void checkShinySearch(const std::string &name, Search search, MakeProfile makeProfile)
    {
        auto generated = search(makeProfile(12345, 54321, std::nullopt), 255);
        require(generated.size() == 1, name + " did not generate the test frame");
        const u32 pid = generated.front().getPID();
        const u16 pidXor = static_cast<u16>((pid >> 16) ^ pid);
        require(pidXor != (12345 ^ 54321), name + " fixture would be square shiny with the saved IDs");

        auto square = search(makeProfile(12345, 54321, pidXor), 2);
        auto squareWithIds = search(makeProfile(0, pidXor, std::nullopt), 2);
        auto star = search(makeProfile(12345, 54321, pidXor ^ 1), 1);
        auto nonShiny = search(makeProfile(12345, 54321, pidXor ^ 16), 3);
        require(square.size() == 1 && square.front().getShiny() == 2, name + " failed the square filter");
        require(squareWithIds.size() == 1 && square.front().getPID() == squareWithIds.front().getPID(),
                name + " gave different results for equivalent TSV/TRV and TID/SID");
        require(star.size() == 1 && star.front().getShiny() == 1 && star.front().getPID() == pid, name + " failed the star filter");
        require(nonShiny.empty(), name + " accepted a non-shiny result");
    }

    template <class Searcher, class Profile>
    void checkEventSearch(const std::string &name, const Profile &profile)
    {
        constexpr u32 pid = 0xABCD0001;
        constexpr u16 fixedOtXor = 0xABCC;
        EventFilter filter(minIV, maxIV, natures, hiddenPowers, 255, 3, 255);
        auto search = [&](bool ownID, PIDType pidType) {
            const auto start = searchStart<Profile>();
            Searcher searcher(start, start, 10, 10, 0, pidType, profile, filter);
            searcher.setLocks(false, 0, false, 0, false, 127);
            searcher.setIDs(true, 0x1234, 0x1234 ^ fixedOtXor, ownID);
            searcher.setHidden(pid, 0);
            searcher.setIVTemplate({ 255, 255, 255, 255, 255, 255 });
            searcher.startSearch(1);
            return searcher.getResults();
        };
        auto own = search(true, PIDType::Specified);
        auto fixed = search(false, PIDType::Specified);
        auto forced = search(false, PIDType::Shiny);
        require(own.size() == 1 && own.front().getShiny() == 1, name + " did not use the profile's TSV/TRV for Your ID");
        require(fixed.size() == 1 && fixed.front().getShiny() == 2, name + " did not use the event's fixed OT");
        require(forced.size() == 1 && forced.front().getShiny() == 2, name + " changed the fixed OT shiny PID rule");
    }
}

int main()
{
    try
    {
        checkProfileStorage();
        auto makeProfile6 = [](u16 tid, u16 sid, std::optional<u16> trainerXor) {
            return Profile6("X", tid, sid, Game::X, false, trainerXor);
        };
        auto makeProfile7 = [](u16 tid, u16 sid, std::optional<u16> trainerXor) {
            return Profile7("US", 55, 0x41D9CB9, tid, sid, Game::UltraSun, false, trainerXor);
        };
        checkShinySearch("Gen 6 stationary", runStationary<StationarySearcher6, Profile6>, makeProfile6);
        checkShinySearch("Gen 7 stationary", runStationary<StationarySearcher7, Profile7>, makeProfile7);
        checkShinySearch("Gen 7 wild", runWild, makeProfile7);
        checkEventSearch<EventSearcher6>("Gen 6 event", makeProfile6(12345, 54321, 0xABCD));
        checkEventSearch<EventSearcher7>("Gen 7 event", makeProfile7(12345, 54321, 0xABCD));
    }
    catch (const std::exception &error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}

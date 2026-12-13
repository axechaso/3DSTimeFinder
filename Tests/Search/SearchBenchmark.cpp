#include <Core/Gen6/EventSearcher6.hpp>
#include <Core/Gen6/StationarySearcher6.hpp>
#include <Core/Gen7/EventSearcher7.hpp>
#include <Core/Gen7/IDSearcher7.hpp>
#include <Core/Gen7/StationarySearcher7.hpp>
#include <Core/Gen7/WildSearcher7.hpp>
#include <Core/Parents/EventResult.hpp>
#include <Core/Parents/IDResult.hpp>
#include <Core/Parents/StationaryResult.hpp>
#include <Core/Parents/WildResult.hpp>
#include <Core/Util/Game.hpp>
#include <Core/Util/IDType.hpp>
#include <Core/Util/PIDType.hpp>
#include <Core/Util/WildType.hpp>
#include <algorithm>
#include <array>
#include <chrono>
#include <future>
#include <iomanip>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string_view>
#include <type_traits>
#include <vector>

namespace
{
    using Clock = std::chrono::steady_clock;

    constexpr std::array<std::string_view, 4> workloads { "high-iv-shiny", "shiny", "tight-ivs", "wide" };

    struct Options
    {
        int threads = 1;
        int repeats = 3;
        std::string_view workload;
    };

    struct Signature
    {
        std::string_view search;
        std::string_view workload;
        std::size_t count;
        u64 fingerprint;
        int progress, maximum;

        bool operator==(const Signature &) const = default;
    };

    void hashField(u64 &hash, u32 value)
    {
        hash = (hash ^ value) * 1099511628211ULL;
    }

    template <typename ResultType>
    u64 hashResult(const ResultType &result)
    {
        u64 hash = 14695981039346656037ULL;
        for (unsigned char ch : result.getDateTime())
        {
            hashField(hash, ch);
        }
        for (auto value : { result.getSeed(), result.getFrame(), result.getPID(), result.getEC(), u32(result.getShiny()),
                            u32(result.getHiddenPower()), u32(result.getAbility()), u32(result.getNature()), u32(result.getGender()) })
        {
            hashField(hash, value);
        }
        for (u8 i = 0; i < 6; i++)
        {
            hashField(hash, result.getIV(i));
        }
        if constexpr (std::is_same_v<ResultType, WildResult>)
        {
            hashField(hash, result.getEncounterSlot());
        }
        return hash;
    }

    template <typename MakeSearcher>
    Signature measure(std::string_view search, std::string_view workload, const Options &options, MakeSearcher makeSearcher)
    {
        std::vector<double> times;
        std::size_t count = 0;
        u64 fingerprint = 0;
        int progress = 0;
        int maximum = 0;
        for (int repeat = 0; repeat < options.repeats; repeat++)
        {
            auto searcher = makeSearcher();
            const auto start = Clock::now();
            searcher->startSearch(options.threads);
            auto results = searcher->getResults();
            times.push_back(std::chrono::duration<double, std::milli>(Clock::now() - start).count());

            u64 hash = 0;
            for (const auto &result : results)
            {
                hash += hashResult(result);
            }
            if (repeat != 0 && (count != results.size() || fingerprint != hash || progress != searcher->getProgress()))
            {
                throw std::runtime_error("Search results or progress differed between runs");
            }
            count = results.size();
            fingerprint = hash;
            progress = searcher->getProgress();
            maximum = searcher->getMaxProgress();
        }
        std::sort(times.begin(), times.end());
        std::cout << search << ',' << workload << ',' << count << ',' << std::hex << fingerprint << std::dec << ','
                  << progress << ',' << maximum << ',' << std::fixed << std::setprecision(2) << times[times.size() / 2] << '\n';
        return { search, workload, count, fingerprint, progress, maximum };
    }

    std::vector<Signature> benchmark(const Options &options)
    {
        std::vector<Signature> signatures;
        Profile6 xy("Benchmark", 0x1234abcd, 0x013468df, 12345, 54321, Game::X, true);
        Profile6 oras("Benchmark", 0x1234abcd, 0x013468df, 12345, 54321, Game::OR, true);
        Profile7 usum("Benchmark", 431, 0x26739124, 12345, 54321, Game::UltraSun, true);
        DateTime start(2026, 5, 9, 23, 59, 40);
        for (const auto workload : workloads)
        {
            if (!options.workload.empty() && options.workload != workload)
            {
                continue;
            }
            const bool combined = workload == "high-iv-shiny";
            const bool wide = workload == "wide";
            const bool tight = combined || workload == "tight-ivs";
            const auto end = start.addSecs(combined ? 8191 : wide ? 255 : 2047);
            const u32 firstFrame = 298;
            const u32 lastFrame = firstFrame + 511;
            const std::array<u8, 6> minIV = tight ? std::array<u8, 6> { 30, 30, 30, 0, 30, 30 } : std::array<u8, 6> {};
            const std::array<u8, 6> maxIV { 31, 31, 31, 31, 31, 31 };
            const std::vector<bool> allNatures(25, true);
            const std::vector<bool> allPowers(16, true);
            const std::vector<bool> allSlots(10, true);
            const u8 shiny = combined || workload == "shiny" ? 3 : 255;
            const StationaryFilter stationary(minIV, maxIV, allNatures, allPowers, 255, shiny, 255);
            const EventFilter event(minIV, maxIV, allNatures, allPowers, 255, shiny, 255);
            const WildFilter wild(minIV, maxIV, allNatures, allPowers, allSlots, 255, shiny, 255);
            const auto setupEvent = [](auto &searcher) {
                searcher.setLocks(false, 1, false, 0, false, 127);
                searcher.setIDs(false, 0, 0, true);
                searcher.setHidden(0, 0);
                searcher.setIVTemplate({ 255, 255, 255, 255, 255, 255 });
            };

            signatures.push_back(measure("Stationary6", workload, options, [&] {
                return std::make_unique<StationarySearcher6>(start, end, firstFrame, lastFrame, true, 255, 13, 127, false, false,
                                                             oras, stationary);
            }));
            signatures.push_back(measure("Stationary7", workload, options, [&] {
                return std::make_unique<StationarySearcher7>(start, end, firstFrame, lastFrame, true, 255, 13, 127, false, false,
                                                             usum, stationary);
            }));
            if (combined)
            {
                continue;
            }
            signatures.push_back(measure("Wild7", workload, options, [&] {
                return std::make_unique<WildSearcher7>(start, end, firstFrame, lastFrame, true, 13, WildType::Grass, 127, usum, wild);
            }));
            signatures.push_back(measure("Event6-XY", workload, options, [&] {
                auto searcher = std::make_unique<EventSearcher6>(start, end, firstFrame, lastFrame, 3, PIDType::Random, xy, event);
                setupEvent(*searcher);
                return searcher;
            }));
            signatures.push_back(measure("Event6-ORAS", workload, options, [&] {
                auto searcher = std::make_unique<EventSearcher6>(start, end, firstFrame, lastFrame, 3, PIDType::Random, oras, event);
                setupEvent(*searcher);
                return searcher;
            }));
            signatures.push_back(measure("Event7", workload, options, [&] {
                auto searcher = std::make_unique<EventSearcher7>(start, end, firstFrame, lastFrame, 3, PIDType::Random, usum, event);
                setupEvent(*searcher);
                return searcher;
            }));
        }
        return signatures;
    }

    void verifyRangeAndCancellation()
    {
        const Profile7 profile("Benchmark", 431, 0x26739124, 12345, 54321, Game::UltraSun, true);
        const IDFilter filter("", "", IDType::G7TID);
        DateTime start(2026, 5, 9, 23, 59, 59);
        for (const int seconds : { 1, 3, 11 })
        {
            IDSearcher7 searcher(start, start.addSecs(seconds - 1), 310, 310, profile, filter);
            searcher.startSearch(4);
            const auto results = searcher.getResults();
            if (results.size() != static_cast<std::size_t>(seconds) || searcher.getProgress() != seconds
                || searcher.getMaxProgress() != seconds)
            {
                throw std::runtime_error("Incorrect search bounds or progress");
            }
            std::vector<std::string> dates;
            for (const auto &result : results)
            {
                if (result.getFrame() != 310)
                {
                    throw std::runtime_error("Incorrect search frame");
                }
                dates.push_back(result.getDateTime());
            }
            std::sort(dates.begin(), dates.end());
            for (int i = 0; i < seconds; i++)
            {
                if (dates[i] != start.addSecs(i).toString())
                {
                    throw std::runtime_error("Missing or duplicated search second");
                }
            }
        }

        constexpr u32 framesPerSecond = 64;
        IDSearcher7 searcher(start, start.addSecs(65535), 310, 310 + framesPerSecond - 1, profile, filter);
        auto task = std::async(std::launch::async, [&searcher] { searcher.startSearch(4); });
        while (searcher.getProgress() == 0 && task.wait_for(std::chrono::milliseconds(1)) != std::future_status::ready)
        {
        }
        const auto first = searcher.getResults().size();
        searcher.cancelSearch();
        task.get();
        const int progress = searcher.getProgress();
        if (progress == 0 || progress >= searcher.getMaxProgress()
            || first + searcher.getResults().size() != static_cast<std::size_t>(progress) * framesPerSecond)
        {
            throw std::runtime_error("Cancellation did not retain all completed results");
        }
    }

    void verifySearches()
    {
        // Single-thread results from 1731621c, in benchmark order.
        struct Expected
        {
            std::size_t count;
            u64 fingerprint;
        };
        constexpr std::array<Expected, 20> expected { {
            { 6, 0x59ba7e64bfb0e637 },      { 5, 0x8f22bd3b83b58803 },
            { 749, 0xed4a7e56310a1b2e },    { 780, 0x9996bb555024b42d },    { 806, 0x10a64bb309dcc401 },
            { 243, 0x77bae78f0c400db3 },    { 259, 0x3cb462598ddcc3a7 },    { 260, 0x0d1d629f9d9b5e4fc },
            { 2179, 0x9a41e6c1597b02e3 },   { 2289, 0x470f054a2b06c9f0 },   { 2, 0xacaf5162b29783ba },
            { 2196, 0xacd2c28bc3a21536 },   { 2177, 0xd7d8ebeeae2241e4 },   { 2286, 0x8e34897bd62b804a },
            { 131072, 0xd1ad04b05d2a8b0a }, { 131072, 0x7a1fcaed6c6c262b }, { 131072, 0x78fa3aee01fd1423 },
            { 131072, 0x64b50975952e94de }, { 131072, 0x919c5f8fe047ce14 }, { 131072, 0xab1db3d248573cfa },
        } };
        const auto single = benchmark({ 1, 1 });
        const auto multi = benchmark({ 4, 1 });
        if (single.size() != expected.size() || single != multi)
        {
            throw std::runtime_error("Single-thread and multi-thread searches disagreed");
        }
        for (std::size_t i = 0; i < single.size(); i++)
        {
            if (single[i].count != expected[i].count || single[i].fingerprint != expected[i].fingerprint
                || single[i].progress != single[i].maximum)
            {
                throw std::runtime_error(std::string(single[i].search) + " " + std::string(single[i].workload)
                                         + " differed from the baseline");
            }
        }
        verifyRangeAndCancellation();
    }
}

int main(int argc, char *argv[])
{
    if (argc == 2 && std::string_view(argv[1]) == "--verify")
    {
        verifySearches();
        return 0;
    }
    const Options options { argc > 1 ? std::stoi(argv[1]) : 1, argc > 2 ? std::stoi(argv[2]) : 3, argc > 3 ? argv[3] : "" };
    if (argc > 4 || options.threads < 1 || options.repeats < 1
        || (!options.workload.empty() && std::find(workloads.begin(), workloads.end(), options.workload) == workloads.end()))
    {
        std::cerr << "Usage: SearchBenchmark [threads] [repeats] [high-iv-shiny|shiny|tight-ivs|wide]\n";
        return 1;
    }
    std::cout << "search,workload,count,fingerprint,progress,maximum,median_ms\n";
    benchmark(options);
}

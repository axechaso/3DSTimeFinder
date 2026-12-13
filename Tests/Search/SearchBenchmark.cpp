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
#include <limits>
#include <memory>
#include <stdexcept>
#include <string_view>
#include <type_traits>
#include <vector>

namespace
{
    using Clock = std::chrono::steady_clock;

    constexpr std::array<std::string_view, 4> workloads { "high-iv-shiny", "shiny", "tight-ivs", "wide" };
    constexpr u32 firstSeed = 0xB7C81E8C;
    constexpr u32 firstFrame = 298;
    constexpr u32 lastFrame = firstFrame + 511;
    constexpr std::array<u8, 6> maxIV { 31, 31, 31, 31, 31, 31 };
    const std::vector<bool> allNatures(25, true);
    const std::vector<bool> allPowers(16, true);
    const Profile6 xy("Benchmark", 12345, 54321, Game::X, true);
    const Profile6 oras("Benchmark", 12345, 54321, Game::OR, true);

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
        u64 progress, maximum;

        bool operator==(const Signature &) const = default;
    };

    void hashField(u64 &hash, u32 value)
    {
        hash = (hash ^ value) * 1099511628211ULL;
    }

    template <bool includeTime, typename ResultType>
    u64 hashResult(const ResultType &result)
    {
        u64 hash = 14695981039346656037ULL;
        if constexpr (includeTime)
        {
            for (unsigned char ch : result.getDateTime())
            {
                hashField(hash, ch);
            }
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

    template <bool includeTime = true, typename MakeSearcher>
    Signature measure(std::string_view search, std::string_view workload, const Options &options, MakeSearcher makeSearcher)
    {
        std::vector<double> times;
        std::size_t count = 0;
        u64 fingerprint = 0;
        u64 progress = 0;
        u64 maximum = 0;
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
                hash += hashResult<includeTime>(result);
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

    void setupEvent(auto &searcher)
    {
        searcher.setLocks(false, 1, false, 0, false, 127);
        searcher.setIDs(false, 0, 0, true);
        searcher.setHidden(0, 0);
        searcher.setIVTemplate({ 255, 255, 255, 255, 255, 255 });
    }

    std::unique_ptr<StationarySearcher6> makeStationary6(u32 first, u32 last, u32 minFrame, u32 maxFrame, const StationaryFilter &filter)
    {
        return std::make_unique<StationarySearcher6>(first, last, minFrame, maxFrame, true, 255, 13, 127, false, false, oras, filter);
    }

    std::unique_ptr<EventSearcher6> makeEvent6(u32 first, u32 last, u32 minFrame, u32 maxFrame, const Profile6 &profile,
                                             const EventFilter &filter)
    {
        auto searcher = std::make_unique<EventSearcher6>(first, last, minFrame, maxFrame, 3, PIDType::Random, profile, filter);
        setupEvent(*searcher);
        return searcher;
    }

    std::vector<Signature> benchmark(const Options &options)
    {
        std::vector<Signature> signatures;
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
            const int candidates = combined ? 8192 : wide ? 256 : 2048;
            const auto end = start.addSecs(candidates - 1);
            const u32 lastSeed = firstSeed + candidates - 1;
            const std::array<u8, 6> minIV = tight ? std::array<u8, 6> { 30, 30, 30, 0, 30, 30 } : std::array<u8, 6> {};
            const std::vector<bool> allSlots(10, true);
            const u8 shiny = combined || workload == "shiny" ? 3 : 255;
            const StationaryFilter stationary(minIV, maxIV, allNatures, allPowers, 255, shiny, 255);
            const EventFilter event(minIV, maxIV, allNatures, allPowers, 255, shiny, 255);
            const WildFilter wild(minIV, maxIV, allNatures, allPowers, allSlots, 255, shiny, 255);
            signatures.push_back(measure<false>("Stationary6", workload, options, [&] {
                return makeStationary6(firstSeed, lastSeed, firstFrame, lastFrame, stationary);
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
            signatures.push_back(measure<false>("Event6-XY", workload, options, [&] {
                return makeEvent6(firstSeed, lastSeed, firstFrame, lastFrame, xy, event);
            }));
            signatures.push_back(measure<false>("Event6-ORAS", workload, options, [&] {
                return makeEvent6(firstSeed, lastSeed, firstFrame, lastFrame, oras, event);
            }));
            signatures.push_back(measure("Event7", workload, options, [&] {
                auto searcher = std::make_unique<EventSearcher7>(start, end, firstFrame, lastFrame, 3, PIDType::Random, usum, event);
                setupEvent(*searcher);
                return searcher;
            }));
        }
        return signatures;
    }

    void verifyTimeRangeAndCancellation()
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

    template <typename MakeSearcher>
    void verifySeedRangeAndCancellation(MakeSearcher makeSearcher)
    {
        constexpr u32 maxSeed = std::numeric_limits<u32>::max();
        constexpr u32 maxFrame = std::numeric_limits<u32>::max();
        struct Range
        {
            u32 first, last;
            int threads;
        };
        for (const Range range : { Range { 0, 0, 4 }, Range { 0, 2, 4 }, Range { maxSeed - 10, maxSeed, 4 },
                                   Range { maxSeed, maxSeed, 0 }, Range { 9, 8, 4 } })
        {
            auto searcher = makeSearcher(range.first, range.last, firstFrame, firstFrame + 1);
            searcher->startSearch(range.threads);
            std::vector<std::pair<u32, u32>> actual;
            for (const auto &result : searcher->getResults())
            {
                actual.emplace_back(result.getSeed(), result.getFrame());
                if (result.getDateTime() != DateTime().toString())
                {
                    throw std::runtime_error("Gen 6 search assigned a result time");
                }
            }
            std::sort(actual.begin(), actual.end());

            std::vector<std::pair<u32, u32>> expected;
            for (u64 seed = range.first; seed <= range.last; seed++)
            {
                expected.emplace_back(seed, firstFrame);
                expected.emplace_back(seed, firstFrame + 1);
            }
            if (actual != expected || searcher->getProgress() != expected.size() / 2
                || searcher->getMaxProgress() != expected.size() / 2)
            {
                throw std::runtime_error("Gen 6 seed or frame bounds were skipped or duplicated");
            }
        }

        auto upperFrame = makeSearcher(maxSeed, maxSeed, maxFrame, maxFrame);
        upperFrame->startSearch(1);
        const auto upperResults = upperFrame->getResults();
        if (upperResults.size() != 1 || upperResults.front().getFrame() != maxFrame || upperFrame->getProgress() != 1)
        {
            throw std::runtime_error("Gen 6 search did not stop at the maximum frame");
        }

        auto earlyCancel = makeSearcher(0, maxSeed, firstFrame, firstFrame);
        constexpr u64 fullSeedCount = u64 { 1 } << 32;
        earlyCancel->cancelSearch();
        earlyCancel->startSearch(4);
        if (earlyCancel->getMaxProgress() != fullSeedCount || earlyCancel->getProgress() != 0 || !earlyCancel->getResults().empty())
        {
            throw std::runtime_error("Gen 6 full seed range was truncated or early cancellation was lost");
        }

        constexpr u32 framesPerSeed = 64;
        auto searcher = makeSearcher(0, maxSeed, firstFrame, firstFrame + framesPerSeed - 1);
        auto task = std::async(std::launch::async, [&] { searcher->startSearch(4); });
        while (searcher->getProgress() == 0 && task.wait_for(std::chrono::milliseconds(1)) != std::future_status::ready)
        {
        }
        const auto first = searcher->getResults().size();
        searcher->cancelSearch();
        task.get();
        const u64 progress = searcher->getProgress();
        if (progress == 0 || progress >= fullSeedCount || first + searcher->getResults().size() != progress * framesPerSeed)
        {
            throw std::runtime_error("Gen 6 cancellation dropped results or counted incomplete seeds");
        }

        auto longFrameRange = makeSearcher(0, 0, firstFrame, maxFrame);
        auto longTask = std::async(std::launch::async, [&] { longFrameRange->startSearch(1); });
        std::size_t received = 0;
        while (received == 0 && longTask.wait_for(std::chrono::milliseconds(1)) != std::future_status::ready)
        {
            received = longFrameRange->getResults().size();
        }
        longFrameRange->cancelSearch();
        longTask.get();
        if (received == 0 || longFrameRange->getProgress() != 0)
        {
            throw std::runtime_error("Gen 6 search could not cancel partway through one seed's frames");
        }
    }

    void verifyGen6()
    {
        const StationaryFilter stationary({}, maxIV, allNatures, allPowers, 255, 255, 255);
        const EventFilter event({}, maxIV, allNatures, allPowers, 255, 255, 255);
        auto makeStationary = [&](u32 first, u32 last, u32 minFrame, u32 maxFrame) {
            return makeStationary6(first, last, minFrame, maxFrame, stationary);
        };
        auto makeXYEvent = [&](u32 first, u32 last, u32 minFrame, u32 maxFrame) {
            return makeEvent6(first, last, minFrame, maxFrame, xy, event);
        };
        auto makeORASEvent = [&](u32 first, u32 last, u32 minFrame, u32 maxFrame) {
            return makeEvent6(first, last, minFrame, maxFrame, oras, event);
        };

        // The 1.2.0 benchmark's first second gives firstSeed. Hash its results without the timestamp.
        auto verifyLegacySeed = [](auto makeSearcher, u64 expected) {
            auto searcher = makeSearcher(firstSeed, firstSeed, firstFrame, lastFrame);
            searcher->startSearch(1);
            const auto results = searcher->getResults();
            u64 fingerprint = 0;
            for (const auto &result : results)
            {
                fingerprint += hashResult<false>(result);
            }
            if (results.size() != lastFrame - firstFrame + 1 || fingerprint != expected)
            {
                throw std::runtime_error("Gen 6 single-seed results differed from 1.2.0");
            }
        };
        verifyLegacySeed(makeStationary, 0x987d67660adfa2bf);
        verifyLegacySeed(makeXYEvent, 0x8407ba94d7ae62dc);
        verifyLegacySeed(makeORASEvent, 0x69df83ee92bad983);
        verifySeedRangeAndCancellation(makeStationary);
        verifySeedRangeAndCancellation(makeORASEvent);
    }

    void verifySearches()
    {
        // Single-thread results in benchmark order. Gen 6 uses the 1.2.0 core with a continuous seed range,
        // and Gen 7 uses the original time-based reference from 1731621c.
        struct Expected
        {
            std::size_t count;
            u64 fingerprint;
        };
        constexpr std::array<Expected, 20> expected { {
            // high-iv-shiny
            { 12, 0xc9e8629a564d7b04 }, { 5, 0x8f22bd3b83b58803 },
            // shiny
            { 845, 0x46dca80d5d57655d }, { 780, 0x9996bb555024b42d }, { 806, 0x10a64bb309dcc401 },
            { 292, 0x163c33a737fb1d6a }, { 283, 0x51d2e4ca37b92603 }, { 260, 0x0d1d629f9d9b5e4fc },
            // tight-ivs
            { 2230, 0xfcdd59fb8dcb1125 }, { 2289, 0x470f054a2b06c9f0 }, { 2, 0xacaf5162b29783ba },
            { 2208, 0x457e3d6e5989998c }, { 2197, 0xa6e56b1d9e69e502 }, { 2286, 0x8e34897bd62b804a },
            // wide
            { 131072, 0xa95d56a513619e96 }, { 131072, 0x7a1fcaed6c6c262b }, { 131072, 0x78fa3aee01fd1423 },
            { 131072, 0x5d1431e141e35568 }, { 131072, 0xe614bcb9066a5187 }, { 131072, 0xab1db3d248573cfa },
        } };
        const auto single = benchmark({ 1, 1 });
        const auto multi = benchmark({ 4, 1 });
        if (single != multi)
        {
            throw std::runtime_error("Single-thread and multi-thread searches disagreed");
        }
        if (single.size() != expected.size())
        {
            throw std::runtime_error("Baseline did not cover all benchmark searches");
        }
        for (std::size_t i = 0; i < single.size(); i++)
        {
            const auto &signature = single[i];
            if (signature.progress != signature.maximum)
            {
                throw std::runtime_error("Completed benchmark did not reach maximum progress");
            }
            const auto &baseline = expected[i];
            if (signature.count != baseline.count || signature.fingerprint != baseline.fingerprint)
            {
                throw std::runtime_error(std::string(signature.search) + " " + std::string(signature.workload)
                                         + " differed from the baseline");
            }
        }
        verifyGen6();
        verifyTimeRangeAndCancellation();
    }
}

int main(int argc, char *argv[])
{
    if (argc == 2 && std::string_view(argv[1]) == "--verify")
    {
        try
        {
            verifySearches();
        }
        catch (const std::exception &error)
        {
            std::cerr << error.what() << '\n';
            return 1;
        }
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

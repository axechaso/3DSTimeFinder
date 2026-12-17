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

    void verifyPerfectIVSearch6()
    {
        // std::mt19937 yields six 31 IVs at output indices 3971–3976 (zero-based).
        // The preceding PID is square shiny with TID AB34 and SID 0. The two earlier PIDs are not shiny.
        struct Fixture
        {
            u32 seed, frame, pid;
            u16 tid;
            std::array<u32, 3> ecs;
        };
        constexpr Fixture ordinary { 0x0003ef1a, 3909, 0x5832f306, 0xab34, { 0x8867672b, 0x16759766, 0x30684c87 } };
        // Six perfect IV words start at index 66763 (position 619 of a 624-word block).
        constexpr Fixture crossing { 0x011a82bf, 66701, 0xb68f2ac6, 0x9c49, { 0xfe8d6d76, 0x441f5ac5, 0x6bdd42f5 } };
        constexpr u32 frame = ordinary.frame;
        constexpr u32 syncedFrame = frame + 60;
        constexpr std::array<u8, 6> referenceMinIV { 30, 31, 31, 31, 31, 31 };
        const auto isPerfect = [](const StationaryResult &result) {
            for (u8 i = 0; i < maxIV.size(); ++i)
            {
                if (result.getIV(i) != maxIV[i])
                {
                    return false;
                }
            }
            return true;
        };

        struct Scenario
        {
            std::string_view name;
            u32 startFrame, endFrame;
            std::vector<u32> expectedFrames;
            bool charm = false, synch = false, locked = false;
            u8 shiny = 3;
            bool excludeDark = false;
            int threads = 1;
            bool crossesBlock = false;
        };
        for (const auto &test : {
                 Scenario { .name = "first frame", .startFrame = frame, .endFrame = frame + 127,
                            .expectedFrames = { frame }, .shiny = 255 },
                 Scenario { .name = "last frame", .startFrame = frame - 127, .endFrame = frame, .expectedFrames = { frame } },
                 Scenario { .name = "charm and multiple MT blocks", .startFrame = frame - 700, .endFrame = frame,
                            .expectedFrames = { frame - 2, frame - 1, frame }, .charm = true, .threads = 4 },
                 Scenario { .name = "always synchronize", .startFrame = syncedFrame - 2, .endFrame = syncedFrame + 125,
                            .expectedFrames = { syncedFrame - 2, syncedFrame - 1, syncedFrame }, .charm = true, .synch = true },
                 Scenario { .name = "locked PID", .startFrame = frame - 2, .endFrame = frame + 125,
                            .expectedFrames = { frame - 2, frame - 1, frame }, .charm = true, .locked = true, .shiny = 255 },
                 Scenario { .name = "locked shiny filter", .startFrame = frame - 2, .endFrame = frame + 125,
                            .expectedFrames = {}, .charm = true, .locked = true },
                 Scenario { .name = "excluded hidden power", .startFrame = frame - 2, .endFrame = frame + 125,
                            .expectedFrames = {}, .charm = true, .excludeDark = true },
                 Scenario { .name = "IVs straddle a twist", .startFrame = crossing.frame - 127, .endFrame = crossing.frame,
                            .expectedFrames = { crossing.frame - 2, crossing.frame - 1, crossing.frame }, .charm = true,
                            .crossesBlock = true },
             })
        {
            const auto fail = [&](std::string_view reason) {
                throw std::runtime_error("Gen 6 perfect IV search (" + std::string(test.name) + "): " + std::string(reason));
            };
            const auto &fixture = test.crossesBlock ? crossing : ordinary;
            const Profile6 profile("Perfect IV fixture", fixture.tid, 0, Game::OR, test.charm);
            auto powers = allPowers;
            powers[15] = !test.excludeDark;
            const StationaryFilter strict(maxIV, maxIV, allNatures, powers, 255, test.shiny, 255);
            // Relax one IV to use the ordinary search, then retain only perfect results as the reference.
            const StationaryFilter relaxed(referenceMinIV, maxIV, allNatures, powers, 255, test.shiny, 255);
            StationarySearcher6 reference(fixture.seed - 2, fixture.seed + 2, test.startFrame, test.endFrame, false, 255, 13, 127,
                                          test.synch, test.locked, profile, relaxed);
            StationarySearcher6 searcher(fixture.seed - 2, fixture.seed + 2, test.startFrame, test.endFrame, false, 255, 13, 127,
                                         test.synch, test.locked, profile, strict);
            reference.startSearch(1);
            searcher.startSearch(test.threads);

            std::vector<u64> expected, actual;
            for (const auto &result : reference.getResults())
            {
                if (isPerfect(result))
                {
                    expected.push_back(hashResult<false>(result));
                }
            }
            std::vector<u32> frames;
            const u32 fixtureFrame = fixture.frame + (test.synch ? 60 : 0);
            const u32 expectedPID = test.locked ? fixture.pid ^ 0x10000000 : fixture.pid;
            for (const auto &result : searcher.getResults())
            {
                const u32 foundFrame = result.getFrame();
                if (!isPerfect(result) || result.getSeed() != fixture.seed || foundFrame < fixtureFrame - 2 || foundFrame > fixtureFrame
                    || result.getEC() != fixture.ecs[foundFrame - (fixtureFrame - 2)] || result.getPID() != expectedPID
                    || result.getShiny() != (test.locked ? 0 : 2) || result.getHiddenPower() != 15)
                {
                    fail("incorrect fixture result");
                }
                frames.push_back(foundFrame);
                actual.push_back(hashResult<false>(result));
            }
            std::sort(frames.begin(), frames.end());
            std::sort(expected.begin(), expected.end());
            std::sort(actual.begin(), actual.end());
            if (frames != test.expectedFrames || actual != expected)
            {
                fail("the results differed from the fixture or the ordinary single-thread search");
            }
            if (searcher.getProgress() != 5 || searcher.getMaxProgress() != 5)
            {
                fail("completed progress did not include every seed");
            }
        }

        const Profile6 profile("Perfect IV fixture", ordinary.tid, 0, Game::OR, false);
        const StationaryFilter filter(maxIV, maxIV, allNatures, allPowers, 255, 3, 255);
        constexpr u32 endSeed = std::numeric_limits<u32>::max();
        StationarySearcher6 searcher(ordinary.seed, endSeed, frame, frame + 127, false, 255, 13, 127, false, false, profile, filter);
        auto task = std::async(std::launch::async, [&] { searcher.startSearch(4); });
        const auto deadline = Clock::now() + std::chrono::seconds(5);
        bool foundFixture = false;
        while (!foundFixture && Clock::now() < deadline && task.wait_for(std::chrono::milliseconds(1)) != std::future_status::ready)
        {
            const auto results = searcher.getResults();
            foundFixture = std::any_of(results.begin(), results.end(), [&](const StationaryResult &result) {
                return result.getSeed() == ordinary.seed && result.getFrame() == frame && result.getPID() == ordinary.pid;
            });
        }
        searcher.cancelSearch();
        task.get();
        if (!foundFixture || searcher.getMaxProgress() != static_cast<u64>(endSeed) - ordinary.seed + 1
            || searcher.getProgress() == 0 || searcher.getProgress() >= searcher.getMaxProgress())
        {
            throw std::runtime_error("Gen 6 perfect IV search did not publish its fixture and stop early when cancelled");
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
        verifyPerfectIVSearch6();
    }

    void verifyPerfectIVSearch7()
    {
        // The original SFMT stream has six consecutive perfect IV rolls at frame 6013.
        const DateTime fixtureTime(2026, 5, 11, 17, 21, 12);
        const auto fixtureDate = fixtureTime.toString();
        constexpr u32 fixtureSeed = 0xAD968532;
        constexpr u32 fixtureEC = 0x4F7D84C4;
        constexpr u32 charmEC = 0xBE8B89CC;
        constexpr u32 fixturePID = 0x8400F18E;
        constexpr u32 stationaryFrame = 6011;
        constexpr u32 wildFrame = stationaryFrame - 64;
        constexpr u32 fixedEventFrame = stationaryFrame + 2;
        const Profile7 plain("Perfect IV fixture", 431, 0x26739124, 12345, 17847, Game::UltraSun, false);
        const Profile7 charm("Perfect IV fixture", 431, 0x26739124, 12345, 17847, Game::UltraSun, true);
        auto relaxedIV = maxIV;
        relaxedIV.back() = 0;
        const std::vector<bool> allSlots(10, true);

        auto verify = [&](std::string_view name, u32 fixtureFrame, u32 expectedEC, auto makeSearcher) {
            for (bool atStart : { false, true })
            {
                auto firstTime = fixtureTime;
                auto lastTime = fixtureTime;
                firstTime.addSeconds(atStart ? 0 : -4);
                lastTime.addSeconds(atStart ? 4 : 0);
                const u32 firstFrame = atStart ? fixtureFrame : fixtureFrame - 127;
                const u32 lastFrame = atStart ? fixtureFrame + 127 : fixtureFrame;

                auto collect = [&](auto &searcher, int threads, bool reference) {
                    searcher.startSearch(threads);
                    std::vector<u64> hashes;
                    bool foundFixture = false;
                    for (const auto &result : searcher.getResults())
                    {
                        bool perfect = true;
                        for (u8 iv = 0; iv < 6; ++iv)
                        {
                            perfect &= result.getIV(iv) == 31;
                        }
                        if (reference && !perfect)
                        {
                            continue;
                        }
                        hashes.push_back(hashResult<true>(result));
                        foundFixture |= perfect && result.getSeed() == fixtureSeed && result.getFrame() == fixtureFrame
                            && result.getDateTime() == fixtureDate && result.getEC() == expectedEC
                            && result.getPID() == fixturePID && result.getShiny() != 0;
                    }
                    if (!foundFixture || searcher.getProgress() != 5 || searcher.getMaxProgress() != 5)
                    {
                        throw std::runtime_error(std::string(name) + " missed the Gen 7 perfect IV fixture or progress");
                    }
                    std::sort(hashes.begin(), hashes.end());
                    return hashes;
                };
                auto reference = makeSearcher(firstTime, lastTime, firstFrame, lastFrame, relaxedIV);
                const auto expected = collect(*reference, 1, true);
                for (int threads : { 1, 4 })
                {
                    auto searcher = makeSearcher(firstTime, lastTime, firstFrame, lastFrame, maxIV);
                    if (collect(*searcher, threads, false) != expected)
                    {
                        throw std::runtime_error(std::string(name) + " differed from the Gen 7 perfect IV reference");
                    }
                }
            }
        };

        for (bool enabled : { false, true })
        {
            const Profile7 &profile = enabled ? charm : plain;
            // Two additional PID rolls put the same shiny PID on the third attempt with the charm.
            const u32 extraRolls = enabled ? 2 : 0;
            const u32 expectedEC = enabled ? charmEC : fixtureEC;
            verify("Stationary7", stationaryFrame - extraRolls, expectedEC,
                   [&](const DateTime &first, const DateTime &last, u32 from, u32 to, const auto &ivs) {
                       const StationaryFilter filter(ivs, maxIV, allNatures, allPowers, 255, 3, 255);
                       return std::make_unique<StationarySearcher7>(first, last, from, to, false, 255, 13, 127, enabled, false,
                                                                    profile, filter);
                   });
            verify("Wild7", wildFrame - extraRolls, expectedEC,
                   [&](const DateTime &first, const DateTime &last, u32 from, u32 to, const auto &ivs) {
                       const WildFilter filter(ivs, maxIV, allNatures, allPowers, allSlots, 255, 3, 255);
                       return std::make_unique<WildSearcher7>(first, last, from, to, enabled, 13, WildType::Grass, 127, profile,
                                                              filter);
                   });
            verify("Event7", enabled ? fixedEventFrame : stationaryFrame, fixtureEC,
                   [&](const DateTime &first, const DateTime &last, u32 from, u32 to, const auto &ivs) {
                       const EventFilter filter(ivs, maxIV, allNatures, allPowers, 255, 3, 255);
                       const PIDType pidType = enabled ? PIDType::Specified : PIDType::Random;
                       auto searcher = std::make_unique<EventSearcher7>(first, last, from, to, 0, pidType, profile, filter);
                       setupEvent(*searcher);
                       if (enabled)
                       {
                           searcher->setHidden(fixturePID, fixtureEC);
                       }
                       return searcher;
                   });
        }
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
        verifyPerfectIVSearch7();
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
    const bool perfectShiny = options.workload == "perfect-shiny";
    const bool perfectShiny7 = options.workload == "perfect-shiny7";
    if (argc > 4 || options.threads < 1 || options.repeats < 1
        || (!perfectShiny && !perfectShiny7 && !options.workload.empty()
            && std::find(workloads.begin(), workloads.end(), options.workload) == workloads.end()))
    {
        std::cerr << "Usage: SearchBenchmark [threads] [repeats] "
                     "[high-iv-shiny|shiny|tight-ivs|wide|perfect-shiny|perfect-shiny7]\n";
        return 1;
    }
    std::cout << "search,workload,count,fingerprint,progress,maximum,median_ms\n";
    if (perfectShiny)
    {
        const StationaryFilter filter(maxIV, maxIV, allNatures, allPowers, 255, 3, 255);
        for (const bool shinyCharm : { false, true })
        {
            const Profile6 profile("Benchmark", 43828, 0, Game::OR, shinyCharm);
            measure<false>(shinyCharm ? "Stationary6-ShinyCharm" : "Stationary6-NoCharm", options.workload, options, [&] {
                return std::make_unique<StationarySearcher6>(0x00030000, 0x0003FFFF, 478, 10000, false, 255, 13, 127,
                                                             false, false, profile, filter);
            });
        }
        return 0;
    }
    if (perfectShiny7)
    {
        DateTime start(2026, 5, 11, 16, 12, 56);
        const auto end = start.addSecs(8191);
        constexpr u32 startFrame = 478;
        constexpr u32 endFrame = 10000;
        const Profile7 noCharm("Benchmark", 431, 0x26739124, 12345, 17847, Game::UltraSun, false);
        const Profile7 charm("Benchmark", 431, 0x26739124, 12345, 17847, Game::UltraSun, true);
        const StationaryFilter stationary(maxIV, maxIV, allNatures, allPowers, 255, 3, 255);
        const WildFilter wild(maxIV, maxIV, allNatures, allPowers, std::vector<bool>(10, true), 255, 3, 255);
        const EventFilter event(maxIV, maxIV, allNatures, allPowers, 255, 3, 255);
        for (const auto &profile : { noCharm, charm })
        {
            measure(profile.getShinyCharm() ? "Stationary7-ShinyCharm" : "Stationary7-NoCharm", options.workload, options, [&] {
                return std::make_unique<StationarySearcher7>(start, end, startFrame, endFrame, false, 255, 13, 127, false, false,
                                                             profile, stationary);
            });
        }
        measure("Wild7-NoCharm", options.workload, options, [&] {
            return std::make_unique<WildSearcher7>(start, end, startFrame, endFrame, true, 13, WildType::Grass, 127, noCharm, wild);
        });
        measure("Event7-NoCharm", options.workload, options, [&] {
            auto searcher = std::make_unique<EventSearcher7>(start, end, startFrame, endFrame, 0, PIDType::Random, noCharm, event);
            setupEvent(*searcher);
            return searcher;
        });
        return 0;
    }
    benchmark(options);
}

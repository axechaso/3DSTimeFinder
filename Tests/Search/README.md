# Search benchmark

`SearchBenchmark` reports the median time for the search and final result collection. Its result fingerprint covers the
fields displayed in the app, including date and time for Gen 7, and is independent of worker order.

The four default workloads search frames 298 through 809. Gen 6 searches consecutive 32-bit seeds starting at `B7C81E8C`.
Gen 7 searches consecutive seconds starting at `2026-05-09 23:59:40`.

| Workload | Seeds or seconds | Filters |
| --- | ---: | --- |
| `high-iv-shiny` | 8,192 | Any shiny with at least 30 IVs in HP, Attack, Defense, Special Defense, and Speed |
| `shiny` | 2,048 | Any shiny |
| `tight-ivs` | 2,048 | At least 30 IVs in HP, Attack, Defense, Special Defense, and Speed |
| `wide` | 256 | Unrestricted |

`high-iv-shiny` runs the Gen 6 ORAS and Gen 7 USUM stationary searches with the Shiny Charm and three guaranteed perfect
IVs. Each search covers 4,194,304 seed/frame or second/frame pairs. The other workloads also run Gen 6 XY and ORAS
event searches and Gen 7 USUM wild and event searches.

## Run the benchmark and regression tests

Run these commands from the repository root in a Windows developer shell with CMake and Ninja on the path. The
standalone build uses the search core directly and builds without Qt.

```powershell
$compilerFlags = @()
# For x86 MinGW, use $compilerFlags = @('-DCMAKE_CXX_FLAGS=-msse4.1')
cmake -S Tests/Search -B build/search-after -G Ninja -DCMAKE_BUILD_TYPE=Release @compilerFlags
cmake --build build/search-after
ctest --test-dir build/search-after --output-on-failure

.\build\search-after\SearchBenchmark.exe 1 9 high-iv-shiny
.\build\search-after\SearchBenchmark.exe 4 9 high-iv-shiny
```

The benchmark arguments select the number of workers, the number of runs, and the workload. Omit the workload to run the
four default workloads. The regression checks counts and fingerprints for those searches with one and four workers. It
also checks inclusive Gen 6 seed and frame bounds, the total progress count for the full 32-bit seed range, cancellation,
and Gen 7 time range behavior.

## Measure shiny searches with six perfect IVs

`perfect-shiny` runs separately from the default workloads. It measures Gen 6 ORAS stationary searches with and without
the Shiny Charm, using any shiny type and all six IVs set to 31, with no guaranteed perfect IVs. Both searches cover
65,536 seeds from `00030000` through `0003FFFF` and the default frames 478 through 10000. With TID 43828 and SID 0,
seed `0003EF1A` at frame 3909 is a known match with PID `5832F306`.

```powershell
.\build\search-after\SearchBenchmark.exe 4 3 perfect-shiny
```

`perfect-shiny7` measures USUM stationary searches with and without the Shiny Charm, plus grass wild and event searches
without the charm. All four rows require any shiny type and six IVs of 31, with no guaranteed perfect IVs and no other
filters. The event search rolls a random PID, uses the player's IDs, and rolls all six IVs. Each search covers 8,192
consecutive seconds from `2026-05-11 16:12:56` and frames 478 through 10000, inclusive. With TID 12345 and SID 17847,
seed `AD968532` at `2026-05-11 17:21:12` gives PID `8400F18E` at frame 6011 for stationary and event searches and
at frame 5947 for the wild search.

```powershell
.\build\search-after\SearchBenchmark.exe 4 3 perfect-shiny7
```

## Compare with 1.2.0

The 1.2.0 benchmark and core use the time-based Gen 6 API. Build them together using the same compiler and flags as above.
Gen 7 rows can be compared directly. The Gen 6 inputs and fingerprints changed with the switch to consecutive seeds.

```powershell
git archive --format=zip --output=build/search-1.2.0.zip 1.2.0 Tests/Search Source/Core Externals/nlohmann cmake
Expand-Archive -LiteralPath build/search-1.2.0.zip -DestinationPath build/search-1.2.0-src -Force
cmake -S build/search-1.2.0-src/Tests/Search -B build/search-1.2.0 -G Ninja -DCMAKE_BUILD_TYPE=Release @compilerFlags
cmake --build build/search-1.2.0

.\build\search-1.2.0\SearchBenchmark.exe 1 9 high-iv-shiny
```

The Gen 6 regression fingerprints come from the 1.2.0 core with two changes to the archived sources. In
`StationarySearcher6.cpp` and `EventSearcher6.cpp`, compute `initialSeed` as
`0xB7C81E8C + static_cast<u32>((epoch - Utility::getCitraTime(startTime)) / 1000)` to feed one consecutive seed per
second into the original generation code. In the archived `SearchBenchmark.cpp`, hash date and time only for Gen 7 rows.
Rebuild and run `SearchBenchmark.exe 1 1` to reproduce the reference counts and fingerprints. The Gen 7 regression
continues to use the original single-thread time-based reference from `1731621c`.

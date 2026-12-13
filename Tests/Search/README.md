# Search benchmark

`SearchBenchmark` measures the search core and final result collection. It reports the median of the requested runs
and a fingerprint that includes every result field shown in the app. The fingerprint is independent of worker order.

The `high-iv-shiny` workload runs Gen 6 ORAS and Gen 7 USUM stationary searches with the Shiny Charm, three guaranteed
perfect IVs, any shiny type, and at least 30 in HP, Attack, Defense, Special Defense and Speed. Each search covers frames
298 through 809 across 8,192 seconds, for 4,194,304 candidates.

From a Windows developer shell with CMake and Ninja on the path, configure both revisions with the same compiler and flags.
The standalone build uses the search core directly.

```powershell
New-Item -ItemType Directory -Force build/search-before-src | Out-Null
git archive --format=zip --output=build/search-before.zip 1731621c Source/Core Externals/nlohmann cmake
Expand-Archive -LiteralPath build/search-before.zip -DestinationPath build/search-before-src -Force

cmake -S Tests/Search -B build/search-before -G Ninja -DCMAKE_BUILD_TYPE=Release "-DSEARCH_SOURCE=$($PWD.Path)/build/search-before-src"
cmake -S Tests/Search -B build/search-after -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/search-before
cmake --build build/search-after

.\build\search-before\SearchBenchmark.exe 1 9 high-iv-shiny
.\build\search-after\SearchBenchmark.exe 1 9 high-iv-shiny
.\build\search-after\SearchBenchmark.exe 4 9 high-iv-shiny
```

Pass the same `-DCMAKE_CXX_FLAGS=-msse4.1` option to both configurations when using MinGW on x86.
Omit the third benchmark argument to include shiny-only, tight-IV and unrestricted searches.

`ctest --test-dir build/search-after --output-on-failure` checks the current single-thread and four-thread results against
the May 2026 single-thread baseline and verifies time range boundaries, progress and cancellation.

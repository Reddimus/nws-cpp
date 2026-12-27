# Contributing to nws-cpp

Thanks for your interest in contributing. This guide covers local builds,
sanitizers, static analysis, fuzzing, documentation, consumer checks, and code
style. For security reports, see [SECURITY.md](SECURITY.md) — do **not** open a
public issue for vulnerabilities.

## Getting Started

```bash
git clone https://github.com/Reddimus/nws-cpp.git
cd nws-cpp

# Ubuntu 24.04 build dependencies
sudo apt install -y build-essential pkg-config clang-format \
    libssl-dev libcurl4-openssl-dev doxygen graphviz

# macOS build dependencies
brew install cmake curl clang-format doxygen graphviz

make build
make test
```

Use CMake 3.31+ (Ubuntu 24.04's apt package 3.28 is too old; GitHub runners and
Homebrew ship 3.31+).

## Windows 11 and Ubuntu on WSL

Run these commands from the repository root. Each platform needs its own build directory.

### Windows 11 or later (x64)

Install Visual Studio 2022 17.14+ with **Desktop development with C++**, Git, Python 3,
Ninja and CMake 3.31+. From Start, open **x64 Native Tools Command Prompt
for VS 2022** and run `powershell -NoProfile`. Check that `$env:VSCMD_ARG_TGT_ARCH`
prints `x64` and `cl` reports version 19.44 or newer for x64.
If `cmake --version` selects an older bundled copy, put the newer CMake
`bin` directory first on `PATH` in that shell. Set `$env:VCPKG_ROOT` to a
[bootstrapped vcpkg checkout](https://learn.microsoft.com/vcpkg/get_started/get-started).
CMake installs dependencies from `vcpkg.json` on the first configure.

```powershell
cmake -S . -B build-windows -G Ninja -DCMAKE_BUILD_TYPE=Release `
  "-DCMAKE_TOOLCHAIN_FILE=$env:VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake" `
  -DVCPKG_TARGET_TRIPLET=x64-windows -DNWS_BUILD_CLI=ON
cmake --build build-windows --parallel 4
ctest --test-dir build-windows --output-on-failure
```

### Ubuntu on WSL 2

Use Ubuntu 24.04 or 26.04 with GCC 13+ and CMake 3.31+. Clone with Linux Git
under `~/src` and run the commands in Ubuntu.
Ubuntu 24.04 ships CMake 3.28, so the commands below install a newer copy with pipx.

```bash
sudo apt update
sudo apt install build-essential git cmake ninja-build pkg-config python3 pipx \
  libcurl4-openssl-dev openssl
. /etc/os-release
if [ "$VERSION_ID" = "24.04" ]; then
  pipx install 'cmake>=3.31'
  export PATH="$HOME/.local/bin:$PATH"
fi
cmake -S . -B build-wsl -G Ninja -DCMAKE_BUILD_TYPE=Release -DNWS_BUILD_CLI=ON
cmake --build build-wsl --parallel 4
ctest --test-dir build-wsl --output-on-failure
```

## Local Workflow

```bash
make build                                            # Release build in build/
make debug                                            # Debug build in build-debug/
make test CMAKE_ARGS="-DNWS_WARNINGS_AS_ERRORS=ON"    # Build & test with -Werror
make lint                                             # clang-format + cpp_auto_audit + hooks
make format                                           # Apply clang-format in place
make docs                                             # Doxygen HTML reference (warnings fail)
make consumers                                        # Installed + FetchContent consumer checks
make bench                                            # Offline parse throughput guard
make clean                                            # Remove build/ and docs/html/
```

Always run `make format && make lint` and `npx --yes markdownlint-cli2 "**/*.md"`
before opening a pull request. If your `clang-format` binary lives at a custom
path, pass `CLANG_FORMAT=/path/to/clang-format`.

With Python 3.8+ installed, `make test CMAKE_ARGS="-DNWS_BUILD_CLI=ON"` also
checks CLI arguments against local fixtures. If the `openssl` command is
available, CTest generates a temporary certificate for a loopback HTTPS
redirect test. Neither test contacts the NWS API.

## Sanitizers (ASan + UBSan and TSan)

Run non-recoverable AddressSanitizer + UndefinedBehaviorSanitizer checks in a
dedicated Debug build directory:

```bash
cmake -S . -B build-asan -DCMAKE_BUILD_TYPE=Debug \
    -DNWS_ENABLE_SANITIZERS=ON -DNWS_ENABLE_LTO=OFF \
    -DNWS_WARNINGS_AS_ERRORS=ON
cmake --build build-asan -j
ASAN_OPTIONS="detect_leaks=1:strict_string_checks=1:detect_stack_use_after_return=1:check_initialization_order=1:strict_init_order=1:abort_on_error=1" \
UBSAN_OPTIONS="print_stacktrace=1:halt_on_error=1" \
ctest --test-dir build-asan --output-on-failure
```

Note: `detect_leaks=1` is supported on Linux x86_64/arm64; omit it on macOS
where LeakSanitizer is unavailable.

Run ThreadSanitizer separately (mutually exclusive with ASan/UBSan and fuzzers):

```bash
cmake -S . -B build-tsan -DCMAKE_BUILD_TYPE=Debug \
    -DNWS_ENABLE_THREAD_SANITIZER=ON -DNWS_ENABLE_LTO=OFF \
    -DNWS_WARNINGS_AS_ERRORS=ON
cmake --build build-tsan -j
TSAN_OPTIONS="halt_on_error=1:second_deadlock_stack=1" \
ctest --test-dir build-tsan --output-on-failure
```

## Static Analysis (`clang-tidy`)

CI checks `src/` with `.clang-tidy` using `clang++-18 -stdlib=libc++`:

```bash
CXX=clang++-18 CXXFLAGS="-stdlib=libc++" LDFLAGS="-stdlib=libc++" \
cmake -S . -B build-tidy -DCMAKE_BUILD_TYPE=Debug \
    -DNWS_BUILD_TESTS=OFF -DNWS_BUILD_EXAMPLES=OFF \
    -DNWS_ENABLE_LTO=OFF -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
find src -name '*.cpp' -print0 | xargs -0 -n 1 \
    clang-tidy-18 -p build-tidy --warnings-as-errors='*'
```

## Fuzzing (`libFuzzer` with Scratch Corpus Directory)

Fuzzers require LLVM Clang (not AppleClang or MSVC). Always pass a temporary
scratch directory **first** so new mutated inputs never pollute the committed
seed corpus under `tests/fuzz/corpus/`:

```bash
CXX=clang++ cmake -S . -B build-fuzz -DCMAKE_BUILD_TYPE=Debug \
    -DNWS_BUILD_FUZZERS=ON -DNWS_ENABLE_LTO=OFF \
    -DNWS_WARNINGS_AS_ERRORS=ON
cmake --build build-fuzz -j

# Replay committed seeds without mutating them
for target in fuzz_models fuzz_error fuzz_url_pagination fuzz_text_products; do
    ./build-fuzz/tests/fuzz/$target -runs=0 tests/fuzz/corpus/$target
done

# Run active fuzzing into a scratch directory (keeps git tree clean)
scratch=$(mktemp -d)
for target in fuzz_models fuzz_error fuzz_url_pagination fuzz_text_products; do
    mkdir -p "$scratch/$target"
    ./build-fuzz/tests/fuzz/$target -runs=2000 \
        "$scratch/$target" "tests/fuzz/corpus/$target"
done
rm -rf "$scratch"
```

## Benchmarks

Opt into the Google Benchmark suite (allocation and throughput metrics):

```bash
cmake -S . -B build-bench -DCMAKE_BUILD_TYPE=Release \
    -DNWS_BUILD_BENCHMARKS=ON -DNWS_BUILD_TESTS=OFF -DNWS_BUILD_EXAMPLES=OFF
cmake --build build-bench -j
./build-bench/benchmarks/nws_benchmarks
```

## Consumer Verification

`make consumers` installs `nws-cpp` into a temporary prefix, confirms no private
third-party headers (`glaze`, `gtest`, `gmock`, `benchmark`) leak into the
installed tree, and builds + runs `tests/consumer/` via both `find_package(nws)`
and `FetchContent`.

## Code Style

- **C++23**: `std::expected<T, Error>` for all operation errors; no exceptions
  for API/parse failures.
- **Explicit local types (no `auto`)**: Spell out local types so reviewers can
  verify types without IDE assistance. Allowed carve-outs enforced by
  `tools/cpp_auto_audit.py`:
  - Structured bindings: `auto& [k, v] = ...`
  - Lambda closures: `auto fn = ...`
  - Iterator results: `auto it = map.find(...)`
- **Formatting**: `.clang-format` (LLVM base, tabs, 100 columns). Run
  `make format`.
- **Includes**: Project headers first, then system headers (`SortIncludes`).
- **Factoring**: Keep request/query/parse logic parameterized in shared helpers
  (`src/models/glaze_detail.hpp`, `src/api/client.cpp`) — avoid duplicated code
  blocks in `src/` and `include/`.
- **JSON**: Use `src/json.hpp` (`kJsonReadOptions`) and null-safe helpers in
  `src/models/glaze_detail.hpp`. Successful deserializers replace output.

## PR Conventions

- Branch prefixes: `feat/`, `fix/`, `docs/`, `chore/`, `test/`, `build/`,
  `ci/`, `refactor/`.
- Commit messages follow [Conventional Commits](https://www.conventionalcommits.org/):
  `<type>(<scope>): <summary>`.
- Update `CHANGELOG.md` under `## [Unreleased]` for user-visible changes using
  Keep a Changelog subsections (`Added`, `Changed`, `Fixed`, `Removed`).
- All CI jobs (Linux x64/arm64, sanitizers, Clang 19 fuzz replay, `clang-tidy`,
  macOS, Windows, Markdown lint, and Doxygen docs) must pass before merge.

## License

By contributing, you agree your contributions are licensed under the MIT license
that covers this repository.

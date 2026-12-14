# nws-cpp Development Guide

## Build & Test

```bash
make build          # Release build (CMake + make)
make debug          # Debug build
make test           # Run unit tests (ctest)
make lint           # Check formatting (clang-format --dry-run)
make format         # Format in place
make coverage       # lcov coverage report
make clean          # Remove build/
```

## Architecture

- **Layered static libraries**: nws_core -> nws_http -> nws_models -> nws_api -> nws (INTERFACE)
- **C++23**: `std::expected<T, Error>` for operation errors
- **Patterns**: Pimpl (HttpClient, NWSClient), non-copyable/movable clients, `[[nodiscard]]`
- **JSON**: Glaze 9.1.0 via FetchContent (URL + SHA-256); `glz::generic` handles JSON-LD and mixed-shape fields. Validate the complete input. See `src/models/glaze_detail.hpp`, `tests/parse_benchmark.cpp`, and `benchmarks/bench_nws.cpp`.
- **Tests**: GoogleTest v1.18.0 via FetchContent (URL + SHA-256), `SplitMix64` property tests (`tests/test_properties.cpp`), and opt-in LLVM Clang `libFuzzer` harnesses (`tests/fuzz/`) with deterministic corpus replay in CTest.

## Conventions

- Code style: `.clang-format` (LLVM base, tabs, 100 cols)
- Namespace: `nws`
- **No `auto`**: Use explicit types. `auto` is only acceptable for iterators, structured bindings (`auto& [key, val]`), and range-for loops (`const auto& x : container`).
- Null-safety: all `detail::get_*` helpers in `src/models/glaze_detail.hpp` treat missing / null / type-mismatched JSON values as default-constructed output. Use those instead of inlining `glz::generic` lookups so the per-field error-handling stays uniform.
- Models declare `deserialize_*(std::string_view, T&)` in headers, implement in `.cpp` files.
- Include order: project headers first, then system headers (enforced by clang-format)

## CI

GitHub Actions workflow `.github/workflows/ci.yml`: build + test + lint on Ubuntu 24.04, build + test + lint on macos-latest, build + test on windows-latest (no clang-format step — Windows toolchain lacks a uniform clang-format), markdown-lint via DavidAnson. Release workflow auto-creates a GitHub Release on `vX.Y.Z` tag push (notes extracted from `CHANGELOG.md`).

## Pre-release council

Right before creating a new release (or when running the `council` skill),
evaluate the frozen candidate against every applicable category in
[RELEASING.md](RELEASING.md) (plus newly identified categories) and benchmark it
against real-world peer weather/C++ SDKs using frozen, reproducible evidence.

- **Panel and effort:** Use two independent read-only judges—the current model
  and a model from another family (falling back to the same family one tier down
  if unavailable). Run at `medium` effort until top 2 in every applicable
  category is reached, then re-verify with both judges at `xhigh`.
- **Attribution and privacy:** Keep council briefs, evidence bundles, and
  verdicts private (outside Git). Do not add council score tables, model names,
  or tool attribution to commit messages, pull requests, or repository files
  (this overrides the `council` skill's default PR score table).

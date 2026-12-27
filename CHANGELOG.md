# Changelog

All notable changes to **nws-cpp** are recorded here. The format follows
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/) and the project
uses [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [Unreleased]

## [0.5.1] - 2026-12-26

### Fixed

- **CLI/CF6 climate report parser accuracy** (`src/models/cli_report.cpp`):
  - Match only exact month names and 3-letter abbreviations after `FOR` / `MONTH:` instead of 3-letter word prefixes across the whole line, preventing wrong settlement dates on station names such as `AUGUSTA`, `MARQUETTE`, and `JUNEAU`.
  - Parse only the first observed-value token after `MAXIMUM` / `MINIMUM` (supporting `R`/`*` record suffixes) and guard against re-entering later normals sections, so missing (`M`/`MM`) observations return `std::nullopt` instead of misreading the time or historical record column.
  - Prefer the `CLI<XXX>` product site code (e.g. `CLINYC` -> `KNYC`, or bare 3-letter site under non-CONUS `P`/`T` WMO headers) over the issuing WFO ICAO, require a standalone 4-letter ICAO boundary on fallback, and enforce exact full-token integer parsing in CF6 daily rows.
- **HTTP transport hardening** (`src/http/client.cpp`):
  - Restrict redirect protocols to `https` when `ClientConfig::base_url` uses `https://` to prevent HTTPS-to-HTTP downgrade on redirects.
  - Reject CR/LF in request URLs before libcurl (`ErrorCode::InvalidRequest`), normalize a redundant trailing slash on `base_url`, and reset both response headers and body when handling `HTTP/` status lines (without misparsing reason-phrase colons as headers).
- **`nws_cli` argument validation** (`apps/nws_cli.cpp`): reject unknown flags, extra positional arguments, empty `--base-url`, and coordinates with trailing non-numeric characters instead of silently ignoring them.
- **Complete length unit conversions** (`src/core/units.cpp`): support transitive conversion across all six length units (`Meter`, `Kilometer`, `Mile`, `Millimeter`, `Centimeter`, `Inch`).
- **Forecast period fallback** (`src/models/forecast.cpp`): avoid returning early from `populate_forecast_period()` if numeric `windSpeed` formatting fails, preserving remaining period fields.
- **Installed CMake package floor** (`cmake/nwsConfig.cmake.in`): enforce `find_dependency(CURL 7.85)` to match the top-level `CMakeLists.txt` requirement.

### Documentation

- Add separate build and test instructions for native Windows 11 x64 and
  Ubuntu 24.04 or 26.04 on WSL 2 in `CONTRIBUTING.md`.

## [0.5.0] - 2026-12-14

### Added

- **Full 69/69 `api.weather.gov` OpenAPI coverage** on `NWSClient`:
  - Alerts: `get_active_alerts_by_region()` (`/alerts/active/region/{region}`) and full query filter coverage (`active`, `start`, `end`, `region_type`) on `GetAlertsParams`.
  - Aviation: `get_cwsu()`, `get_cwas()`, `get_cwa()`, `get_sigmets()`, `get_sigmets_by_atsu()`, `get_sigmets_by_atsu_and_date()`, and `get_sigmet()`.
  - Gridpoints & Points: optional `limit` on `get_gridpoint_stations()`, `get_point_radio()` (SSML), and `get_point_stations()`.
  - Icons & Thumbnails: `get_icons_summary()`, `get_icon()`, `get_dual_icon()`, and `get_satellite_thumbnail()`.
  - Offices: `get_office()`, `get_office_briefing()`, `download_latest_office_briefing()`, `download_office_briefing()`, `get_office_headlines()`, `get_office_headline()`, `get_office_weather_stories()`, and `download_office_weather_story_image()`, plus `OfficeDocumentMetadata`, `OfficeBriefing`, `OfficeWeatherStory`, and structured `PostalAddress` parsing.
  - Products: `get_products()`, `get_product_locations()`, `get_product_types_for_location()`, `get_product_types()`, `get_products_by_type()`, `get_product_locations_for_type()`, and `get_products_by_type_and_location()`.
  - Radar & Radio: `get_radar_profiler()`, `get_radar_queue()`, `get_radar_servers()`, `get_radar_server()`, `get_radar_spgds()`, `get_radar_stations()`, `get_radar_station()`, `get_radar_station_alarms()`, `get_radio_transmitters()`, `get_radio_transmitter()`, and `get_radio_broadcast()`.
  - Stations, Observations & TAFs: `get_stations()`, optional `require_qc` on `get_latest_observation()`, `get_observation_at_time()`, `get_station_tafs()`, and `get_station_taf()`.
  - Zones: `get_zones()`, `get_zone_observations()`, `get_zone_stations()`, `get_zones_by_type()`, optional `effective` on `get_zone()`, and `get_zone_radio()`.
  - `RawResponse` container and explicit per-request `Accept` header overload on `HttpClient::get()`.
- **Clang `libFuzzer` suite & deterministic seed corpus**: opt-in `NWS_BUILD_FUZZERS` with `fuzz_models`, `fuzz_error`, `fuzz_url_pagination`, and `fuzz_text_products` plus 45 binary-safe seeds (`tests/fuzz/corpus/`, `-text` in `.gitattributes`) replayed across exact-sized buffers in CTest and CI Clang 19 (`-runs=0`).
- **Deterministic `SplitMix64` property-based tests** (`tests/test_properties.cpp`) covering WMO unit conversions, RFC 3986 URL encoding & pagination queries, `LruCache` oracle equivalence, and GeoJSON geometry/polygon bounds.
- **Google Benchmark suite** (`NWS_BUILD_BENCHMARKS`, v1.10.0) reporting throughput (`MiB/s`, `items/s`) and allocation counters (`allocs/op`, `alloc_bytes/op`).
- **Optional `nws_cli` tool** (`NWS_BUILD_CLI`) for quick terminal forecast, current-observation, and alert queries.
- **Doxygen API documentation & GitHub Pages workflow** (`docs/Doxyfile` with `WARN_AS_ERROR = FAIL_ON_WARNINGS`, `make docs`, `.github/workflows/docs.yml`), SVG layered architecture diagram, Mermaid request flowchart, and VHS terminal demo GIF.
- **Build & CI hardening**: `.clang-tidy` + `clang-tidy` CI job (`clang++-18 -stdlib=libc++`), `NWS_ENABLE_THREAD_SANITIZER`, `NWS_WARNINGS_AS_ERRORS`, `-fno-sanitize-recover=all`, strict `ASAN_OPTIONS`/`UBSAN_OPTIONS`/`TSAN_OPTIONS`, `build-linux-arm64`, `build-linux-clang19` corpus replay, and SHA-pinned GitHub Actions.
- **Packaging scaffolding**: `vcpkg.json`, `ports/nws-cpp/`, `versions/`, and `Formula/nws-cpp.rb`.

### Changed

- Upgraded `glaze` to `v9.1.0` and pinned `glaze`, `googletest` (`v1.18.0`), and `benchmark` (`v1.10.0`) to verified `URL` + `SHA256` archives (no shallow git clones).
- Disabled CMake C++ module scanning (`CMAKE_CXX_SCAN_FOR_MODULES OFF`) and guarded `NWS_BUILD_FUZZERS` against MSVC, TSan, benchmarks, and installation.
- Factored parameterized request, query, HTTP sink, and GeoJSON/JSON-LD envelope helpers across `src/` and `include/`, eliminating duplicated code blocks.
- Enhanced `SigmetProperties` and `CWAProperties` parsers to accept both string/integer `sequence` values and `start`/`end` timestamp fields alongside `validTimeFrom`/`validTimeTo`.

### Fixed

- Guarded moved-from `NWSClient` calls cleanly with `ErrorCode::InvalidRequest` instead of dereferencing a null Pimpl pointer.
- Checked `std::from_chars` return status when scanning date/year tokens in `parse_cli_product_text()`.

## [0.4.0] - 2026-10-25

### Fixed

- Preserve fractional and large quantitative wind speeds without narrowing casts.
- Bound reads to borrowed JSON views without requiring a terminating byte.
- Reject trailing JSON data and encode opaque query values.
- Serialize alert array filters as comma-separated values, as NWS requires.
- Stop pagination on repeated cursors; retain one cursor per page to detect cycles.
- Preserve custom Git hooks and install lint-only hooks in worktrees.
- Keep parsing checks active without timing thresholds under instrumentation.
- Keep portable CPU defaults and preserve parent release flags.
- Build tests, examples, and LTO by default only for a top-level build.

- Bound HTTP bodies, restrict protocols, and contain libcurl callback exceptions.
- Preserve full cached point responses, reject invalid coordinates, and fix LRU edge cases.
- Honor rate-limit timeouts on every retry; normalize unsafe durations and bucket settings.
- Correct alert-count bounds, climate-text dates, and failed unit conversions.
- Replace reused model outputs and run benchmarks offline.

### Added

- Consistent `nws::nws` targets and installed/FetchContent consumer checks.

### Changed

- Require libcurl 7.85+ with thread-safe global initialization.
- Update Glaze to 9.0.0, GoogleTest to 1.18.0, and require CMake 3.31.

## [0.3.1] - 2026-05-24

### Fixed

- **`parse_cli_product_text` now recognises CF6 (Preliminary Local
  Climatological Data, WS Form F-6) products.** The previous keyword
  parser only matched CLI's `MAXIMUM`/`MINIMUM` labels and fell through
  to `unrecognized CLI/CF6 product layout` on every CF6 input — the
  consumer nws-data ingester silently produced 0 rows with
  `source="nws_api_cf6"` in production. CF6 routing now triggers on the
  `WS FORM: F-6` banner and parses the fixed-width tabular layout (`DY
  MAX MIN AVG …`), extracting station from the `CF6XXX` header line,
  month/year from the metadata block, and returning the most recent day
  with both tmax and tmin populated. Treats `M` (missing) and `T`
  (trace) tokens as `nullopt`. Stops on `SM`/`AV`/`NOTES`/`$$` summary
  rows. New test `CliReport.ParsesCf6Product` against a representative
  CF6ATL fixture verifies the date/temp/source/station outputs.

## [0.3.0] - 2026-05-17

### Added

- **CLI/CF6 settlement + NBP probabilistic parsing.** Daily-temperature
  contracts settle on the NWS Daily Climate Report (CLI) / F6 (CF6), not
  raw ASOS or NCEI-final. New `nws/models/cli_report.hpp`:
  `parse_cli_product_text()` (the authoritative api.weather.gov product
  text) and `parse_iem_cli_json()` (Iowa Environmental Mesonet's fast
  bulk `json/cli.py`). New `nws/models/nbp_bulletin.hpp`
  `parse_nbp_bulletin()` for the NBM probabilistic text bulletin
  (`TXNP1..9` percentiles + `TXNSD`), no GRIB needed. New client methods
  `get_latest_product(type, location)` (one-shot
  `/products/types/{type}/locations/{loc}/latest`, SCN 25-44) and
  `get_product(id)`. Consumed by nws-data's CLI/CF6 + NBM ingestion.
- `.editorconfig` (fleet-standard: tabs, 4-width, LF, UTF-8, 100-col
  max for C++). Sibling to `.clang-format`; covers editors that don't
  read `.clang-format` (#12).
- `make pre-commit` + `make install-hooks` targets — auto-format + lint
  via git pre-commit hook (#7).

### Changed

- README FetchContent snippet pinned to v0.2.0 (#8).
- `cpp_auto_audit` allowlist emptied (16 entries → 0); all production
  code now uses explicit types per the `no auto` rule (#9).

### Removed

- All stale `nlohmann/from_json` claims from README (the Glaze
  migration shipped in v0.2.0 made these obsolete) (#11).

### Fixed

- LICENSE: copyright holder de-truncated (#10).

## [0.2.0] - 2026-05-12

### Build

- **JSON: nlohmann/json → Glaze v7.6.0**. Compile-time-reflection JSON
  library; ~3.4x parse speedup on the gridpoint-forecast hot path
  (~700 us/op nlohmann → ~205 us/op Glaze steady-state on a ~43 KB
  representative payload, 14 of the 60+ NWS gridpoint layers, GCC 13.3
  on x86_64-v3). The migration replaces every `from_json(const
  nlohmann::json&, T&)` overload with a `deserialize_*(std::string_view,
  T&)` family that returns `Result<void>`. Public `NWSClient::get_*`
  signatures are unchanged; only the internal model surface moved.
- Hand-walk strategy via `glz::generic`: the NWS payload mixes JSON-LD
  keys (`@id`, `@type`), polymorphic GeoJSON geometry variants (Point /
  Polygon / null), and mixed-shape fields (`ForecastPeriod.windSpeed`
  is sometimes a string and sometimes a QuantitativeValue object).
  These don't map cleanly onto a static `glz::meta`, so the migration
  parses each body once into a `glz::generic` AST and walks it via a
  small set of `detail::get_*` null-safe extractors in
  `src/models/glaze_detail.hpp` (not installed, not part of the public
  ABI).
- `tests/parse_benchmark.cpp` added — 1k-iteration regression guard on
  a synthetic gridpoint-forecast payload, wired into `ctest --timeout`.
- `tests/glaze_test.cpp` added — covers the migration's per-model parse
  behaviour (variant geometry, dynamic-key AlertActiveCount maps, mixed
  windSpeed shape, null-tolerant cloudLayers, etc.).

## [0.1.1] - 2026-05-10

### CI

- First-ever GitHub Actions workflow coverage — build + test + lint on
  Ubuntu 24.04, build-only on macos-latest, markdown-lint via
  `DavidAnson/markdownlint-cli2-action`
  ([`62f7998`](https://github.com/Reddimus/nws-cpp/commit/62f7998)).
- `build-windows` job added via vcpkg (parity with the rest of the SDK
  family).
- `release.yml` auto-creates a GitHub Release on `vX.Y.Z` tag push,
  with body sourced from this CHANGELOG via `--notes-file` so inline
  code spans survive
  ([`e5103c1`](https://github.com/Reddimus/nws-cpp/commit/e5103c1),
  [`89df4dd`](https://github.com/Reddimus/nws-cpp/commit/89df4dd)).
- Tag/CMakeLists `VERSION` drift is caught at release time
  ([`c2583c8`](https://github.com/Reddimus/nws-cpp/commit/c2583c8)).
- `actions/checkout@v6` upgrade for Node 24 runtime
  ([`e33b8d8`](https://github.com/Reddimus/nws-cpp/commit/e33b8d8)).
- `.markdownlint-cli2.yaml` config disables `MD013` (line-length) and
  other style-noise rules; sibling repos share the same shape.
- `MD004` (asterisk style) disabled for prose continuation parity
  ([`8b73cff`](https://github.com/Reddimus/nws-cpp/commit/8b73cff)).
- `CLAUDE.md` markdown reflowed to satisfy the new lint job
  ([`7cecb0e`](https://github.com/Reddimus/nws-cpp/commit/7cecb0e)).
- `cpp_auto_audit.py` now walks `--cached + --others` so new test
  files don't pass local lint and fail CI
  ([`64d76e9`](https://github.com/Reddimus/nws-cpp/commit/64d76e9)).

### Docs

- Add a Contributing section to the README
  ([`c9a66d2`](https://github.com/Reddimus/nws-cpp/commit/c9a66d2)).
- Add CI / release / C++ standard / license badges to the top of the
  README ([`64b2db3`](https://github.com/Reddimus/nws-cpp/commit/64b2db3)).
- Squash double-blank-line inserted by the Contributing section
  ([`90325de`](https://github.com/Reddimus/nws-cpp/commit/90325de)).
- Add this `CHANGELOG.md` + the auto-release-on-tag workflow it feeds
  ([`e5103c1`](https://github.com/Reddimus/nws-cpp/commit/e5103c1)).

### Build

- Enforce explicit local cpp types ([`b90f909`](https://github.com/Reddimus/nws-cpp/commit/b90f909)).

### Performance

- `-march=x86-64-v3` is the new CMake default when `NATIVE_ARCH` is
  off — gives AVX2/BMI2/FMA without losing portability across modern
  x86 hardware
  ([`7889dcb`](https://github.com/Reddimus/nws-cpp/commit/7889dcb)).

### Chore

- Production-hardening `.gitignore` patterns mirrored from the rest of
  the SDK family
  ([`3a6cd83`](https://github.com/Reddimus/nws-cpp/commit/3a6cd83)).

### Refactor

- Replace `std::ostringstream` with `std::format` throughout
  ([`6e85e8f`](https://github.com/Reddimus/nws-cpp/commit/6e85e8f)).

## [0.1.0] — 2026-04-15

### Added

- Initial release: C++23 NWS API SDK
- Layered static libraries: `nws_core` → `nws_http` → `nws_models` →
  `nws_api` → `nws` (INTERFACE)
- `std::expected<T, Error>` for all returns; no exceptions
- Pimpl pattern for `HttpClient` and `NWSClient`
- Endpoints: points, gridpoints, forecasts (regular + hourly),
  observations, stations, alerts (7 variants), zones, glossary
- Convenience wrappers: `get_forecast_for_location()`,
  `get_current_weather()`
- Mermaid architecture diagram + API references in README
- 137 unit tests via GoogleTest (FetchContent)

[Unreleased]: https://github.com/Reddimus/nws-cpp/compare/v0.5.1...HEAD
[0.5.1]: https://github.com/Reddimus/nws-cpp/compare/v0.5.0...v0.5.1
[0.5.0]: https://github.com/Reddimus/nws-cpp/compare/v0.4.0...v0.5.0
[0.4.0]: https://github.com/Reddimus/nws-cpp/compare/v0.3.1...v0.4.0
[0.3.1]: https://github.com/Reddimus/nws-cpp/compare/v0.3.0...v0.3.1
[0.3.0]: https://github.com/Reddimus/nws-cpp/compare/v0.2.0...v0.3.0
[0.2.0]: https://github.com/Reddimus/nws-cpp/compare/v0.1.1...v0.2.0
[0.1.1]: https://github.com/Reddimus/nws-cpp/compare/v0.1.0...v0.1.1
[0.1.0]: https://github.com/Reddimus/nws-cpp/releases/tag/v0.1.0

# nws-cpp

[![CI](https://github.com/Reddimus/nws-cpp/actions/workflows/ci.yml/badge.svg)](https://github.com/Reddimus/nws-cpp/actions/workflows/ci.yml)
[![Docs](https://github.com/Reddimus/nws-cpp/actions/workflows/docs.yml/badge.svg)](https://reddimus.github.io/nws-cpp/)
[![Release](https://img.shields.io/github/v/release/Reddimus/nws-cpp)](https://github.com/Reddimus/nws-cpp/releases)
[![C++23](https://img.shields.io/badge/C%2B%2B-23-blue.svg)](https://en.cppreference.com/w/cpp/23)
[![License: MIT](https://img.shields.io/badge/License-MIT-yellow.svg)](https://opensource.org/licenses/MIT)
[![Sponsor](https://img.shields.io/badge/Sponsor-GitHub%20Sponsors-ea4aaa?logo=githubsponsors&logoColor=white)](https://github.com/sponsors/Reddimus)

**nws-cpp** is a modern C++23 software development kit for the U.S. [National Weather Service API](https://api.weather.gov/) (`api.weather.gov`).

Whether you are building a desktop weather dashboard, an aviation or severe-weather monitor, or a climate-data pipeline, `nws-cpp` gives your C++ application direct, strongly typed access to all 69 endpoints in the pinned NWS OpenAPI v3.12.2 specification — forecasts, live station observations, severe alerts, radar metadata, aviation advisories, NOAA Weather Radio scripts, and daily climate reports — with **no API key required**. Errors are returned cleanly through `std::expected<T, Error>` rather than thrown as exceptions, built-in rate limiting and backoff protect upstream quotas, and the internal JSON engine stays completely hidden from your public headers.

## Visual Tour

### Live CLI Demo

![nws_cli live forecast, observation, and alert demo](docs/assets/demo.gif)

Sample output from `nws_cli` querying live NWS data for Austin, TX and active Texas alerts:

```text
$ nws_cli forecast 30.2672 -97.7431 --periods 4
Forecast for Austin, TX (EWX 156,91)
------------------------------------------------------------
Overnight: 36F | NW 15 mph | Partly Cloudy
Monday: 55F | NNW 10 to 15 mph | Sunny
Monday Night: 33F | NW 0 to 5 mph | Mostly Clear
Tuesday: 59F | NW 0 to 5 mph | Sunny

$ nws_cli current 30.2672 -97.7431
Station: KATT (Austin City Austin Camp Mabry)
Temperature: 6.7 C (44.1 F)
Conditions:  Cloudy
Humidity:    73.0%

$ nws_cli alerts TX --limit 2
Active NWS Alerts for TX (7 total)
------------------------------------------------------------
[Moderate] Rip Current Statement - Kenedy Island; Willacy Island; Cameron Island
  Rip Current Statement issued December 14 at 2:29AM CST until December 15 at 6:00AM CST by NWS Brownsville TX
[Minor] High Surf Advisory - Kenedy Island; Willacy Island; Cameron Island
  High Surf Advisory issued December 14 at 2:29AM CST until December 15 at 6:00AM CST by NWS Brownsville TX
```

### Architecture Overview

![nws-cpp layered architecture diagram](docs/assets/architecture.svg)

```mermaid
flowchart LR
    Caller["Application Code"] --> Client["NWSClient (Pimpl)"]
    Client --> Cache{"Points LRU Cache"}
    Cache -- Hit --> Out["Result&lt;T&gt;"]
    Cache -- Miss --> RL["Token-Bucket RateLimiter"]
    RL --> Retry["RetryPolicy (Backoff + Jitter)"]
    Retry --> Http["HttpClient (libcurl + TLS)"]
    Http --> API["api.weather.gov"]
    API --> Decode["Glaze v9.1.0 / RFC 7807 / Text Parsers"]
    Decode --> Out
```

## Quick Start

### One-Command Tryout (Optional CLI)

Build the optional CLI and fetch a live forecast without writing any code:

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DNWS_BUILD_CLI=ON -DNWS_BUILD_TESTS=OFF && \
  cmake --build build --target nws_cli -j && \
  ./build/apps/nws_cli forecast 30.2672 -97.7431 --periods 4
```

### Minimal C++23 Program

```cpp
#include "nws/nws.hpp"
#include <iostream>

int main() {
    nws::NWSClient::Config config;
    config.http.user_agent = "(myapp, contact@example.com)";
    config.enable_cache = true;
    nws::NWSClient client(std::move(config));

    const nws::Result<nws::ForecastResponse> forecast =
        client.get_forecast_for_location(30.2672, -97.7431);
    if (!forecast) {
        std::cerr << forecast.error().message << "\n";
        return 1;
    }

    for (const nws::ForecastPeriod& period : forecast->properties.periods) {
        std::cout << period.name << ": " << period.temperature
                  << period.temperature_unit << " - " << period.short_forecast << "\n";
    }
}
```

## Highlights

- **Complete 69/69 OpenAPI coverage**: Every `GET` operation published in `api.weather.gov/openapi.json` (v3.12.2) with RFC 3986 path-segment encoding and full query filter support.
- **C++23 `std::expected<T, Error>` API**: No error exceptions; RFC 7807 Problem Details (`title`, `detail`, `correlationId`) decoded on every HTTP failure.
- **Zero leaked JSON headers**: Glaze v9.1.0 is strictly private to `src/`; installed headers expose only pure C++23 STL types.
- **Hardened transport & parsing**: Bounded HTTP response bodies (`64 MiB` default), `http,https`-only protocol/redirect restrictions, null-safe deserializers, and Clang `libFuzzer` + `SplitMix64` property-test verification.
- **WMO unit conversion & text parsers**: Typed `Unit` / `QuantitativeValue` conversions plus `CliReport` (CLI / CF6 / IEM) and `NbpStation` probabilistic bulletin parsers.
- **Built-in resilience**: Token-bucket rate limiter, exponential backoff with jitter, and thread-safe TTL `LruCache` for coordinate lookups.

## Complete API Surface (69/69 OpenAPI v3.12.2 Operations)

Every endpoint in the pinned [OpenAPI v3.12.2 specification](https://api.weather.gov/openapi.json) is wrapped by `nws::NWSClient`:

| Category | Count | OpenAPI Paths & `NWSClient` Methods |
|----------|-------|-------------------------------------|
| **Alerts** | 8 | `GET /alerts` (`get_alerts`), `/alerts/active` (`get_active_alerts`), `/alerts/active/count` (`get_active_alert_count`), `/alerts/active/area/{area}` (`get_active_alerts_by_area`), `/alerts/active/region/{region}` (`get_active_alerts_by_region`), `/alerts/active/zone/{zoneId}` (`get_active_alerts_by_zone`), `/alerts/{id}` (`get_alert`), `/alerts/types` (`get_alert_types`) |
| **Aviation** | 7 | `GET /aviation/cwsus/{cwsuId}` (`get_cwsu`), `/aviation/cwsus/{cwsuId}/cwas` (`get_cwas`), `/aviation/cwsus/{cwsuId}/cwas/{date}/{sequence}` (`get_cwa`), `/aviation/sigmets` (`get_sigmets`), `/aviation/sigmets/{atsu}` (`get_sigmets_by_atsu`), `/aviation/sigmets/{atsu}/{date}` (`get_sigmets_by_atsu_and_date`), `/aviation/sigmets/{atsu}/{date}/{time}` (`get_sigmet`) |
| **Glossary** | 1 | `GET /glossary` (`get_glossary`) |
| **Gridpoints** | 4 | `GET /gridpoints/{wfo}/{x},{y}` (`get_gridpoint`), `.../forecast` (`get_forecast`), `.../forecast/hourly` (`get_forecast_hourly`), `.../stations` (`get_gridpoint_stations`) |
| **Icons** *(deprecated upstream)* | 3 | `GET /icons` (`get_icons_summary`), `/icons/{set}/{timeOfDay}/{first}` (`get_icon`), `/icons/{set}/{timeOfDay}/{first}/{second}` (`get_dual_icon`) |
| **Offices** | 8 | `GET /offices/{officeId}` (`get_office`), `.../briefing` (`get_office_briefing`), `.../briefing/download/latest` (`download_latest_office_briefing`), `.../briefing/download/{briefingId}` (`download_office_briefing`), `.../headlines` (`get_office_headlines`), `.../headlines/{headlineId}` (`get_office_headline`), `.../weatherstories` (`get_office_weather_stories`), `.../weatherstories/download/{imageId}` (`download_office_weather_story_image`) |
| **Points** | 3 | `GET /points/{lat},{lon}` (`get_point`), `.../radio` (`get_point_radio`), `.../stations` (`get_point_stations`) |
| **Products** | 9 | `GET /products` (`get_products`), `/products/locations` (`get_product_locations`), `/products/locations/{locationId}/types` (`get_product_types_for_location`), `/products/types` (`get_product_types`), `/products/types/{typeId}` (`get_products_by_type`), `/products/types/{typeId}/locations` (`get_product_locations_for_type`), `/products/types/{typeId}/locations/{locationId}` (`get_products_by_type_and_location`), `.../latest` (`get_latest_product`), `/products/{productId}` (`get_product`) |
| **Radar** | 8 | `GET /radar/profilers/{stationId}` (`get_radar_profiler`), `/radar/queues/{host}` (`get_radar_queue`), `/radar/servers` (`get_radar_servers`), `/radar/servers/{id}` (`get_radar_server`), `/radar/spgds` (`get_radar_spgds`), `/radar/stations` (`get_radar_stations`), `/radar/stations/{stationId}` (`get_radar_station`), `/radar/stations/{stationId}/alarms` (`get_radar_station_alarms`) |
| **Radio** | 3 | `GET /radio` (`get_radio_transmitters`), `/radio/{callSign}` (`get_radio_transmitter`), `/radio/{callSign}/broadcast` (`get_radio_broadcast`) |
| **Stations, Observations & TAFs** | 7 | `GET /stations` (`get_stations`), `/stations/{stationId}` (`get_station`), `.../observations` (`get_observations`), `.../observations/latest` (`get_latest_observation`), `.../observations/{time}` (`get_observation_at_time`), `.../tafs` (`get_station_tafs`), `.../tafs/{date}/{time}` (`get_station_taf`) |
| **Thumbnails** *(deprecated upstream)* | 1 | `GET /thumbnails/satellite/{area}` (`get_satellite_thumbnail`) |
| **Zones** | 7 | `GET /zones` (`get_zones`), `/zones/forecast/{zoneId}/observations` (`get_zone_observations`), `/zones/forecast/{zoneId}/stations` (`get_zone_stations`), `/zones/{type}` (`get_zones_by_type`), `/zones/{type}/{zoneId}` (`get_zone`), `/zones/{type}/{zoneId}/forecast` (`get_zone_forecast`), `/zones/{type}/{zoneId}/radio` (`get_zone_radio`) |

### Convenience & Text-Product Helpers

| Function | Purpose |
|----------|---------|
| `NWSClient::get_forecast_for_location(lat, lon, units)` | Resolves point -> gridpoint -> 12-hour forecast |
| `NWSClient::get_current_weather(lat, lon)` | Resolves point -> nearest station -> latest observation |
| `parse_cli_product_text(text)` / `parse_iem_cli_json(json)` | Daily Climate Report (CLI / CF6 / IEM) settlement records |
| `parse_nbp_bulletin(text)` | National Blend of Models (NBP) probabilistic percentile bulletins |

## Requirements & Compiler Floors

| Component | Minimum Supported Floor |
|-----------|-------------------------|
| **C++ Standard** | C++23 (`std::expected`, `std::format`) |
| **GCC** | GCC 13+ (libstdc++) |
| **Clang** | Clang 18+ with libc++ 18+, or Clang 19+ with libstdc++ |
| **AppleClang** | Xcode 16+ (AppleClang 16+) |
| **MSVC** | Visual Studio 2022 17.14+ (MSVC 19.44+) |
| **CMake** | 3.31+ |
| **libcurl** | 7.85+ (thread-safe `curl_global_init`) |

## Building & Integration

[Build and test from source on Windows 11 or Ubuntu under WSL 2](CONTRIBUTING.md#windows-11-and-ubuntu-on-wsl).

### Local Make Targets

```bash
make build          # Release build
make test           # Run unit, OpenAPI, corpus-replay, and property tests
make bench          # Run offline parsing throughput guard
make docs           # Build Doxygen HTML API reference (docs/html/index.html)
make consumers      # Verify installed find_package(nws) and FetchContent consumers
make lint           # clang-format --dry-run + cpp_auto_audit + hook check
make format         # Apply clang-format in place
make coverage       # Produce lcov coverage report
make clean          # Remove build and documentation artifacts
```

### CMake Options

| Option | Default | Description |
|--------|---------|-------------|
| `NWS_BUILD_TESTS` | Top-level only | Build GoogleTest unit, OpenAPI, corpus, and property tests |
| `NWS_BUILD_EXAMPLES` | Top-level only | Build runnable example programs |
| `NWS_BUILD_BENCHMARKS` | `OFF` | Build Google Benchmark allocation & throughput suites |
| `NWS_CHECK_PARSE_TIMING` | `OFF` | Enforce the parser time limit in Release CTest runs. CI enables this. `make bench` checks timing independently. |
| `NWS_BUILD_FUZZERS` | `OFF` | Build LLVM Clang `libFuzzer` harnesses (ASan+UBSan) |
| `NWS_BUILD_CLI` | `OFF` | Build the lightweight `nws_cli` command-line tool |
| `NWS_ENABLE_LTO` | Top-level only | Link-time optimization for Release builds |
| `NWS_NATIVE_ARCH` | `OFF` | `-march=native` CPU-specific tuning |
| `NWS_ENABLE_SANITIZERS` | `OFF` | Non-recoverable ASan + UBSan instrumentation |
| `NWS_ENABLE_THREAD_SANITIZER` | `OFF` | Non-recoverable ThreadSanitizer instrumentation |
| `NWS_ENABLE_COVERAGE` | `OFF` | gcov coverage instrumentation |
| `NWS_WARNINGS_AS_ERRORS` | `OFF` | Treat compiler warnings as errors on `nws-cpp` targets |

### Integrating into Your Project

**CMake `find_package`:**

```cmake
find_package(nws 0.5.1 CONFIG REQUIRED)
target_link_libraries(myapp PRIVATE nws::nws)
```

**CMake `FetchContent`:**

```cmake
FetchContent_Declare(nws-cpp
    URL https://github.com/Reddimus/nws-cpp/archive/refs/tags/v0.5.1.tar.gz
)
FetchContent_MakeAvailable(nws-cpp)
target_link_libraries(myapp PRIVATE nws::nws)
```

**vcpkg / Homebrew scaffolding:** Manifest and local filesystem-registry scaffolding files are provided in [`vcpkg.json`](vcpkg.json), [`ports/nws-cpp/`](ports/nws-cpp/), [`versions/`](versions/), and [`Formula/nws-cpp.rb`](Formula/nws-cpp.rb) (release archive hashes are populated after tagging).

## Examples

```bash
make run-basic_usage       # Point metadata lookup
make run-get_forecast      # 14-period forecast
make run-get_observations  # Current weather with unit conversion
make run-get_alerts        # Active alerts by state
make run-weather_monitor   # Polling station every 60s
```

`ClientConfig::max_response_bytes` limits decompressed HTTP bodies to `64 MiB` by default; set it to `0` to disable the limit. Only `http` and `https` URLs and redirects are permitted.

## NWS API Notes

- **No API key** required; a descriptive `User-Agent` header is mandatory (`(myapp, contact@example.com)`).
- **Rate limiting**: Undisclosed upstream thresholds; SDK defaults to a burst of 5 tokens, refilling at 1 token/sec. Each retry consumes a token.
- **Response formats**: GeoJSON (`application/geo+json`), JSON-LD (`application/ld+json`), SSML/IWXXM XML, and binary media (PNG/JPEG/PDF).
- **Errors**: RFC 7807 Problem Details with `correlationId` preserved on `Error`.

## Dependencies

| Library | Purpose | Integration |
|---------|---------|-------------|
| libcurl 7.85+ | HTTP(S) transport | `find_package(CURL)` |
| [Glaze](https://github.com/stephenberry/glaze) v9.1.0 | Private JSON parsing | `FetchContent` (URL + SHA-256) |
| [GoogleTest](https://github.com/google/googletest) v1.18.0 | Unit & property tests (`NWS_BUILD_TESTS`) | `FetchContent` (URL + SHA-256) |
| [Google Benchmark](https://github.com/google/benchmark) v1.10.0 | Throughput & allocation benchmarks (`NWS_BUILD_BENCHMARKS`) | `FetchContent` (URL + SHA-256) |

## References

- [API Reference Documentation](https://reddimus.github.io/nws-cpp/)
- [NWS API Documentation](https://www.weather.gov/documentation/services-web-api)
- [NWS API OpenAPI Specification](https://api.weather.gov/openapi.json)
- [Contributing Guide](CONTRIBUTING.md)
- [Changelog](CHANGELOG.md)

## License

MIT

# Releasing

Pushing a `vX.Y.Z` tag triggers `.github/workflows/release.yml`, which verifies
the tag matches `CMakeLists.txt` `PROJECT_VERSION`, extracts release notes from
the matching `## [X.Y.Z]` section of `CHANGELOG.md`, and publishes the GitHub
Release.

## Pre-release competitive quality bar

Right before cutting a new release, benchmark the release candidate against the
strongest real-world C++ National Weather Service / GeoJSON API clients and
HTTP SDKs. The release target is **top 2 in every applicable category**, backed
by reproducible evidence:

- **Features:** NWS endpoint coverage, GeoJSON/JSON-LD parsing accuracy,
  null-safe field handling, retry/error contracts (`std::expected`), and client
  ergonomics.
- **Testing:** deterministic offline GoogleTest fixture coverage, parse
  benchmarks (`tests/parse_benchmark.cpp`), and cross-platform CI verification
  without redundant bloat.
- **Documentation:** accurate, concise `README.md`, `CONTRIBUTING.md`,
  `CHANGELOG.md`, and runnable examples.
- **Visual aids:** use images, videos, GIFs, SVGs, and Mermaid diagrams
  wherever they clarify architecture, request flows, or workflows as much as
  reasonably possible.
- **Time/space complexity and performance:** measured JSON-LD/GeoJSON parse
  throughput, allocation bounds, and request latency under realistic payloads.
- **UI/UX, animations, and visual fidelity** *(where applicable to API reference
  docs or CLI/example output)*: clear hierarchy, scannable layout, and readable
  presentation.
- **User and contributor friendliness:** clear onboarding for both
  non-technical evaluators (supported endpoints, quick start, compiler floors)
  and developers/contributors (`make build`, `make test`, `make lint`, clear
  layered library structure).
- **System design and architecture:** clean `nws_core -> nws_http -> nws_models -> nws_api -> nws`
  layering, Pimpl ABI isolation, and uniform null-safety helpers.
- **Repository leanness and density:** high delivered value per line relative to
  total standing across the other categories—keep documentation, comments, and
  tests as short as reasonably possible without dropping real clarity or
  coverage.

Before every release, actively look for **new categories** relevant to weather
API SDKs and refresh the list of **competitors and reference examples** so
blind spots do not accumulate across releases.

## Release checklist

1. Run local gates on the release candidate:

   ```sh
   make test CMAKE_ARGS="-DNWS_BUILD_CLI=ON -DNWS_WARNINGS_AS_ERRORS=ON"
   make lint
   make docs
   make consumers
   npx --yes markdownlint-cli2 "**/*.md"
   ```

2. Confirm `CMakeLists.txt` `PROJECT_VERSION`, `docs/Doxyfile` `PROJECT_NUMBER`,
   and the root `vcpkg.json` match `X.Y.Z`. Check that `CHANGELOG.md` contains a
   populated `## [X.Y.Z]` section. Keep the README installation examples,
   Homebrew formula, vcpkg port, and registry on the last published release.
3. Merge the release preparation pull request to the default branch and confirm
   CI passes on Linux, macOS, and Windows.
4. Tag and push `vX.Y.Z`:

   ```sh
   git tag -s vX.Y.Z -m "Release X.Y.Z"
   git push origin vX.Y.Z
   ```

5. Download the published `vX.Y.Z` source archive and compute its SHA-256 and
   SHA-512 checksums. In one follow-up pull request, update the README
   installation examples, `Formula/nws-cpp.rb` URL and SHA-256, the version and
   SHA-512 in `ports/nws-cpp/`, and the registry entries in `versions/`.
6. Verify `.github/workflows/release.yml` publishes the GitHub Release with the
   expected notes and `docs.yml` deploys the updated API reference.

// Copyright (c) 2026 PredictionMarketsAI
// SPDX-License-Identifier: MIT

#include "nws/cache.hpp"
#include "nws/detail/url_encode.hpp"
#include "nws/models/alert.hpp"
#include "nws/models/cli_report.hpp"
#include "nws/models/forecast.hpp"
#include "nws/models/gridpoint.hpp"
#include "nws/models/observation.hpp"
#include "nws/units.hpp"

#include <benchmark/benchmark.h>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>

#include "alloc_counter.hpp"

namespace {

struct AllocScope {
	AllocScope() noexcept {
		nws::bench::reset_alloc_counters();
		nws::bench::set_alloc_counting(true);
	}
	~AllocScope() noexcept { nws::bench::set_alloc_counting(false); }

	[[nodiscard]] std::uint64_t count() const noexcept { return nws::bench::alloc_count(); }
	[[nodiscard]] std::uint64_t bytes() const noexcept { return nws::bench::alloc_bytes(); }
};

std::string make_gridpoint_payload() {
	std::string json;
	json.reserve(64 * 1024);
	json += R"({"@context":[],"type":"Feature",)";
	json +=
		R"("geometry":{"type":"Polygon","coordinates":[[[-97.11,39.72],[-97.11,39.74],[-97.13,39.74],[-97.13,39.72],[-97.11,39.72]]]},)";
	json += R"("properties":{"updateTime":"2026-04-12T22:46:28+00:00",)";
	json += R"("validTimes":"2026-04-12T16:00:00+00:00/P7DT12H",)";
	json += R"("gridId":"TOP","gridX":32,"gridY":81,)";
	json += R"("elevation":{"unitCode":"wmoUnit:m","value":456.8952})";

	constexpr int kPoints = 50;
	const char* layers[] = {"temperature",
							"dewpoint",
							"maxTemperature",
							"minTemperature",
							"relativeHumidity",
							"apparentTemperature",
							"skyCover",
							"windDirection",
							"windSpeed",
							"windGust",
							"probabilityOfPrecipitation",
							"quantitativePrecipitation",
							"iceAccumulation",
							"snowfallAmount"};
	const char* uoms[] = {
		"wmoUnit:degC",	   "wmoUnit:degC",	 "wmoUnit:degC",	"wmoUnit:degC",
		"wmoUnit:percent", "wmoUnit:degC",	 "wmoUnit:percent", "wmoUnit:degree_(angle)",
		"wmoUnit:km_h-1",  "wmoUnit:km_h-1", "wmoUnit:percent", "wmoUnit:mm",
		"wmoUnit:mm",	   "wmoUnit:mm"};

	const std::size_t n_layers = sizeof(layers) / sizeof(layers[0]);
	for (std::size_t li = 0; li < n_layers; ++li) {
		json += ",\"";
		json += layers[li];
		json += "\":{\"uom\":\"";
		json += uoms[li];
		json += "\",\"values\":[";
		for (int i = 0; i < kPoints; ++i) {
			char buf[160];
			std::snprintf(buf, sizeof(buf),
						  "%s{\"validTime\":\"2026-04-12T%02d:00:00+00:00/PT1H\",\"value\":%.2f}",
						  i == 0 ? "" : ",", i % 24,
						  10.0 + 5.0 * std::sin(i * 0.13 + static_cast<double>(li)));
			json += buf;
		}
		json += "]}";
	}
	json += "}}";
	return json;
}

std::string make_forecast_payload() {
	std::string json =
		R"({"type":"Feature","properties":{"updateTime":"2026-05-01T12:00:00Z","periods":[)";
	for (int i = 1; i <= 14; ++i) {
		if (i > 1) {
			json += ',';
		}
		json += R"({"number":)" + std::to_string(i) +
				R"(,"name":"Period","isDaytime":true,"temperature":74,"temperatureUnit":"F",)" +
				R"("windSpeed":"10 mph","windDirection":"S","shortForecast":"Partly Cloudy",)" +
				R"("probabilityOfPrecipitation":{"unitCode":"wmoUnit:percent","value":20}})";
	}
	json += "]}}";
	return json;
}

std::string make_alert_collection_payload() {
	std::string json = R"({"type":"FeatureCollection","features":[)";
	for (int i = 0; i < 8; ++i) {
		if (i > 0) {
			json += ',';
		}
		json +=
			R"({"id":"urn:oid:2.49.0.1.840.0.1","type":"Feature",)"
			R"("geometry":{"type":"Polygon","coordinates":[[[-97.8,30.2],[-97.6,30.2],[-97.6,30.4],[-97.8,30.4],[-97.8,30.2]]]},)"
			R"("properties":{"id":"a1","areaDesc":"Travis County","severity":"Severe","urgency":"Immediate","certainty":"Observed","event":"Severe Thunderstorm Warning","headline":"Warning issued"}})";
	}
	json += "]}";
	return json;
}

void BM_ParseGridpoint43KB(benchmark::State& state) {
	const std::string payload = make_gridpoint_payload();
	std::uint64_t total_allocs = 0;
	std::uint64_t total_alloc_bytes = 0;
	while (state.KeepRunning()) {
		AllocScope scope;
		nws::GridpointResponse resp;
		nws::Result<void> ok = nws::deserialize_gridpoint_response(payload, resp);
		benchmark::DoNotOptimize(ok);
		benchmark::DoNotOptimize(resp);
		total_allocs += scope.count();
		total_alloc_bytes += scope.bytes();
	}
	state.SetBytesProcessed(state.iterations() * static_cast<std::int64_t>(payload.size()));
	state.SetItemsProcessed(state.iterations());
	state.counters["allocs/op"] =
		benchmark::Counter(static_cast<double>(total_allocs), benchmark::Counter::kAvgIterations);
	state.counters["alloc_bytes/op"] = benchmark::Counter(static_cast<double>(total_alloc_bytes),
														  benchmark::Counter::kAvgIterations);
}

void BM_ParseForecast14Periods(benchmark::State& state) {
	const std::string payload = make_forecast_payload();
	std::uint64_t total_allocs = 0;
	while (state.KeepRunning()) {
		AllocScope scope;
		nws::ForecastResponse resp;
		nws::Result<void> ok = nws::deserialize_forecast_response(payload, resp);
		benchmark::DoNotOptimize(ok);
		benchmark::DoNotOptimize(resp);
		total_allocs += scope.count();
	}
	state.SetBytesProcessed(state.iterations() * static_cast<std::int64_t>(payload.size()));
	state.counters["allocs/op"] =
		benchmark::Counter(static_cast<double>(total_allocs), benchmark::Counter::kAvgIterations);
}

void BM_ParseAlertCollection(benchmark::State& state) {
	const std::string payload = make_alert_collection_payload();
	std::uint64_t total_allocs = 0;
	while (state.KeepRunning()) {
		AllocScope scope;
		nws::AlertCollectionResponse resp;
		nws::Result<void> ok = nws::deserialize_alert_collection(payload, resp);
		benchmark::DoNotOptimize(ok);
		benchmark::DoNotOptimize(resp);
		total_allocs += scope.count();
	}
	state.SetBytesProcessed(state.iterations() * static_cast<std::int64_t>(payload.size()));
	state.counters["allocs/op"] =
		benchmark::Counter(static_cast<double>(total_allocs), benchmark::Counter::kAvgIterations);
}

void BM_ParseCliReport(benchmark::State& state) {
	static constexpr std::string_view kSample =
		"CDUS41 KOKX 170800\nCLIMATE SUMMARY FOR MAY 16 2026\nTEMPERATURE\n"
		"  MAXIMUM   78   3:12 PM\n  MINIMUM   54   5:40 AM\nPRECIPITATION\n";
	while (state.KeepRunning()) {
		nws::Result<nws::CliReport> report = nws::parse_cli_product_text(kSample);
		benchmark::DoNotOptimize(report);
	}
	state.SetBytesProcessed(state.iterations() * static_cast<std::int64_t>(kSample.size()));
}

void BM_UrlEncodeQuery(benchmark::State& state) {
	static constexpr std::string_view kSample =
		"urn:oid:2.49.0.1.840.0.abc/2026-05-16T12:00:00+00:00?filter=TX&zone=TXZ192";
	while (state.KeepRunning()) {
		std::string encoded = nws::detail::encode_query_value(kSample);
		benchmark::DoNotOptimize(encoded);
	}
	state.SetBytesProcessed(state.iterations() * static_cast<std::int64_t>(kSample.size()));
}

void BM_UnitConversions(benchmark::State& state) {
	double value = 21.5;
	while (state.KeepRunning()) {
		std::optional<double> f = nws::convert(value, nws::Unit::DegC, nws::Unit::DegF);
		std::optional<double> mph = nws::convert(value, nws::Unit::Km_h, nws::Unit::Mi_h);
		std::optional<double> mb = nws::convert(101325.0, nws::Unit::Pascal, nws::Unit::Millibar);
		benchmark::DoNotOptimize(f);
		benchmark::DoNotOptimize(mph);
		benchmark::DoNotOptimize(mb);
		value += 0.001;
	}
	state.SetItemsProcessed(state.iterations() * 3);
}

void BM_LruCacheHit(benchmark::State& state) {
	nws::LruCache<nws::CoordinateKey, int> cache({.max_entries = 128});
	for (int i = 0; i < 64; ++i) {
		cache.put({30.0 + i * 0.01, -97.0 - i * 0.01}, i);
	}
	const nws::CoordinateKey hot{30.25, -97.25};
	while (state.KeepRunning()) {
		std::optional<int> hit = cache.get(hot);
		benchmark::DoNotOptimize(hit);
	}
	state.SetItemsProcessed(state.iterations());
}

BENCHMARK(BM_ParseGridpoint43KB);
BENCHMARK(BM_ParseForecast14Periods);
BENCHMARK(BM_ParseAlertCollection);
BENCHMARK(BM_ParseCliReport);
BENCHMARK(BM_UrlEncodeQuery);
BENCHMARK(BM_UnitConversions);
BENCHMARK(BM_LruCacheHit);

} // namespace

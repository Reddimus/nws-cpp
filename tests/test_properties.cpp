#include "nws/cache.hpp"
#include "nws/detail/url_encode.hpp"
#include "nws/geo.hpp"
#include "nws/models/alert.hpp"
#include "nws/models/point.hpp"
#include "nws/pagination.hpp"
#include "nws/units.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <gtest/gtest.h>
#include <limits>
#include <list>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <variant>
#include <vector>

namespace {

/// Deterministic SplitMix64 PRNG (zero external dependencies).
class SplitMix64 {
public:
	explicit constexpr SplitMix64(std::uint64_t seed) noexcept : state_(seed) {}

	[[nodiscard]] constexpr std::uint64_t next_u64() noexcept {
		std::uint64_t z = (state_ += 0x9e3779b97f4a7c15ULL);
		z = (z ^ (z >> 30U)) * 0xbf58476d1ce4e5b9ULL;
		z = (z ^ (z >> 27U)) * 0x94d049bb133111ebULL;
		return z ^ (z >> 31U);
	}

	[[nodiscard]] double next_uniform(double lo, double hi) noexcept {
		const double unit = static_cast<double>(next_u64() >> 11U) * (1.0 / 9007199254740992.0);
		return lo + (hi - lo) * unit;
	}

	[[nodiscard]] std::size_t next_index(std::size_t bound) noexcept {
		return static_cast<std::size_t>(next_u64() % bound);
	}

private:
	std::uint64_t state_;
};

int hex_nibble(char c) noexcept {
	if (c >= '0' && c <= '9') {
		return c - '0';
	}
	if (c >= 'A' && c <= 'F') {
		return 10 + (c - 'A');
	}
	return -1;
}

std::optional<std::string> decode_percent_strict(std::string_view encoded) {
	std::string out;
	out.reserve(encoded.size());
	for (std::size_t i = 0; i < encoded.size(); ++i) {
		const unsigned char c = static_cast<unsigned char>(encoded[i]);
		if (c == '%') {
			if (i + 2 >= encoded.size()) {
				return std::nullopt;
			}
			const int hi = hex_nibble(encoded[i + 1]);
			const int lo = hex_nibble(encoded[i + 2]);
			if (hi < 0 || lo < 0) {
				return std::nullopt;
			}
			out.push_back(static_cast<char>((hi << 4) | lo));
			i += 2;
		} else if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
				   c == '-' || c == '.' || c == '_' || c == '~') {
			out.push_back(static_cast<char>(c));
		} else {
			return std::nullopt;
		}
	}
	return out;
}

// ===== 1. Units Conversion Properties =====

TEST(PropertyTests, UnitConversionsRoundTripMonotonicAndBoundsPreserving) {
	SplitMix64 rng(0x5EED'0001ULL);

	static constexpr std::array<std::pair<nws::Unit, nws::Unit>, 10> kPairs = {{
		{nws::Unit::DegC, nws::Unit::DegF},
		{nws::Unit::DegC, nws::Unit::Kelvin},
		{nws::Unit::DegF, nws::Unit::Kelvin},
		{nws::Unit::Km_h, nws::Unit::Mi_h},
		{nws::Unit::M_s, nws::Unit::Mi_h},
		{nws::Unit::M_s, nws::Unit::Km_h},
		{nws::Unit::Knot, nws::Unit::Km_h},
		{nws::Unit::Pascal, nws::Unit::Millibar},
		{nws::Unit::Millimeter, nws::Unit::Inch},
		{nws::Unit::Meter, nws::Unit::Mile},
	}};

	for (const std::pair<nws::Unit, nws::Unit>& pair : kPairs) {
		for (int i = 0; i < 200; ++i) {
			const double lo = rng.next_uniform(-200.0, 200.0);
			const double mid = lo + rng.next_uniform(0.01, 50.0);
			const double hi = mid + rng.next_uniform(0.01, 50.0);

			// Identity conversion
			const std::optional<double> same = nws::convert(mid, pair.first, pair.first);
			ASSERT_TRUE(same.has_value());
			EXPECT_DOUBLE_EQ(*same, mid);

			// Round-trip accuracy
			const std::optional<double> forward = nws::convert(mid, pair.first, pair.second);
			ASSERT_TRUE(forward.has_value());
			const std::optional<double> back = nws::convert(*forward, pair.second, pair.first);
			ASSERT_TRUE(back.has_value());
			EXPECT_NEAR(*back, mid, 1e-4 * (1.0 + std::abs(mid)));

			// Strict monotonicity & QuantitativeValue bounds ordering
			nws::QuantitativeValue qv;
			qv.unit = pair.first;
			qv.min_value = lo;
			qv.value = mid;
			qv.max_value = hi;
			const nws::QuantitativeValue converted = qv.converted_to(pair.second);
			ASSERT_TRUE(converted.min_value.has_value());
			ASSERT_TRUE(converted.value.has_value());
			ASSERT_TRUE(converted.max_value.has_value());
			EXPECT_LT(*converted.min_value, *converted.value);
			EXPECT_LT(*converted.value, *converted.max_value);
		}
	}

	// Cross-dimension conversions must fail cleanly.
	EXPECT_FALSE(nws::convert(10.0, nws::Unit::DegC, nws::Unit::Mi_h).has_value());
	EXPECT_FALSE(nws::convert(10.0, nws::Unit::Pascal, nws::Unit::Meter).has_value());
	EXPECT_FALSE(nws::convert(10.0, nws::Unit::Unknown, nws::Unit::DegC).has_value());
}

// ===== 2. URL Encoding & Pagination Query Properties =====

TEST(PropertyTests, UrlEncodingIsBijectiveAndRfc3986Safe) {
	SplitMix64 rng(0x5EED'0002ULL);

	for (int iter = 0; iter < 500; ++iter) {
		const std::size_t len = rng.next_index(64);
		std::string raw(len, '\0');
		for (std::size_t j = 0; j < len; ++j) {
			raw[j] = static_cast<char>(rng.next_u64() & 0xFFU);
		}

		const std::string encoded = nws::detail::encode_query_value(raw);
		// No raw query delimiters or whitespace may leak through.
		EXPECT_EQ(encoded.find_first_of("&=?#/ \t\r\n"), std::string::npos);

		const std::optional<std::string> decoded = decode_percent_strict(encoded);
		ASSERT_TRUE(decoded.has_value()) << "Invalid encoding: " << encoded;
		EXPECT_EQ(*decoded, raw);

		// Pagination query building preserves cursor isolation.
		if (!raw.empty()) {
			nws::PaginationParams params;
			params.cursor = nws::Cursor{raw};
			params.limit = static_cast<std::int32_t>(rng.next_index(500) + 1);
			const std::string query = nws::build_paginated_query(params);
			const std::size_t amp = query.find('&');
			ASSERT_NE(amp, std::string::npos);
			EXPECT_EQ(query.find('&', amp + 1), std::string::npos);
			const std::string_view cursor_val = std::string_view(query).substr(7, amp - 7);
			const std::optional<std::string> round_tripped = decode_percent_strict(cursor_val);
			ASSERT_TRUE(round_tripped.has_value());
			EXPECT_EQ(*round_tripped, raw);
		}
	}
}

// ===== 3. LRU Cache Invariants =====

TEST(PropertyTests, LruCacheMatchesReferenceOracle) {
	SplitMix64 rng(0x5EED'0003ULL);
	static constexpr std::array<std::size_t, 5> kCapacities = {0, 1, 2, 5, 17};

	for (const std::size_t cap : kCapacities) {
		nws::LruCache<int, int> cache({.max_entries = cap, .ttl = std::chrono::seconds{3600}});
		std::list<int> ref_order;
		std::unordered_map<int, std::pair<int, std::list<int>::iterator>> ref_map;

		for (int step = 0; step < 600; ++step) {
			const int key = static_cast<int>(rng.next_index(24));
			const std::size_t op = rng.next_index(10);

			if (op < 4) { // put
				const int val = static_cast<int>(rng.next_u64() & 0x7FFFU);
				cache.put(key, val);
				if (cap > 0) {
					auto it = ref_map.find(key);
					if (it != ref_map.end()) {
						it->second.first = val;
						ref_order.splice(ref_order.begin(), ref_order, it->second.second);
					} else {
						ref_order.push_front(key);
						ref_map.emplace(key, std::make_pair(val, ref_order.begin()));
						if (ref_map.size() > cap) {
							ref_map.erase(ref_order.back());
							ref_order.pop_back();
						}
					}
				}
			} else if (op < 8) { // get
				const std::optional<int> actual = cache.get(key);
				auto it = ref_map.find(key);
				if (it == ref_map.end()) {
					EXPECT_FALSE(actual.has_value());
				} else {
					ref_order.splice(ref_order.begin(), ref_order, it->second.second);
					ASSERT_TRUE(actual.has_value());
					EXPECT_EQ(*actual, it->second.first);
				}
			} else if (op == 8) { // invalidate
				cache.invalidate(key);
				auto it = ref_map.find(key);
				if (it != ref_map.end()) {
					ref_order.erase(it->second.second);
					ref_map.erase(it);
				}
			} else { // clear
				cache.clear();
				ref_map.clear();
				ref_order.clear();
			}

			EXPECT_LE(cache.size(), cap);
			EXPECT_EQ(cache.size(), ref_map.size());
		}
	}
}

// ===== 4. GeoJSON Geometry & Polygon Bounds Properties =====

TEST(PropertyTests, GeoJsonPointsAndPolygonsPreserveBounds) {
	SplitMix64 rng(0x5EED'0004ULL);

	for (int iter = 0; iter < 200; ++iter) {
		const double lon = rng.next_uniform(-179.9, 179.9);
		const double lat = rng.next_uniform(-89.9, 89.9);
		const std::string point_json = std::format(
			R"({{"id":"pt","type":"Feature","geometry":{{"type":"Point","coordinates":[{:.6f},{:.6f}]}},"properties":{{"gridId":"EWX"}}}})",
			lon, lat);

		nws::PointResponse point;
		ASSERT_TRUE(nws::deserialize_point_response(point_json, point));
		ASSERT_TRUE(std::holds_alternative<nws::GeoPoint>(point.geometry));
		const nws::GeoPoint& parsed_pt = std::get<nws::GeoPoint>(point.geometry);
		EXPECT_NEAR(parsed_pt.longitude, lon, 1e-5);
		EXPECT_NEAR(parsed_pt.latitude, lat, 1e-5);

		// Generate a randomized bounding box polygon ring.
		const double min_lon = rng.next_uniform(-170.0, 160.0);
		const double min_lat = rng.next_uniform(-80.0, 70.0);
		const double max_lon = min_lon + rng.next_uniform(0.1, 10.0);
		const double max_lat = min_lat + rng.next_uniform(0.1, 10.0);

		const std::string poly_json = std::format(
			R"({{"id":"al","type":"Feature","geometry":{{"type":"Polygon","coordinates":[[[{:.5f},{:.5f}],[{:.5f},{:.5f}],[{:.5f},{:.5f}],[{:.5f},{:.5f}],[{:.5f},{:.5f}]]]}},"properties":{{"event":"Test"}}}})",
			min_lon, min_lat, max_lon, min_lat, max_lon, max_lat, min_lon, max_lat, min_lon,
			min_lat);

		nws::AlertFeature alert;
		ASSERT_TRUE(nws::deserialize_alert_feature(poly_json, alert));
		ASSERT_TRUE(std::holds_alternative<nws::GeoPolygon>(alert.geometry));
		const nws::GeoPolygon& poly = std::get<nws::GeoPolygon>(alert.geometry);
		ASSERT_EQ(poly.coordinates.size(), 1u);
		ASSERT_EQ(poly.coordinates[0].size(), 5u);

		// Ring closure and bounding-box containment.
		EXPECT_NEAR(poly.coordinates[0].front().longitude, poly.coordinates[0].back().longitude,
					1e-5);
		EXPECT_NEAR(poly.coordinates[0].front().latitude, poly.coordinates[0].back().latitude,
					1e-5);
		for (const nws::GeoPoint& vertex : poly.coordinates[0]) {
			EXPECT_GE(vertex.longitude, min_lon - 1e-4);
			EXPECT_LE(vertex.longitude, max_lon + 1e-4);
			EXPECT_GE(vertex.latitude, min_lat - 1e-4);
			EXPECT_LE(vertex.latitude, max_lat + 1e-4);
		}
	}
}

} // namespace

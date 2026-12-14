// Copyright (c) 2026 PredictionMarketsAI
// SPDX-License-Identifier: MIT
#pragma once

/// @file glaze_detail.hpp
/// @brief Internal Glaze AST-walk helpers shared across nws-cpp model TUs
///
/// NOT a public API. Lives under `src/models/` (NOT under `include/`) so it
/// is never installed. Individual model translation units reuse these small
/// primitives for null-safe field extraction, GeoJSON features/collections,
/// and JSON-LD `@graph` arrays without duplicating parse boilerplate.

#include "nws/error.hpp"
#include "nws/geo.hpp"
#include "nws/units.hpp"

#include <cstdint>
#include <glaze/glaze.hpp>
#include <glaze/json/generic.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace nws::detail {

// ===== Primitive null-safe extractors =====

[[nodiscard]] std::string get_string(const glz::generic& obj, const char* key);
[[nodiscard]] std::string get_string_or_int(const glz::generic& obj, const char* key);
[[nodiscard]] std::int32_t get_int(const glz::generic& obj, const char* key, std::int32_t def = 0);
[[nodiscard]] std::optional<double> get_optional_double(const glz::generic& obj, const char* key);
[[nodiscard]] std::optional<std::string> get_optional_string(const glz::generic& obj,
															 const char* key);
[[nodiscard]] bool get_bool(const glz::generic& obj, const char* key, bool def = false);
[[nodiscard]] std::vector<std::string> get_string_array(const glz::generic& obj, const char* key);

/// Returns the child object stored at `key`, or nullptr if missing/non-object/null.
[[nodiscard]] const glz::generic* find_object(const glz::generic& obj, const char* key);

/// Returns the child array stored at `key`, or nullptr if missing/non-array.
[[nodiscard]] const glz::generic* find_array(const glz::generic& obj, const char* key);

// ===== Domain-specific extractors =====

/// Parse a QuantitativeValue node into qv. Tolerates null and missing keys.
void parse_quantitative_value(const glz::generic& node, QuantitativeValue& qv);

/// Look up `key` as an object and parse it into `qv` if present.
void parse_qv_field(const glz::generic& obj, const char* key, QuantitativeValue& qv);

/// Parse a GeoJSON Point geometry (object with "coordinates":[lon,lat]
/// OR a bare [lon,lat] array). Returns nullopt if neither form matches.
[[nodiscard]] std::optional<GeoPoint> parse_geopoint(const glz::generic& node);

/// Parse a Geometry variant (Point / Polygon / null). Returns nullptr_t
/// when the node is null or unknown.
[[nodiscard]] Geometry parse_geometry(const glz::generic& node);

/// Parse the top-level body string into a glz::generic root.
[[nodiscard]] Result<glz::generic> parse_root(std::string_view body);

// ===== Generic envelope deserializers =====

template <typename T, typename Populate>
[[nodiscard]] Result<void> deserialize_root(std::string_view body, T& out, Populate&& populate) {
	Result<glz::generic> root = parse_root(body);
	if (!root) {
		return std::unexpected(root.error());
	}
	out = {};
	populate(*root, out);
	return {};
}

template <typename Props, typename PopulateProps>
void populate_feature(const glz::generic& node, GeoJsonFeature<Props>& out,
					  PopulateProps&& populate_props) {
	out.id = get_string(node, "id");
	std::string type = get_string(node, "type");
	out.type = type.empty() ? "Feature" : std::move(type);

	const glz::generic* geom = find_object(node, "geometry");
	if (geom != nullptr) {
		out.geometry = parse_geometry(*geom);
	}

	const glz::generic* props = find_object(node, "properties");
	if (props != nullptr) {
		populate_props(*props, out.properties);
	}
}

template <typename Props, typename PopulateProps>
[[nodiscard]] Result<void> deserialize_feature(std::string_view body, GeoJsonFeature<Props>& out,
											   PopulateProps&& populate_props) {
	return deserialize_root(body, out, [&](const glz::generic& root, GeoJsonFeature<Props>& dst) {
		populate_feature(root, dst, populate_props);
	});
}

template <typename Props, typename PopulateFeature>
[[nodiscard]] Result<void> deserialize_feature_collection(std::string_view body,
														  GeoJsonFeatureCollection<Props>& out,
														  PopulateFeature&& populate_feat) {
	return deserialize_root(body, out,
							[&](const glz::generic& root, GeoJsonFeatureCollection<Props>& dst) {
								std::string type = get_string(root, "type");
								dst.type = type.empty() ? "FeatureCollection" : std::move(type);

								const glz::generic* features = find_array(root, "features");
								if (features == nullptr) {
									return;
								}
								const glz::generic::array_t& arr = features->get_array();
								dst.features.reserve(arr.size());
								for (const glz::generic& feat : arr) {
									GeoJsonFeature<Props> item;
									populate_feat(feat, item);
									dst.features.push_back(std::move(item));
								}
							});
}

template <typename Item, typename PopulateItem>
void populate_array(const glz::generic* arr_node, std::vector<Item>& dst,
					PopulateItem&& populate_item) {
	if (arr_node == nullptr || !arr_node->is_array()) {
		return;
	}
	const glz::generic::array_t& arr = arr_node->get_array();
	dst.reserve(arr.size());
	for (const glz::generic& elem : arr) {
		Item item;
		populate_item(elem, item);
		dst.push_back(std::move(item));
	}
}

template <typename Item, typename PopulateItem>
[[nodiscard]] Result<void> deserialize_array_field(std::string_view body, const char* field,
												   std::vector<Item>& out,
												   PopulateItem&& populate_item) {
	return deserialize_root(body, out, [&](const glz::generic& root, std::vector<Item>& dst) {
		const glz::generic* arr_node =
			root.is_array() ? &root : (field != nullptr ? find_array(root, field) : nullptr);
		populate_array(arr_node, dst, populate_item);
	});
}

} // namespace nws::detail

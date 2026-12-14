// Copyright (c) 2026 PredictionMarketsAI
// SPDX-License-Identifier: MIT

#include "nws/models/radar.hpp"

#include <glaze/json/generic.hpp>
#include <string_view>
#include <variant>

#include "glaze_detail.hpp"

namespace nws {

namespace {

void populate_radar_station_properties(const glz::generic& props, RadarStationProperties& p) {
	p.id = detail::get_string(props, "id");
	p.name = detail::get_string(props, "name");
	p.station_type = detail::get_string(props, "stationType");

	std::optional<double> lat = detail::get_optional_double(props, "latitude");
	std::optional<double> lon = detail::get_optional_double(props, "longitude");
	if (lat) {
		p.latitude = *lat;
	}
	if (lon) {
		p.longitude = *lon;
	}
	detail::parse_qv_field(props, "elevation", p.elevation);
}

void populate_radar_station_feature(const glz::generic& root, RadarStationFeature& r) {
	detail::populate_feature(root, r, populate_radar_station_properties);

	const glz::generic* props = detail::find_object(root, "properties");
	if (props != nullptr && std::holds_alternative<GeoPoint>(r.geometry)) {
		const bool no_inline_lat = detail::get_optional_double(*props, "latitude") == std::nullopt;
		if (no_inline_lat) {
			const GeoPoint& gp = std::get<GeoPoint>(r.geometry);
			r.properties.latitude = gp.latitude;
			r.properties.longitude = gp.longitude;
		}
	}
}

void populate_radar_server(const glz::generic& root, RadarServerProperties& out) {
	out.id = detail::get_string(root, "id");
	out.host = detail::get_string(root, "host");
	if (out.host.empty()) {
		out.host = detail::get_string(root, "reportingHost");
	}
	if (out.host.empty()) {
		out.host = detail::get_string(root, "ingestHost");
	}
}

} // namespace

Result<void> deserialize_radar_station_feature(std::string_view body, RadarStationFeature& out) {
	return detail::deserialize_root(body, out, populate_radar_station_feature);
}

Result<void> deserialize_radar_station_collection(std::string_view body,
												  RadarStationCollectionResponse& out) {
	return detail::deserialize_feature_collection(body, out, populate_radar_station_feature);
}

Result<void> deserialize_radar_server_properties(std::string_view body,
												 RadarServerProperties& out) {
	return detail::deserialize_root(body, out, populate_radar_server);
}

Result<void> deserialize_radar_server_collection(std::string_view body,
												 std::vector<RadarServerProperties>& out) {
	return detail::deserialize_array_field(body, "@graph", out, populate_radar_server);
}

} // namespace nws

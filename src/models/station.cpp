// Copyright (c) 2026 PredictionMarketsAI
// SPDX-License-Identifier: MIT

#include "nws/models/station.hpp"

#include <glaze/json/generic.hpp>
#include <string_view>

#include "glaze_detail.hpp"

namespace nws {

namespace {

void populate_station_properties(const glz::generic& props, StationProperties& p) {
	p.id = detail::get_string(props, "@id");
	p.station_identifier = detail::get_string(props, "stationIdentifier");
	p.name = detail::get_string(props, "name");
	p.time_zone = detail::get_string(props, "timeZone");
	p.forecast_url = detail::get_string(props, "forecast");
	p.county_url = detail::get_string(props, "county");
	p.fire_weather_zone_url = detail::get_string(props, "fireWeatherZone");
	detail::parse_qv_field(props, "elevation", p.elevation);
}

} // namespace

Result<void> deserialize_station_response(std::string_view body, StationResponse& out) {
	return detail::deserialize_feature(body, out, populate_station_properties);
}

Result<void> deserialize_station_collection(std::string_view body, StationCollectionResponse& out) {
	return detail::deserialize_feature_collection(
		body, out, [](const glz::generic& node, StationResponse& station) {
			detail::populate_feature(node, station, populate_station_properties);
		});
}

} // namespace nws

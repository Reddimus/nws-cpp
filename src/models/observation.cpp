// Copyright (c) 2026 PredictionMarketsAI
// SPDX-License-Identifier: MIT

#include "nws/models/observation.hpp"

#include <glaze/json/generic.hpp>
#include <string_view>
#include <utility>

#include "glaze_detail.hpp"

namespace nws {

namespace {

void populate_observation_properties(const glz::generic& props, ObservationProperties& p) {
	p.id = detail::get_string(props, "@id");
	p.station_url = detail::get_string(props, "station");
	p.station_id = detail::get_string(props, "stationId");
	p.station_name = detail::get_string(props, "stationName");
	p.timestamp = detail::get_string(props, "timestamp");
	p.raw_message = detail::get_string(props, "rawMessage");
	p.text_description = detail::get_string(props, "textDescription");
	p.icon = detail::get_string(props, "icon");

	detail::parse_qv_field(props, "elevation", p.elevation);
	detail::parse_qv_field(props, "temperature", p.temperature);
	detail::parse_qv_field(props, "dewpoint", p.dewpoint);
	detail::parse_qv_field(props, "windDirection", p.wind_direction);
	detail::parse_qv_field(props, "windSpeed", p.wind_speed);
	detail::parse_qv_field(props, "windGust", p.wind_gust);
	detail::parse_qv_field(props, "barometricPressure", p.barometric_pressure);
	detail::parse_qv_field(props, "seaLevelPressure", p.sea_level_pressure);
	detail::parse_qv_field(props, "visibility", p.visibility);
	detail::parse_qv_field(props, "relativeHumidity", p.relative_humidity);
	detail::parse_qv_field(props, "windChill", p.wind_chill);
	detail::parse_qv_field(props, "heatIndex", p.heat_index);
	detail::parse_qv_field(props, "precipitationLastHour", p.precipitation_last_hour);
	detail::parse_qv_field(props, "precipitationLast3Hours", p.precipitation_last_3_hours);
	detail::parse_qv_field(props, "precipitationLast6Hours", p.precipitation_last_6_hours);
	detail::parse_qv_field(props, "maxTemperatureLast24Hours", p.max_temperature_last_24_hours);
	detail::parse_qv_field(props, "minTemperatureLast24Hours", p.min_temperature_last_24_hours);

	const glz::generic* clouds = detail::find_array(props, "cloudLayers");
	if (clouds == nullptr) {
		return;
	}
	const glz::generic::array_t& arr = clouds->get_array();
	p.cloud_layers.reserve(arr.size());
	for (const glz::generic& cl_json : arr) {
		CloudLayer cl;
		detail::parse_qv_field(cl_json, "base", cl.base);
		cl.amount = detail::get_string(cl_json, "amount");
		p.cloud_layers.push_back(std::move(cl));
	}
}

} // namespace

Result<void> deserialize_observation_response(std::string_view body, ObservationResponse& out) {
	return detail::deserialize_feature(body, out, populate_observation_properties);
}

Result<void> deserialize_observation_collection(std::string_view body,
												ObservationCollectionResponse& out) {
	return detail::deserialize_feature_collection(
		body, out, [](const glz::generic& node, ObservationResponse& obs) {
			detail::populate_feature(node, obs, populate_observation_properties);
		});
}

} // namespace nws

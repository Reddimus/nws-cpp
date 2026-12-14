// Copyright (c) 2026 PredictionMarketsAI
// SPDX-License-Identifier: MIT

#include "nws/models/zone.hpp"

#include <glaze/json/generic.hpp>
#include <string_view>
#include <utility>

#include "glaze_detail.hpp"

namespace nws {

namespace {

void populate_zone_properties(const glz::generic& props, ZoneProperties& p) {
	p.id = detail::get_string(props, "@id");
	p.type = detail::get_string(props, "@type");
	p.name = detail::get_string(props, "name");
	p.state = detail::get_string(props, "state");
	p.forecast_offices = detail::get_string_array(props, "forecastOffices");
	p.observation_stations = detail::get_string_array(props, "observationStations");
}

void populate_zone_forecast_period(const glz::generic& node, ZoneForecastPeriod& p) {
	p.number = detail::get_int(node, "number");
	p.name = detail::get_string(node, "name");
	p.detailed_forecast = detail::get_string(node, "detailedForecast");
}

} // namespace

Result<void> deserialize_zone_feature(std::string_view body, ZoneFeature& out) {
	return detail::deserialize_feature(body, out, populate_zone_properties);
}

Result<void> deserialize_zone_collection(std::string_view body, ZoneCollectionResponse& out) {
	return detail::deserialize_feature_collection(
		body, out, [](const glz::generic& node, ZoneFeature& zone) {
			detail::populate_feature(node, zone, populate_zone_properties);
		});
}

Result<void> deserialize_zone_forecast(std::string_view body, ZoneForecastProperties& out) {
	return detail::deserialize_root(
		body, out, [](const glz::generic& root, ZoneForecastProperties& dst) {
			const glz::generic* props = detail::find_object(root, "properties");
			const glz::generic& target = props != nullptr ? *props : root;
			dst.zone = detail::get_string_array(target, "zone");
			if (dst.zone.empty()) {
				std::string single = detail::get_string(target, "zone");
				if (!single.empty()) {
					dst.zone.push_back(std::move(single));
				}
			}

			const glz::generic* periods = detail::find_array(target, "periods");
			detail::populate_array(periods, dst.periods, populate_zone_forecast_period);
		});
}

} // namespace nws

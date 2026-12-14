// Copyright (c) 2026 PredictionMarketsAI
// SPDX-License-Identifier: MIT

#include "nws/models/forecast.hpp"

#include <array>
#include <charconv>
#include <cmath>
#include <glaze/json/generic.hpp>
#include <string>
#include <string_view>

#include "glaze_detail.hpp"

namespace nws {

namespace {

void populate_forecast_period(const glz::generic& node, ForecastPeriod& p) {
	p.number = detail::get_int(node, "number");
	p.name = detail::get_string(node, "name");
	p.start_time = detail::get_string(node, "startTime");
	p.end_time = detail::get_string(node, "endTime");
	p.is_daytime = detail::get_bool(node, "isDaytime", true);
	p.temperature = detail::get_int(node, "temperature");
	p.temperature_unit = detail::get_string(node, "temperatureUnit");
	p.temperature_trend = detail::get_optional_string(node, "temperatureTrend");
	detail::parse_qv_field(node, "probabilityOfPrecipitation", p.probability_of_precipitation);

	// NWS returns windSpeed as text or a QuantitativeValue.
	if (node.is_object()) {
		glz::generic::object_t::const_iterator ws_it = node.get_object().find("windSpeed");
		if (ws_it != node.get_object().end()) {
			const glz::generic& ws = ws_it->second;
			if (ws.is_string()) {
				p.wind_speed = ws.get<std::string>();
			} else if (ws.is_object()) {
				std::optional<double> v = detail::get_optional_double(ws, "value");
				std::string unit = detail::get_string(ws, "unitCode");
				if (v && std::isfinite(*v)) {
					std::array<char, 64> buffer{};
					const std::to_chars_result rendered =
						std::to_chars(buffer.data(), buffer.data() + buffer.size(), *v);
					if (rendered.ec != std::errc{}) {
						return;
					}
					p.wind_speed.assign(buffer.data(), rendered.ptr);
					if (!unit.empty()) {
						p.wind_speed += ' ';
						p.wind_speed += unit;
					}
				}
			}
		}
	}

	p.wind_direction = detail::get_string(node, "windDirection");
	p.icon = detail::get_string(node, "icon");
	p.short_forecast = detail::get_string(node, "shortForecast");
	p.detailed_forecast = detail::get_string(node, "detailedForecast");
}

void populate_forecast_properties(const glz::generic& props, ForecastProperties& p) {
	p.update_time = detail::get_string(props, "updateTime");
	p.generated_at = detail::get_string(props, "generatedAt");
	detail::parse_qv_field(props, "elevation", p.elevation);

	const glz::generic* periods = detail::find_array(props, "periods");
	if (periods != nullptr) {
		const glz::generic::array_t& arr = periods->get_array();
		p.periods.reserve(arr.size());
		for (const glz::generic& period_json : arr) {
			ForecastPeriod period;
			populate_forecast_period(period_json, period);
			p.periods.push_back(std::move(period));
		}
	}
}

} // namespace

Result<void> deserialize_forecast_response(std::string_view body, ForecastResponse& out) {
	return detail::deserialize_feature(body, out, populate_forecast_properties);
}

} // namespace nws

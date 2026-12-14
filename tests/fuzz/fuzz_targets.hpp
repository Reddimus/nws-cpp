#pragma once

/// @file fuzz_targets.hpp
/// @brief Shared entry points invoked by both libFuzzer harnesses and CTest corpus replay.

#include "nws/detail/url_encode.hpp"
#include "nws/error.hpp"
#include "nws/models/alert.hpp"
#include "nws/models/aviation.hpp"
#include "nws/models/cli_report.hpp"
#include "nws/models/common.hpp"
#include "nws/models/forecast.hpp"
#include "nws/models/glossary.hpp"
#include "nws/models/gridpoint.hpp"
#include "nws/models/nbp_bulletin.hpp"
#include "nws/models/observation.hpp"
#include "nws/models/office.hpp"
#include "nws/models/point.hpp"
#include "nws/models/product.hpp"
#include "nws/models/radar.hpp"
#include "nws/models/station.hpp"
#include "nws/models/zone.hpp"
#include "nws/pagination.hpp"
#include "nws/units.hpp"

#include <array>
#include <cstdint>
#include <cstdlib>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace nws::fuzz {

inline void run_models(std::string_view input) {
	if (input.empty()) {
		return;
	}
	constexpr std::uint8_t kBuckets = 20;
	const std::uint8_t raw_tag = static_cast<std::uint8_t>(input.front());
	const std::uint8_t selector = raw_tag % kBuckets;
	const std::string_view payload = raw_tag < kBuckets ? input.substr(1) : input;

	switch (selector) {
		case 0: {
			AlertFeature out;
			(void)deserialize_alert_feature(payload, out);
			break;
		}
		case 1: {
			AlertCollectionResponse out;
			(void)deserialize_alert_collection(payload, out);
			break;
		}
		case 2: {
			AlertActiveCount out;
			(void)deserialize_alert_active_count(payload, out);
			break;
		}
		case 3: {
			ForecastResponse out;
			(void)deserialize_forecast_response(payload, out);
			break;
		}
		case 4: {
			ObservationResponse out;
			(void)deserialize_observation_response(payload, out);
			break;
		}
		case 5: {
			ObservationCollectionResponse out;
			(void)deserialize_observation_collection(payload, out);
			break;
		}
		case 6: {
			PointResponse out;
			(void)deserialize_point_response(payload, out);
			break;
		}
		case 7: {
			GridpointResponse out;
			(void)deserialize_gridpoint_response(payload, out);
			break;
		}
		case 8: {
			SigmetFeature out;
			(void)deserialize_sigmet_feature(payload, out);
			break;
		}
		case 9: {
			SigmetCollectionResponse out;
			(void)deserialize_sigmet_collection(payload, out);
			break;
		}
		case 10: {
			CWAFeature out;
			(void)deserialize_cwa_feature(payload, out);
			break;
		}
		case 11: {
			CWACollectionResponse out;
			(void)deserialize_cwa_collection(payload, out);
			break;
		}
		case 12: {
			RadarStationFeature out;
			(void)deserialize_radar_station_feature(payload, out);
			break;
		}
		case 13: {
			RadarStationCollectionResponse out;
			(void)deserialize_radar_station_collection(payload, out);
			break;
		}
		case 14: {
			RadarServerProperties single;
			(void)deserialize_radar_server_properties(payload, single);
			std::vector<RadarServerProperties> list;
			(void)deserialize_radar_server_collection(payload, list);
			break;
		}
		case 15: {
			ProductProperties single;
			(void)deserialize_product_properties(payload, single);
			std::vector<ProductProperties> list;
			(void)deserialize_product_collection(payload, list);
			ProductTypeProperties single_type;
			(void)deserialize_product_type_properties(payload, single_type);
			std::vector<ProductTypeProperties> types;
			(void)deserialize_product_type_collection(payload, types);
			std::map<std::string, std::string> locations;
			(void)deserialize_product_location_collection(payload, locations);
			break;
		}
		case 16: {
			ZoneFeature zone;
			(void)deserialize_zone_feature(payload, zone);
			ZoneCollectionResponse zones;
			(void)deserialize_zone_collection(payload, zones);
			ZoneForecastProperties forecast;
			(void)deserialize_zone_forecast(payload, forecast);
			break;
		}
		case 17: {
			StationResponse station;
			(void)deserialize_station_response(payload, station);
			StationCollectionResponse stations;
			(void)deserialize_station_collection(payload, stations);
			break;
		}
		case 18: {
			OfficeProperties office;
			(void)deserialize_office_properties(payload, office);
			HeadlineProperties headline;
			(void)deserialize_headline_properties(payload, headline);
			std::vector<HeadlineProperties> headlines;
			(void)deserialize_headline_collection(payload, headlines);
			OfficeBriefing briefing;
			(void)deserialize_office_briefing(payload, briefing);
			std::vector<OfficeWeatherStory> stories;
			(void)deserialize_office_weather_stories(payload, stories);
			break;
		}
		default: {
			GlossaryResponse glossary;
			(void)deserialize_glossary_response(payload, glossary);
			QuantitativeValue qv;
			(void)deserialize_quantitative_value(payload, qv);
			std::map<std::string, std::string> icons;
			(void)deserialize_icons_summary(payload, icons);
			break;
		}
	}
}

inline void run_error(std::string_view input) {
	static constexpr std::array<int, 8> kStatuses = {200, 400, 404, 429, 500, 502, 503, 599};
	if (input.empty()) {
		(void)Error::from_response(500, "");
		return;
	}
	const std::size_t idx = static_cast<std::uint8_t>(input.front()) % kStatuses.size();
	const int status = kStatuses[idx];
	const std::string_view rest = input.substr(1);
	const std::size_t split = rest.find('\n');
	std::string corr;
	std::string body;
	if (split != std::string_view::npos && split < 64) {
		corr.assign(rest.substr(0, split));
		body.assign(rest.substr(split + 1));
	} else {
		body.assign(rest);
	}
	const Error err = Error::from_response(status, body, corr);
	if (err.message.empty()) {
		std::abort();
	}
	(void)to_string(err.code);
}

inline void run_url_pagination(std::string_view input) {
	const std::string encoded = detail::encode_query_value(input);
	// Every encoded character must be RFC 3986 unreserved or part of %XX.
	for (std::size_t i = 0; i < encoded.size(); ++i) {
		const unsigned char c = static_cast<unsigned char>(encoded[i]);
		if (c == '%') {
			if (i + 2 >= encoded.size()) {
				std::abort();
			}
			i += 2;
		} else if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
					 c == '-' || c == '.' || c == '_' || c == '~')) {
			std::abort();
		}
	}

	PaginationParams params;
	params.cursor = Cursor{std::string(input)};
	if (!input.empty()) {
		params.limit = static_cast<std::int32_t>(static_cast<std::uint8_t>(input.front()));
	}
	const std::string query = build_paginated_query(params);
	(void)query;

	// Split input on '\n' into a finite sequence of cursors and verify PaginatedIterator
	// terminates.
	std::vector<std::string> cursors;
	std::size_t pos = 0;
	while (pos < input.size() && cursors.size() < 8) {
		const std::size_t nl = input.find('\n', pos);
		const std::size_t end = (nl == std::string_view::npos) ? input.size() : nl;
		cursors.emplace_back(input.substr(pos, end - pos));
		pos = (nl == std::string_view::npos) ? input.size() : nl + 1;
	}
	std::size_t step = 0;
	PaginatedIterator<int> iter(
		[&](const PaginationParams&) -> Result<PaginatedResponse<int>> {
			PaginatedResponse<int> page;
			page.data.push_back(static_cast<int>(step));
			if (step < cursors.size()) {
				page.next_cursor = Cursor{cursors[step]};
				++step;
			}
			return page;
		},
		params);
	(void)iter.collect_all();
	(void)parse_unit_code(input);
}

inline void run_text_products(std::string_view input) {
	(void)parse_cli_product_text(input);
	(void)parse_iem_cli_json(input);
	(void)parse_nbp_bulletin(input);
}

} // namespace nws::fuzz

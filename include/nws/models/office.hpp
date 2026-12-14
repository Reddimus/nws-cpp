#pragma once

/// @file office.hpp
/// @brief Weather Forecast Office, headline, briefing, and weather story models.

#include "nws/error.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace nws {

/// Properties for a Weather Forecast Office
struct OfficeProperties {
	std::string id;
	std::string name;
	std::string address;
	std::string telephone;
	std::string fax_number;
	std::string email;
	std::string nws_region;
	std::string parent_org;
	std::vector<std::string> responsible_counties;
};

/// Properties for an office headline
struct HeadlineProperties {
	std::string id;
	std::string office_id;
	std::string title;
	std::string summary;
	std::string content;
	std::string link;
	std::string issuance_time;
};

/// Metadata for an NWS Connect document (briefing or weather story base)
struct OfficeDocumentMetadata {
	std::string id;
	std::string start_time;
	std::string end_time;
	std::string update_time;
	std::string title;
	std::string description;
	bool priority{false};
	std::string download;
};

/// Active office briefing metadata (`/offices/{officeId}/briefing`)
using OfficeBriefing = OfficeDocumentMetadata;

/// Active weather story entry (`/offices/{officeId}/weatherstories`)
struct OfficeWeatherStory {
	OfficeDocumentMetadata document;
	std::string alt_text;
	std::int32_t order{0};
};

[[nodiscard]] Result<void> deserialize_office_properties(std::string_view body,
														 OfficeProperties& out);
[[nodiscard]] Result<void> deserialize_headline_properties(std::string_view body,
														   HeadlineProperties& out);
[[nodiscard]] Result<void> deserialize_headline_collection(std::string_view body,
														   std::vector<HeadlineProperties>& out);
[[nodiscard]] Result<void> deserialize_office_briefing(std::string_view body, OfficeBriefing& out);
[[nodiscard]] Result<void> deserialize_office_weather_stories(std::string_view body,
															  std::vector<OfficeWeatherStory>& out);

} // namespace nws

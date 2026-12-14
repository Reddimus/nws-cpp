// Copyright (c) 2026 PredictionMarketsAI
// SPDX-License-Identifier: MIT

#include "nws/models/office.hpp"

#include <glaze/json/generic.hpp>
#include <string>
#include <string_view>

#include "glaze_detail.hpp"

namespace nws {

namespace {

std::string extract_office_address(const glz::generic& root) {
	std::string plain = detail::get_string(root, "address");
	if (!plain.empty()) {
		return plain;
	}
	const glz::generic* addr = detail::find_object(root, "address");
	if (addr == nullptr) {
		return {};
	}
	std::string out = detail::get_string(*addr, "streetAddress");
	const std::string city = detail::get_string(*addr, "addressLocality");
	const std::string state = detail::get_string(*addr, "addressRegion");
	const std::string postal = detail::get_string(*addr, "postalCode");
	if (!city.empty()) {
		if (!out.empty()) {
			out += ", ";
		}
		out += city;
	}
	if (!state.empty()) {
		if (!out.empty()) {
			out += ", ";
		}
		out += state;
	}
	if (!postal.empty()) {
		if (!out.empty()) {
			out += ' ';
		}
		out += postal;
	}
	return out;
}

void populate_office(const glz::generic& root, OfficeProperties& out) {
	out.id = detail::get_string(root, "id");
	out.name = detail::get_string(root, "name");
	out.address = extract_office_address(root);
	out.telephone = detail::get_string(root, "telephone");
	out.fax_number = detail::get_string(root, "faxNumber");
	out.email = detail::get_string(root, "email");
	out.nws_region = detail::get_string(root, "nwsRegion");
	out.parent_org = detail::get_string(root, "parentOrganization");
	out.responsible_counties = detail::get_string_array(root, "responsibleCounties");
}

void populate_headline(const glz::generic& root, HeadlineProperties& out) {
	out.id = detail::get_string(root, "id");
	out.office_id = detail::get_string(root, "office");
	out.title = detail::get_string(root, "title");
	out.summary = detail::get_string(root, "summary");
	out.content = detail::get_string(root, "content");
	out.link = detail::get_string(root, "link");
	out.issuance_time = detail::get_string(root, "issuanceTime");
}

void populate_document_metadata(const glz::generic& root, OfficeDocumentMetadata& out) {
	out.id = detail::get_string(root, "id");
	out.start_time = detail::get_string(root, "startTime");
	out.end_time = detail::get_string(root, "endTime");
	out.update_time = detail::get_string(root, "updateTime");
	out.title = detail::get_string(root, "title");
	out.description = detail::get_string(root, "description");
	out.priority = detail::get_bool(root, "priority", false);
	out.download = detail::get_string(root, "download");
}

void populate_weather_story(const glz::generic& root, OfficeWeatherStory& out) {
	populate_document_metadata(root, out.document);
	out.alt_text = detail::get_string(root, "altText");
	out.order = detail::get_int(root, "order");
}

} // namespace

Result<void> deserialize_office_properties(std::string_view body, OfficeProperties& out) {
	return detail::deserialize_root(body, out, populate_office);
}

Result<void> deserialize_headline_properties(std::string_view body, HeadlineProperties& out) {
	return detail::deserialize_root(body, out, populate_headline);
}

Result<void> deserialize_headline_collection(std::string_view body,
											 std::vector<HeadlineProperties>& out) {
	return detail::deserialize_array_field(body, "@graph", out, populate_headline);
}

Result<void> deserialize_office_briefing(std::string_view body, OfficeBriefing& out) {
	return detail::deserialize_root(body, out, [](const glz::generic& root, OfficeBriefing& dst) {
		const glz::generic* wrapped = detail::find_object(root, "briefing");
		populate_document_metadata(wrapped != nullptr ? *wrapped : root, dst);
	});
}

Result<void> deserialize_office_weather_stories(std::string_view body,
												std::vector<OfficeWeatherStory>& out) {
	return detail::deserialize_root(
		body, out, [](const glz::generic& root, std::vector<OfficeWeatherStory>& dst) {
			const glz::generic* stories = nullptr;
			if (root.is_array()) {
				stories = &root;
			} else {
				stories = detail::find_array(root, "stories");
				if (stories == nullptr) {
					stories = detail::find_array(root, "@graph");
				}
			}
			if (stories == nullptr) {
				return;
			}
			detail::populate_array(stories, dst, populate_weather_story);
		});
}

} // namespace nws

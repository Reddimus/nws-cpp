// Copyright (c) 2026 PredictionMarketsAI
// SPDX-License-Identifier: MIT

#include "nws/models/aviation.hpp"

#include <glaze/json/generic.hpp>
#include <string_view>

#include "glaze_detail.hpp"

namespace nws {

namespace {

std::string first_non_empty(const glz::generic& props, const char* primary, const char* fallback) {
	std::string value = detail::get_string(props, primary);
	return value.empty() ? detail::get_string(props, fallback) : value;
}

void populate_sigmet_properties(const glz::generic& props, SigmetProperties& p) {
	p.id = detail::get_string(props, "id");
	p.atsu = detail::get_string(props, "atsu");
	p.sequence = detail::get_string_or_int(props, "sequence");
	p.phenomenon = detail::get_string(props, "phenomenon");
	p.valid_time_from = first_non_empty(props, "validTimeFrom", "start");
	p.valid_time_to = first_non_empty(props, "validTimeTo", "end");
}

void populate_cwa_properties(const glz::generic& props, CWAProperties& p) {
	p.id = detail::get_string(props, "id");
	p.cwsu = detail::get_string(props, "cwsu");
	p.sequence = detail::get_string_or_int(props, "sequence");
	p.text = detail::get_string(props, "text");
	p.valid_time_from = first_non_empty(props, "validTimeFrom", "start");
	p.valid_time_to = first_non_empty(props, "validTimeTo", "end");
}

} // namespace

Result<void> deserialize_sigmet_feature(std::string_view body, SigmetFeature& out) {
	return detail::deserialize_feature(body, out, populate_sigmet_properties);
}

Result<void> deserialize_sigmet_collection(std::string_view body, SigmetCollectionResponse& out) {
	return detail::deserialize_feature_collection(
		body, out, [](const glz::generic& node, SigmetFeature& feat) {
			detail::populate_feature(node, feat, populate_sigmet_properties);
		});
}

Result<void> deserialize_cwa_feature(std::string_view body, CWAFeature& out) {
	return detail::deserialize_feature(body, out, populate_cwa_properties);
}

Result<void> deserialize_cwa_collection(std::string_view body, CWACollectionResponse& out) {
	return detail::deserialize_feature_collection(
		body, out, [](const glz::generic& node, CWAFeature& feat) {
			detail::populate_feature(node, feat, populate_cwa_properties);
		});
}

} // namespace nws

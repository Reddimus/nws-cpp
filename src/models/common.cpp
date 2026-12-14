// Copyright (c) 2026 PredictionMarketsAI
// SPDX-License-Identifier: MIT

#include "nws/models/common.hpp"

#include <glaze/json/generic.hpp>
#include <map>
#include <string>
#include <string_view>

#include "glaze_detail.hpp"

namespace nws {

Result<void> deserialize_quantitative_value(std::string_view body, QuantitativeValue& out) {
	return detail::deserialize_root(body, out, detail::parse_quantitative_value);
}

Result<void> deserialize_icons_summary(std::string_view body,
									   std::map<std::string, std::string>& out) {
	return detail::deserialize_root(
		body, out, [](const glz::generic& root, std::map<std::string, std::string>& dst) {
			const glz::generic* icons = detail::find_object(root, "icons");
			if (icons == nullptr) {
				return;
			}
			for (const auto& [code, info] : icons->get_object()) {
				dst[code] = detail::get_string(info, "description");
			}
		});
}

} // namespace nws

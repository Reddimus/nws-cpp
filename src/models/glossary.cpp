// Copyright (c) 2026 PredictionMarketsAI
// SPDX-License-Identifier: MIT

#include "nws/models/glossary.hpp"

#include <glaze/json/generic.hpp>
#include <string_view>

#include "glaze_detail.hpp"

namespace nws {

Result<void> deserialize_glossary_response(std::string_view body, GlossaryResponse& out) {
	out = {};
	return detail::deserialize_array_field(
		body, "glossary", out.glossary, [](const glz::generic& node, GlossaryTerm& term) {
			term.term = detail::get_string(node, "term");
			term.definition = detail::get_string(node, "definition");
		});
}

} // namespace nws

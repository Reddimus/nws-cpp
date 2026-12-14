#pragma once

/// @file common.hpp
/// @brief Shared response containers and common deserializers.

#include "nws/error.hpp"
#include "nws/units.hpp"

#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace nws {

/// Response payload for raw JSON-LD, XML/SSML, or binary endpoints.
struct RawResponse {
	std::string body;
	std::string content_type;
	std::vector<std::pair<std::string, std::string>> headers;
};

/// Deserialize a QuantitativeValue JSON object; successful parses replace `out`.
[[nodiscard]] Result<void> deserialize_quantitative_value(std::string_view body,
														  QuantitativeValue& out);

/// Deserialize the `/icons` summary JSON into a map of icon code -> description.
[[nodiscard]] Result<void> deserialize_icons_summary(std::string_view body,
													 std::map<std::string, std::string>& out);

} // namespace nws

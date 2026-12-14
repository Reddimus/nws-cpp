// Copyright (c) 2026 PredictionMarketsAI
// SPDX-License-Identifier: MIT

#include "nws/models/product.hpp"

#include <glaze/json/generic.hpp>
#include <map>
#include <string>
#include <string_view>

#include "glaze_detail.hpp"

namespace nws {

namespace {

void populate_product(const glz::generic& root, ProductProperties& out) {
	out.id = detail::get_string(root, "id");
	out.wmo_collective_id = detail::get_string(root, "wmoCollectiveId");
	out.issuing_office = detail::get_string(root, "issuingOffice");
	out.issuance_time = detail::get_string(root, "issuanceTime");
	out.product_code = detail::get_string(root, "productCode");
	out.product_name = detail::get_string(root, "productName");
	out.product_text = detail::get_string(root, "productText");
}

void populate_product_type(const glz::generic& root, ProductTypeProperties& out) {
	out.type_id = detail::get_string(root, "productCode");
	out.type_name = detail::get_string(root, "productName");
}

} // namespace

Result<void> deserialize_product_properties(std::string_view body, ProductProperties& out) {
	return detail::deserialize_root(body, out, populate_product);
}

Result<void> deserialize_product_collection(std::string_view body,
											std::vector<ProductProperties>& out) {
	return detail::deserialize_array_field(body, "@graph", out, populate_product);
}

Result<void> deserialize_product_type_properties(std::string_view body,
												 ProductTypeProperties& out) {
	return detail::deserialize_root(body, out, populate_product_type);
}

Result<void> deserialize_product_type_collection(std::string_view body,
												 std::vector<ProductTypeProperties>& out) {
	return detail::deserialize_array_field(body, "@graph", out, populate_product_type);
}

Result<void> deserialize_product_location_collection(std::string_view body,
													 std::map<std::string, std::string>& out) {
	return detail::deserialize_root(
		body, out, [](const glz::generic& root, std::map<std::string, std::string>& dst) {
			const glz::generic* locs = detail::find_object(root, "locations");
			if (locs == nullptr) {
				return;
			}
			for (const auto& [code, name] : locs->get_object()) {
				dst[code] = name.is_string() ? name.get<std::string>() : std::string{};
			}
		});
}

} // namespace nws

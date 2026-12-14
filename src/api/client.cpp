#include "nws/api.hpp"
#include "nws/detail/url_encode.hpp"

#include <algorithm>
#include <cmath>
#include <format>
#include <glaze/json/generic.hpp>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

#include "models/glaze_detail.hpp"

namespace nws {

struct NWSClient::Impl {
	HttpClient http;
	RateLimiter rate_limiter;
	RetryPolicy retry_policy;
	std::optional<LruCache<CoordinateKey, PointResponse>> points_cache;

	explicit Impl(Config config)
		: http(std::move(config.http)), rate_limiter(config.rate_limit),
		  retry_policy(config.retry) {
		if (config.enable_cache) {
			points_cache.emplace(LruCache<CoordinateKey, PointResponse>::Config{
				.max_entries = config.cache.max_entries, .ttl = config.cache.ttl});
		}
	}

	[[nodiscard]] Result<HttpResponse> get(std::string_view path, std::string_view accept = {}) {
		return with_retry(
			[&]() -> Result<HttpResponse> {
				if (!rate_limiter.acquire()) {
					return std::unexpected(
						Error::rate_limited("Timed out waiting for an NWS request token"));
				}
				return http.get(path, accept);
			},
			retry_policy);
	}

	[[nodiscard]] static std::string find_header_ci(const HttpResponse& resp,
													std::string_view target_lower) {
		for (const auto& [k, v] : resp.headers) {
			if (k.size() == target_lower.size() &&
				std::equal(k.begin(), k.end(), target_lower.begin(), [](char a, char b) {
					return (a >= 'A' && a <= 'Z' ? a + ('a' - 'A') : a) == b;
				})) {
				return v;
			}
		}
		return {};
	}

	[[nodiscard]] static Result<HttpResponse> perform_get_ok(Impl* impl, std::string_view path,
															 std::string_view accept) {
		if (impl == nullptr) {
			return std::unexpected(Error::invalid_request("NWSClient has been moved from"));
		}
		Result<HttpResponse> http_result = impl->get(path, accept);
		if (!http_result) {
			return std::unexpected(http_result.error());
		}
		if (http_result->status_code != 200) {
			return std::unexpected(
				Error::from_response(http_result->status_code, http_result->body,
									 find_header_ci(*http_result, "x-correlation-id")));
		}
		return std::move(*http_result);
	}

	template <typename T, typename Decode>
	[[nodiscard]] static Result<T> fetch_decoded(Impl* impl, std::string_view path, Decode&& decode,
												 std::string_view accept = {}) {
		Result<HttpResponse> resp = perform_get_ok(impl, path, accept);
		if (!resp) {
			return std::unexpected(resp.error());
		}
		T out{};
		Result<void> parsed = decode(resp->body, out);
		if (!parsed) {
			return std::unexpected(parsed.error());
		}
		return out;
	}

	[[nodiscard]] static Result<RawResponse> fetch_raw(Impl* impl, std::string_view path,
													   std::string_view accept = {},
													   bool validate_json = false) {
		Result<HttpResponse> resp = perform_get_ok(impl, path, accept);
		if (!resp) {
			return std::unexpected(resp.error());
		}
		if (validate_json) {
			Result<glz::generic> root = detail::parse_root(resp->body);
			if (!root) {
				return std::unexpected(root.error());
			}
		}
		RawResponse out;
		out.content_type = find_header_ci(*resp, "content-type");
		out.body = std::move(resp->body);
		out.headers = std::move(resp->headers);
		return out;
	}
};

namespace {

std::string enc(std::string_view segment) {
	return detail::encode_query_value(segment);
}

class QueryBuilder {
public:
	QueryBuilder& add(std::string_view key, const std::optional<std::string>& value) {
		if (value) {
			add_encoded(key, detail::encode_query_value(*value));
		}
		return *this;
	}

	QueryBuilder& add(std::string_view key, const std::optional<std::int32_t>& value) {
		if (value) {
			add_encoded(key, std::to_string(*value));
		}
		return *this;
	}

	QueryBuilder& add(std::string_view key, const std::optional<bool>& value) {
		if (value) {
			add_encoded(key, *value ? "true" : "false");
		}
		return *this;
	}

	QueryBuilder& add(std::string_view key, const std::optional<std::vector<std::string>>& values) {
		if (!values || values->empty()) {
			return *this;
		}
		std::string joined;
		for (std::size_t i = 0; i < values->size(); ++i) {
			if (i > 0) {
				joined += ',';
			}
			joined += detail::encode_query_value((*values)[i]);
		}
		add_encoded(key, joined);
		return *this;
	}

	QueryBuilder& add_units(std::optional<UnitSystem> units) {
		if (units) {
			add_encoded("units", *units == UnitSystem::SI ? "si" : "us");
		}
		return *this;
	}

	[[nodiscard]] std::string finish() { return std::move(query_); }

private:
	void add_encoded(std::string_view key, std::string_view encoded_value) {
		query_ += query_.empty() ? '?' : '&';
		query_ += key;
		query_ += '=';
		query_ += encoded_value;
	}

	std::string query_;
};

Result<std::string> point_prefix(double latitude, double longitude) {
	if (!std::isfinite(latitude) || !std::isfinite(longitude) || latitude < -90.0 ||
		latitude > 90.0 || longitude < -180.0 || longitude > 180.0) {
		return std::unexpected(Error::invalid_request(
			"Coordinates must be finite and within latitude/longitude bounds"));
	}
	return std::format("/points/{},{}", latitude, longitude);
}

std::string gridpoint_prefix(std::string_view wfo, std::int32_t x, std::int32_t y) {
	return std::format("/gridpoints/{}/{},{}", enc(wfo), x, y);
}

std::string alerts_query(const GetAlertsParams& p) {
	return QueryBuilder{}
		.add("active", p.active)
		.add("start", p.start)
		.add("end", p.end)
		.add("status", p.status)
		.add("message_type", p.message_type)
		.add("event", p.event)
		.add("code", p.code)
		.add("area", p.area)
		.add("point", p.point)
		.add("region", p.region)
		.add("region_type", p.region_type)
		.add("zone", p.zone)
		.add("urgency", p.urgency)
		.add("severity", p.severity)
		.add("certainty", p.certainty)
		.add("limit", p.limit)
		.add("cursor", p.cursor)
		.finish();
}

std::string observations_query(const GetObservationsParams& p) {
	return QueryBuilder{}
		.add("start", p.start)
		.add("end", p.end)
		.add("limit", p.limit)
		.add("cursor", p.cursor)
		.finish();
}

std::string zones_query(const GetZonesParams& p) {
	return QueryBuilder{}
		.add("id", p.id)
		.add("area", p.area)
		.add("region", p.region)
		.add("type", p.type)
		.add("point", p.point)
		.add("include_geometry", p.include_geometry)
		.add("limit", p.limit)
		.add("effective", p.effective)
		.finish();
}

std::string icon_query(const GetIconParams& p) {
	return QueryBuilder{}.add("size", p.size).add("fontsize", p.fontsize).finish();
}

Result<void> deserialize_event_types(std::string_view body, std::vector<std::string>& out) {
	return detail::deserialize_root(body, out,
									[](const glz::generic& root, std::vector<std::string>& dst) {
										dst = detail::get_string_array(root, "eventTypes");
									});
}

} // namespace

NWSClient::NWSClient(Config config) : impl_(std::make_unique<Impl>(std::move(config))) {}
NWSClient::~NWSClient() = default;
NWSClient::NWSClient(NWSClient&&) noexcept = default;
NWSClient& NWSClient::operator=(NWSClient&&) noexcept = default;

HttpClient& NWSClient::http_client() {
	if (!impl_) {
		throw std::logic_error("NWSClient has been moved from");
	}
	return impl_->http;
}

const HttpClient& NWSClient::http_client() const {
	if (!impl_) {
		throw std::logic_error("NWSClient has been moved from");
	}
	return impl_->http;
}

// ===== Alerts API =====

Result<AlertCollectionResponse> NWSClient::get_alerts(const GetAlertsParams& params) {
	return Impl::fetch_decoded<AlertCollectionResponse>(
		impl_.get(), "/alerts" + alerts_query(params), deserialize_alert_collection);
}

Result<AlertCollectionResponse> NWSClient::get_active_alerts(const GetAlertsParams& params) {
	if (params.active.has_value() || params.start.has_value() || params.end.has_value() ||
		params.limit.has_value() || params.cursor.has_value()) {
		return std::unexpected(Error::invalid_request(
			"GET /alerts/active does not support active, start, end, limit, or cursor parameters"));
	}
	return Impl::fetch_decoded<AlertCollectionResponse>(
		impl_.get(), "/alerts/active" + alerts_query(params), deserialize_alert_collection);
}

Result<AlertActiveCount> NWSClient::get_active_alert_count() {
	return Impl::fetch_decoded<AlertActiveCount>(impl_.get(), "/alerts/active/count",
												 deserialize_alert_active_count);
}

Result<AlertCollectionResponse> NWSClient::get_active_alerts_by_area(const std::string& area) {
	return Impl::fetch_decoded<AlertCollectionResponse>(
		impl_.get(), "/alerts/active/area/" + enc(area), deserialize_alert_collection);
}

Result<AlertCollectionResponse> NWSClient::get_active_alerts_by_region(const std::string& region) {
	return Impl::fetch_decoded<AlertCollectionResponse>(
		impl_.get(), "/alerts/active/region/" + enc(region), deserialize_alert_collection);
}

Result<AlertCollectionResponse> NWSClient::get_active_alerts_by_zone(const std::string& zone_id) {
	return Impl::fetch_decoded<AlertCollectionResponse>(
		impl_.get(), "/alerts/active/zone/" + enc(zone_id), deserialize_alert_collection);
}

Result<AlertFeature> NWSClient::get_alert(const std::string& id) {
	return Impl::fetch_decoded<AlertFeature>(impl_.get(), "/alerts/" + enc(id),
											 deserialize_alert_feature);
}

Result<std::vector<std::string>> NWSClient::get_alert_types() {
	return Impl::fetch_decoded<std::vector<std::string>>(impl_.get(), "/alerts/types",
														 deserialize_event_types);
}

// ===== Aviation API =====

Result<OfficeProperties> NWSClient::get_cwsu(const std::string& cwsu_id) {
	return Impl::fetch_decoded<OfficeProperties>(impl_.get(), "/aviation/cwsus/" + enc(cwsu_id),
												 deserialize_office_properties);
}

Result<CWACollectionResponse> NWSClient::get_cwas(const std::string& cwsu_id) {
	return Impl::fetch_decoded<CWACollectionResponse>(
		impl_.get(), "/aviation/cwsus/" + enc(cwsu_id) + "/cwas", deserialize_cwa_collection);
}

Result<CWAFeature> NWSClient::get_cwa(const std::string& cwsu_id, const std::string& date,
									  std::int32_t sequence) {
	const std::string path =
		std::format("/aviation/cwsus/{}/cwas/{}/{}", enc(cwsu_id), enc(date), sequence);
	return Impl::fetch_decoded<CWAFeature>(impl_.get(), path, deserialize_cwa_feature);
}

Result<SigmetCollectionResponse> NWSClient::get_sigmets(const GetSigmetsParams& params) {
	const std::string query = QueryBuilder{}
								  .add("start", params.start)
								  .add("end", params.end)
								  .add("date", params.date)
								  .add("atsu", params.atsu)
								  .add("sequence", params.sequence)
								  .finish();
	return Impl::fetch_decoded<SigmetCollectionResponse>(impl_.get(), "/aviation/sigmets" + query,
														 deserialize_sigmet_collection);
}

Result<SigmetCollectionResponse> NWSClient::get_sigmets_by_atsu(const std::string& atsu) {
	return Impl::fetch_decoded<SigmetCollectionResponse>(
		impl_.get(), "/aviation/sigmets/" + enc(atsu), deserialize_sigmet_collection);
}

Result<SigmetCollectionResponse> NWSClient::get_sigmets_by_atsu_and_date(const std::string& atsu,
																		 const std::string& date) {
	const std::string path = "/aviation/sigmets/" + enc(atsu) + "/" + enc(date);
	return Impl::fetch_decoded<SigmetCollectionResponse>(impl_.get(), path,
														 deserialize_sigmet_collection);
}

Result<SigmetFeature> NWSClient::get_sigmet(const std::string& atsu, const std::string& date,
											const std::string& time) {
	const std::string path = "/aviation/sigmets/" + enc(atsu) + "/" + enc(date) + "/" + enc(time);
	return Impl::fetch_decoded<SigmetFeature>(impl_.get(), path, deserialize_sigmet_feature);
}

// ===== Glossary API =====

Result<GlossaryResponse> NWSClient::get_glossary() {
	return Impl::fetch_decoded<GlossaryResponse>(impl_.get(), "/glossary",
												 deserialize_glossary_response);
}

// ===== Gridpoints & Forecasts API =====

Result<GridpointResponse> NWSClient::get_gridpoint(const std::string& wfo, std::int32_t x,
												   std::int32_t y) {
	return Impl::fetch_decoded<GridpointResponse>(impl_.get(), gridpoint_prefix(wfo, x, y),
												  deserialize_gridpoint_response);
}

Result<ForecastResponse> NWSClient::get_forecast(const std::string& wfo, std::int32_t x,
												 std::int32_t y, std::optional<UnitSystem> units) {
	const std::string path =
		gridpoint_prefix(wfo, x, y) + "/forecast" + QueryBuilder{}.add_units(units).finish();
	return Impl::fetch_decoded<ForecastResponse>(impl_.get(), path, deserialize_forecast_response);
}

Result<ForecastResponse> NWSClient::get_forecast_hourly(const std::string& wfo, std::int32_t x,
														std::int32_t y,
														std::optional<UnitSystem> units) {
	const std::string path =
		gridpoint_prefix(wfo, x, y) + "/forecast/hourly" + QueryBuilder{}.add_units(units).finish();
	return Impl::fetch_decoded<ForecastResponse>(impl_.get(), path, deserialize_forecast_response);
}

Result<StationCollectionResponse>
NWSClient::get_gridpoint_stations(const std::string& wfo, std::int32_t x, std::int32_t y,
								  std::optional<std::int32_t> limit) {
	const std::string path =
		gridpoint_prefix(wfo, x, y) + "/stations" + QueryBuilder{}.add("limit", limit).finish();
	return Impl::fetch_decoded<StationCollectionResponse>(impl_.get(), path,
														  deserialize_station_collection);
}

// ===== Icons API =====

Result<std::map<std::string, std::string>> NWSClient::get_icons_summary() {
	return Impl::fetch_decoded<std::map<std::string, std::string>>(impl_.get(), "/icons",
																   deserialize_icons_summary);
}

Result<RawResponse> NWSClient::get_icon(const std::string& set, const std::string& time_of_day,
										const std::string& first, const GetIconParams& params) {
	const std::string path =
		"/icons/" + enc(set) + "/" + enc(time_of_day) + "/" + enc(first) + icon_query(params);
	return Impl::fetch_raw(impl_.get(), path, "image/png");
}

Result<RawResponse> NWSClient::get_dual_icon(const std::string& set, const std::string& time_of_day,
											 const std::string& first, const std::string& second,
											 const GetIconParams& params) {
	const std::string path = "/icons/" + enc(set) + "/" + enc(time_of_day) + "/" + enc(first) +
							 "/" + enc(second) + icon_query(params);
	return Impl::fetch_raw(impl_.get(), path, "image/png");
}

// ===== Offices API =====

Result<OfficeProperties> NWSClient::get_office(const std::string& office_id) {
	return Impl::fetch_decoded<OfficeProperties>(impl_.get(), "/offices/" + enc(office_id),
												 deserialize_office_properties);
}

Result<OfficeBriefing> NWSClient::get_office_briefing(const std::string& office_id) {
	return Impl::fetch_decoded<OfficeBriefing>(
		impl_.get(), "/offices/" + enc(office_id) + "/briefing", deserialize_office_briefing);
}

Result<RawResponse> NWSClient::download_latest_office_briefing(const std::string& office_id) {
	return Impl::fetch_raw(impl_.get(), "/offices/" + enc(office_id) + "/briefing/download/latest",
						   "application/pdf");
}

Result<RawResponse> NWSClient::download_office_briefing(const std::string& office_id,
														const std::string& briefing_id) {
	const std::string path =
		"/offices/" + enc(office_id) + "/briefing/download/" + enc(briefing_id);
	return Impl::fetch_raw(impl_.get(), path, "application/pdf");
}

Result<std::vector<HeadlineProperties>>
NWSClient::get_office_headlines(const std::string& office_id) {
	return Impl::fetch_decoded<std::vector<HeadlineProperties>>(
		impl_.get(), "/offices/" + enc(office_id) + "/headlines", deserialize_headline_collection);
}

Result<HeadlineProperties> NWSClient::get_office_headline(const std::string& office_id,
														  const std::string& headline_id) {
	const std::string path = "/offices/" + enc(office_id) + "/headlines/" + enc(headline_id);
	return Impl::fetch_decoded<HeadlineProperties>(impl_.get(), path,
												   deserialize_headline_properties);
}

Result<std::vector<OfficeWeatherStory>>
NWSClient::get_office_weather_stories(const std::string& office_id) {
	return Impl::fetch_decoded<std::vector<OfficeWeatherStory>>(
		impl_.get(), "/offices/" + enc(office_id) + "/weatherstories",
		deserialize_office_weather_stories);
}

Result<RawResponse> NWSClient::download_office_weather_story_image(const std::string& office_id,
																   const std::string& image_id) {
	const std::string path =
		"/offices/" + enc(office_id) + "/weatherstories/download/" + enc(image_id);
	return Impl::fetch_raw(impl_.get(), path, "image/*");
}

// ===== Points API =====

Result<PointResponse> NWSClient::get_point(double latitude, double longitude) {
	Result<std::string> path = point_prefix(latitude, longitude);
	if (!path) {
		return std::unexpected(path.error());
	}
	if (impl_ != nullptr && impl_->points_cache) {
		std::optional<PointResponse> cached =
			impl_->points_cache->get({.latitude = latitude, .longitude = longitude});
		if (cached) {
			return std::move(*cached);
		}
	}
	Result<PointResponse> response =
		Impl::fetch_decoded<PointResponse>(impl_.get(), *path, deserialize_point_response);
	if (response && impl_ != nullptr && impl_->points_cache) {
		impl_->points_cache->put({.latitude = latitude, .longitude = longitude}, *response);
	}
	return response;
}

Result<RawResponse> NWSClient::get_point_radio(double latitude, double longitude) {
	Result<std::string> path = point_prefix(latitude, longitude);
	if (!path) {
		return std::unexpected(path.error());
	}
	return Impl::fetch_raw(impl_.get(), *path + "/radio", "application/ssml+xml");
}

Result<StationCollectionResponse> NWSClient::get_point_stations(double latitude, double longitude) {
	Result<std::string> path = point_prefix(latitude, longitude);
	if (!path) {
		return std::unexpected(path.error());
	}
	return Impl::fetch_decoded<StationCollectionResponse>(impl_.get(), *path + "/stations",
														  deserialize_station_collection);
}

// ===== Products API =====

Result<std::vector<ProductProperties>> NWSClient::get_products(const GetProductsParams& params) {
	const std::string query = QueryBuilder{}
								  .add("location", params.location)
								  .add("start", params.start)
								  .add("end", params.end)
								  .add("office", params.office)
								  .add("wmoid", params.wmoid)
								  .add("type", params.type)
								  .add("limit", params.limit)
								  .finish();
	return Impl::fetch_decoded<std::vector<ProductProperties>>(impl_.get(), "/products" + query,
															   deserialize_product_collection);
}

Result<std::map<std::string, std::string>> NWSClient::get_product_locations() {
	return Impl::fetch_decoded<std::map<std::string, std::string>>(
		impl_.get(), "/products/locations", deserialize_product_location_collection);
}

Result<std::vector<ProductTypeProperties>>
NWSClient::get_product_types_for_location(const std::string& location_id) {
	return Impl::fetch_decoded<std::vector<ProductTypeProperties>>(
		impl_.get(), "/products/locations/" + enc(location_id) + "/types",
		deserialize_product_type_collection);
}

Result<std::vector<ProductTypeProperties>> NWSClient::get_product_types() {
	return Impl::fetch_decoded<std::vector<ProductTypeProperties>>(
		impl_.get(), "/products/types", deserialize_product_type_collection);
}

Result<std::vector<ProductProperties>> NWSClient::get_products_by_type(const std::string& type_id) {
	return Impl::fetch_decoded<std::vector<ProductProperties>>(
		impl_.get(), "/products/types/" + enc(type_id), deserialize_product_collection);
}

Result<std::map<std::string, std::string>>
NWSClient::get_product_locations_for_type(const std::string& type_id) {
	return Impl::fetch_decoded<std::map<std::string, std::string>>(
		impl_.get(), "/products/types/" + enc(type_id) + "/locations",
		deserialize_product_location_collection);
}

Result<std::vector<ProductProperties>>
NWSClient::get_products_by_type_and_location(const std::string& type_id,
											 const std::string& location_id) {
	const std::string path = "/products/types/" + enc(type_id) + "/locations/" + enc(location_id);
	return Impl::fetch_decoded<std::vector<ProductProperties>>(impl_.get(), path,
															   deserialize_product_collection);
}

Result<ProductProperties> NWSClient::get_latest_product(const std::string& type_id,
														const std::string& location_id) {
	const std::string path =
		"/products/types/" + enc(type_id) + "/locations/" + enc(location_id) + "/latest";
	return Impl::fetch_decoded<ProductProperties>(impl_.get(), path,
												  deserialize_product_properties);
}

Result<ProductProperties> NWSClient::get_product(const std::string& product_id) {
	return Impl::fetch_decoded<ProductProperties>(impl_.get(), "/products/" + enc(product_id),
												  deserialize_product_properties);
}

// ===== Radar API =====

Result<RawResponse> NWSClient::get_radar_profiler(const std::string& station_id,
												  const GetRadarProfilerParams& params) {
	const std::string path =
		"/radar/profilers/" + enc(station_id) +
		QueryBuilder{}.add("time", params.time).add("interval", params.interval).finish();
	return Impl::fetch_raw(impl_.get(), path, "application/ld+json", true);
}

Result<RawResponse> NWSClient::get_radar_queue(const std::string& host,
											   const GetRadarQueueParams& params) {
	const std::string query = QueryBuilder{}
								  .add("limit", params.limit)
								  .add("arrived", params.arrived)
								  .add("created", params.created)
								  .add("published", params.published)
								  .add("station", params.station)
								  .add("type", params.type)
								  .add("feed", params.feed)
								  .add("resolution", params.resolution)
								  .finish();
	return Impl::fetch_raw(impl_.get(), "/radar/queues/" + enc(host) + query, "application/ld+json",
						   true);
}

Result<std::vector<RadarServerProperties>>
NWSClient::get_radar_servers(std::optional<std::string> reporting_host) {
	const std::string path =
		"/radar/servers" + QueryBuilder{}.add("reportingHost", reporting_host).finish();
	return Impl::fetch_decoded<std::vector<RadarServerProperties>>(
		impl_.get(), path, deserialize_radar_server_collection);
}

Result<RadarServerProperties>
NWSClient::get_radar_server(const std::string& id, std::optional<std::string> reporting_host) {
	const std::string path =
		"/radar/servers/" + enc(id) + QueryBuilder{}.add("reportingHost", reporting_host).finish();
	return Impl::fetch_decoded<RadarServerProperties>(impl_.get(), path,
													  deserialize_radar_server_properties);
}

Result<RawResponse> NWSClient::get_radar_spgds(std::optional<std::string> published) {
	const std::string path = "/radar/spgds" + QueryBuilder{}.add("published", published).finish();
	return Impl::fetch_raw(impl_.get(), path, "application/ld+json", true);
}

Result<RadarStationCollectionResponse>
NWSClient::get_radar_stations(const GetRadarStationsParams& params) {
	const std::string query = QueryBuilder{}
								  .add("stationType", params.station_type)
								  .add("reportingHost", params.reporting_host)
								  .add("host", params.host)
								  .finish();
	return Impl::fetch_decoded<RadarStationCollectionResponse>(
		impl_.get(), "/radar/stations" + query, deserialize_radar_station_collection);
}

Result<RadarStationFeature> NWSClient::get_radar_station(const std::string& station_id,
														 const GetRadarStationParams& params) {
	const std::string query = QueryBuilder{}
								  .add("reportingHost", params.reporting_host)
								  .add("host", params.host)
								  .finish();
	return Impl::fetch_decoded<RadarStationFeature>(impl_.get(),
													"/radar/stations/" + enc(station_id) + query,
													deserialize_radar_station_feature);
}

Result<RawResponse> NWSClient::get_radar_station_alarms(const std::string& station_id) {
	return Impl::fetch_raw(impl_.get(), "/radar/stations/" + enc(station_id) + "/alarms",
						   "application/ld+json", true);
}

// ===== Radio API =====

Result<RawResponse> NWSClient::get_radio_transmitters(std::optional<std::string> cursor) {
	const std::string path = "/radio" + QueryBuilder{}.add("cursor", cursor).finish();
	return Impl::fetch_raw(impl_.get(), path, "application/ld+json", true);
}

Result<RawResponse> NWSClient::get_radio_transmitter(const std::string& call_sign) {
	return Impl::fetch_raw(impl_.get(), "/radio/" + enc(call_sign), "application/ld+json", true);
}

Result<RawResponse> NWSClient::get_radio_broadcast(const std::string& call_sign) {
	return Impl::fetch_raw(impl_.get(), "/radio/" + enc(call_sign) + "/broadcast",
						   "application/ssml+xml");
}

// ===== Stations, Observations & TAFs API =====

Result<StationCollectionResponse> NWSClient::get_stations(const GetStationsParams& params) {
	const std::string query = QueryBuilder{}
								  .add("id", params.id)
								  .add("state", params.state)
								  .add("limit", params.limit)
								  .add("cursor", params.cursor)
								  .finish();
	return Impl::fetch_decoded<StationCollectionResponse>(impl_.get(), "/stations" + query,
														  deserialize_station_collection);
}

Result<StationResponse> NWSClient::get_station(const std::string& station_id) {
	return Impl::fetch_decoded<StationResponse>(impl_.get(), "/stations/" + enc(station_id),
												deserialize_station_response);
}

Result<ObservationCollectionResponse>
NWSClient::get_observations(const std::string& station_id, const GetObservationsParams& params) {
	const std::string path =
		"/stations/" + enc(station_id) + "/observations" + observations_query(params);
	return Impl::fetch_decoded<ObservationCollectionResponse>(impl_.get(), path,
															  deserialize_observation_collection);
}

Result<ObservationResponse> NWSClient::get_latest_observation(const std::string& station_id,
															  std::optional<bool> require_qc) {
	const std::string path = "/stations/" + enc(station_id) + "/observations/latest" +
							 QueryBuilder{}.add("require_qc", require_qc).finish();
	return Impl::fetch_decoded<ObservationResponse>(impl_.get(), path,
													deserialize_observation_response);
}

Result<ObservationResponse> NWSClient::get_observation_at_time(const std::string& station_id,
															   const std::string& time) {
	const std::string path = "/stations/" + enc(station_id) + "/observations/" + enc(time);
	return Impl::fetch_decoded<ObservationResponse>(impl_.get(), path,
													deserialize_observation_response);
}

Result<RawResponse> NWSClient::get_station_tafs(const std::string& station_id) {
	return Impl::fetch_raw(impl_.get(), "/stations/" + enc(station_id) + "/tafs",
						   "application/ld+json", true);
}

Result<RawResponse> NWSClient::get_station_taf(const std::string& station_id,
											   const std::string& date, const std::string& time) {
	const std::string path =
		"/stations/" + enc(station_id) + "/tafs/" + enc(date) + "/" + enc(time);
	return Impl::fetch_raw(impl_.get(), path, "application/vnd.wmo.iwxxm+xml");
}

// ===== Thumbnails API =====

Result<RawResponse> NWSClient::get_satellite_thumbnail(const std::string& area) {
	return Impl::fetch_raw(impl_.get(), "/thumbnails/satellite/" + enc(area), "image/jpeg");
}

// ===== Zones API =====

Result<ZoneCollectionResponse> NWSClient::get_zones(const GetZonesParams& params) {
	return Impl::fetch_decoded<ZoneCollectionResponse>(impl_.get(), "/zones" + zones_query(params),
													   deserialize_zone_collection);
}

Result<ObservationCollectionResponse>
NWSClient::get_zone_observations(const std::string& zone_id, const GetObservationsParams& params) {
	if (params.cursor.has_value()) {
		return std::unexpected(Error::invalid_request(
			"GET /zones/forecast/{zoneId}/observations does not support cursor"));
	}
	const std::string path =
		"/zones/forecast/" + enc(zone_id) + "/observations" + observations_query(params);
	return Impl::fetch_decoded<ObservationCollectionResponse>(impl_.get(), path,
															  deserialize_observation_collection);
}

Result<StationCollectionResponse>
NWSClient::get_zone_stations(const std::string& zone_id, const GetZoneStationsParams& params) {
	const std::string query =
		QueryBuilder{}.add("limit", params.limit).add("cursor", params.cursor).finish();
	return Impl::fetch_decoded<StationCollectionResponse>(
		impl_.get(), "/zones/forecast/" + enc(zone_id) + "/stations" + query,
		deserialize_station_collection);
}

Result<ZoneCollectionResponse> NWSClient::get_zones_by_type(const std::string& type,
															const GetZonesParams& params) {
	return Impl::fetch_decoded<ZoneCollectionResponse>(
		impl_.get(), "/zones/" + enc(type) + zones_query(params), deserialize_zone_collection);
}

Result<ZoneFeature> NWSClient::get_zone(const std::string& type, const std::string& zone_id,
										std::optional<std::string> effective) {
	const std::string path = "/zones/" + enc(type) + "/" + enc(zone_id) +
							 QueryBuilder{}.add("effective", effective).finish();
	return Impl::fetch_decoded<ZoneFeature>(impl_.get(), path, deserialize_zone_feature);
}

Result<ZoneForecastProperties> NWSClient::get_zone_forecast(const std::string& type,
															const std::string& zone_id) {
	const std::string path = "/zones/" + enc(type) + "/" + enc(zone_id) + "/forecast";
	return Impl::fetch_decoded<ZoneForecastProperties>(impl_.get(), path,
													   deserialize_zone_forecast);
}

Result<RawResponse> NWSClient::get_zone_radio(const std::string& type, const std::string& zone_id) {
	const std::string path = "/zones/" + enc(type) + "/" + enc(zone_id) + "/radio";
	return Impl::fetch_raw(impl_.get(), path, "application/ld+json", true);
}

// ===== Convenience Methods =====

Result<ForecastResponse> NWSClient::get_forecast_for_location(double latitude, double longitude,
															  std::optional<UnitSystem> units) {
	Result<PointResponse> point = get_point(latitude, longitude);
	if (!point) {
		return std::unexpected(point.error());
	}
	return get_forecast(point->properties.grid_id, point->properties.grid_x,
						point->properties.grid_y, units);
}

Result<ObservationResponse> NWSClient::get_current_weather(double latitude, double longitude) {
	Result<PointResponse> point = get_point(latitude, longitude);
	if (!point) {
		return std::unexpected(point.error());
	}
	Result<StationCollectionResponse> stations = get_gridpoint_stations(
		point->properties.grid_id, point->properties.grid_x, point->properties.grid_y);
	if (!stations) {
		return std::unexpected(stations.error());
	}
	if (stations->features.empty()) {
		return std::unexpected(Error::not_found("No observation stations found near location"));
	}
	return get_latest_observation(stations->features[0].properties.station_identifier);
}

} // namespace nws

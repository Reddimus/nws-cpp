#pragma once

/// @file api.hpp
/// @brief National Weather Service REST API client (full 69-operation OpenAPI surface)

#include "nws/cache.hpp"
#include "nws/error.hpp"
#include "nws/http_client.hpp"
#include "nws/models/alert.hpp"
#include "nws/models/aviation.hpp"
#include "nws/models/common.hpp"
#include "nws/models/forecast.hpp"
#include "nws/models/glossary.hpp"
#include "nws/models/gridpoint.hpp"
#include "nws/models/observation.hpp"
#include "nws/models/office.hpp"
#include "nws/models/point.hpp"
#include "nws/models/product.hpp"
#include "nws/models/radar.hpp"
#include "nws/models/station.hpp"
#include "nws/models/zone.hpp"
#include "nws/pagination.hpp"
#include "nws/rate_limit.hpp"
#include "nws/retry.hpp"

#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace nws {

/// Forecast unit system preference
enum class UnitSystem : std::uint8_t { US, SI };

// ===== Request parameter structures =====

/// Query filters for `/alerts` and `/alerts/active`.
/// String-valued multi-select filters also accept comma-separated alternatives.
/// @note `/alerts/active` does not support `active`, `start`, `end`, `limit`, or
///       `cursor`; `get_active_alerts()` rejects requests setting those fields
///       with ErrorCode::InvalidRequest.
struct GetAlertsParams {
	std::optional<std::vector<std::string>> status;
	std::optional<std::string> message_type;
	std::optional<std::string> event;
	std::optional<std::string> code;
	std::optional<std::vector<std::string>> area;
	std::optional<std::string> point;
	std::optional<std::vector<std::string>> region;
	std::optional<std::vector<std::string>> zone;
	std::optional<std::string> urgency;
	std::optional<std::string> severity;
	std::optional<std::string> certainty;
	std::optional<std::int32_t> limit;
	std::optional<std::string> cursor;
	std::optional<bool> active;
	std::optional<std::string> start;
	std::optional<std::string> end;
	std::optional<std::string> region_type;
};

/// Query filters for observation listings (`/stations/{id}/observations`,
/// `/zones/forecast/{zoneId}/observations`).
/// @note `/zones/forecast/{zoneId}/observations` does not support `cursor`;
///       `get_zone_observations()` rejects requests setting `cursor` with
///       ErrorCode::InvalidRequest.
struct GetObservationsParams {
	std::optional<std::string> start;
	std::optional<std::string> end;
	std::optional<std::int32_t> limit;
	std::optional<std::string> cursor;
};

/// Query filters for `/stations`.
struct GetStationsParams {
	std::optional<std::vector<std::string>> id;
	std::optional<std::vector<std::string>> state;
	std::optional<std::int32_t> limit;
	std::optional<std::string> cursor;
};

/// Query filters for `/zones` and `/zones/{type}`.
struct GetZonesParams {
	std::optional<std::vector<std::string>> id;
	std::optional<std::vector<std::string>> area;
	std::optional<std::vector<std::string>> region;
	std::optional<std::string> type;
	std::optional<std::string> point;
	std::optional<bool> include_geometry;
	std::optional<std::int32_t> limit;
	std::optional<std::string> effective;
};

/// Query filters for `/zones/forecast/{zoneId}/stations`.
struct GetZoneStationsParams {
	std::optional<std::int32_t> limit;
	std::optional<std::string> cursor;
};

/// Query filters for `/products`.
struct GetProductsParams {
	std::optional<std::vector<std::string>> location;
	std::optional<std::string> start;
	std::optional<std::string> end;
	std::optional<std::vector<std::string>> office;
	std::optional<std::vector<std::string>> wmoid;
	std::optional<std::vector<std::string>> type;
	std::optional<std::int32_t> limit;
};

/// Query filters for `/aviation/sigmets`.
struct GetSigmetsParams {
	std::optional<std::string> start;
	std::optional<std::string> end;
	std::optional<std::string> date;
	std::optional<std::string> atsu;
	std::optional<std::string> sequence;
};

/// Query filters for `/icons/{set}/{timeOfDay}/...`.
struct GetIconParams {
	std::optional<std::string> size;
	std::optional<std::int32_t> fontsize;
};

/// Query filters for `/radar/profilers/{stationId}`.
struct GetRadarProfilerParams {
	std::optional<std::string> time;
	std::optional<std::string> interval;
};

/// Query filters for `/radar/queues/{host}`.
struct GetRadarQueueParams {
	std::optional<std::int32_t> limit;
	std::optional<std::string> arrived;
	std::optional<std::string> created;
	std::optional<std::string> published;
	std::optional<std::string> station;
	std::optional<std::string> type;
	std::optional<std::string> feed;
	std::optional<std::int32_t> resolution;
};

/// Query filters for `/radar/stations`.
struct GetRadarStationsParams {
	std::optional<std::vector<std::string>> station_type;
	std::optional<std::string> reporting_host;
	std::optional<std::string> host;
};

/// Query filters for `/radar/stations/{stationId}`.
struct GetRadarStationParams {
	std::optional<std::string> reporting_host;
	std::optional<std::string> host;
};

/// National Weather Service REST API client covering all 69 OpenAPI operations.
///
/// Uses HttpClient with built-in token-bucket rate limiting and exponential
/// backoff retry. Not thread-safe; use one client per thread or guard access.
class NWSClient {
public:
	struct Config {
		ClientConfig http;
		RateLimiter::Config rate_limit{};
		RetryPolicy retry{};
		LruCache<CoordinateKey, PointProperties>::Config cache{};
		bool enable_cache{false};
	};

	explicit NWSClient(Config config);
	~NWSClient();

	NWSClient(NWSClient&&) noexcept;
	NWSClient& operator=(NWSClient&&) noexcept;

	// Non-copyable
	NWSClient(const NWSClient&) = delete;
	NWSClient& operator=(const NWSClient&) = delete;

	// ===== Alerts API (8 operations) =====

	/// List alerts with optional filters (`GET /alerts`)
	[[nodiscard]] Result<AlertCollectionResponse> get_alerts(const GetAlertsParams& params = {});

	/// List active alerts with optional filters (`GET /alerts/active`)
	[[nodiscard]] Result<AlertCollectionResponse>
	get_active_alerts(const GetAlertsParams& params = {});

	/// Get count of active alerts by category (`GET /alerts/active/count`)
	[[nodiscard]] Result<AlertActiveCount> get_active_alert_count();

	/// Get active alerts for a state or territory (`GET /alerts/active/area/{area}`)
	[[nodiscard]] Result<AlertCollectionResponse>
	get_active_alerts_by_area(const std::string& area);

	/// Get active alerts for a marine region (`GET /alerts/active/region/{region}`)
	[[nodiscard]] Result<AlertCollectionResponse>
	get_active_alerts_by_region(const std::string& region);

	/// Get active alerts for a zone or county (`GET /alerts/active/zone/{zoneId}`)
	[[nodiscard]] Result<AlertCollectionResponse>
	get_active_alerts_by_zone(const std::string& zone_id);

	/// Get a single alert by ID (`GET /alerts/{id}`)
	[[nodiscard]] Result<AlertFeature> get_alert(const std::string& id);

	/// Get list of recognized alert event types (`GET /alerts/types`)
	[[nodiscard]] Result<std::vector<std::string>> get_alert_types();

	// ===== Aviation API (7 operations) =====

	/// Get Center Weather Service Unit metadata (`GET /aviation/cwsus/{cwsuId}`)
	[[nodiscard]] Result<OfficeProperties> get_cwsu(const std::string& cwsu_id);

	/// Get Center Weather Advisories for a CWSU (`GET /aviation/cwsus/{cwsuId}/cwas`)
	[[nodiscard]] Result<CWACollectionResponse> get_cwas(const std::string& cwsu_id);

	/// Get a specific Center Weather Advisory (`GET
	/// /aviation/cwsus/{cwsuId}/cwas/{date}/{sequence}`)
	[[nodiscard]] Result<CWAFeature> get_cwa(const std::string& cwsu_id, const std::string& date,
											 std::int32_t sequence);

	/// Query SIGMETs/AIRMETs (`GET /aviation/sigmets`)
	[[nodiscard]] Result<SigmetCollectionResponse> get_sigmets(const GetSigmetsParams& params = {});

	/// Get SIGMETs/AIRMETs for an ATSU (`GET /aviation/sigmets/{atsu}`)
	[[nodiscard]] Result<SigmetCollectionResponse> get_sigmets_by_atsu(const std::string& atsu);

	/// Get SIGMETs/AIRMETs for an ATSU and date (`GET /aviation/sigmets/{atsu}/{date}`)
	[[nodiscard]] Result<SigmetCollectionResponse>
	get_sigmets_by_atsu_and_date(const std::string& atsu, const std::string& date);

	/// Get a specific SIGMET/AIRMET (`GET /aviation/sigmets/{atsu}/{date}/{time}`)
	[[nodiscard]] Result<SigmetFeature> get_sigmet(const std::string& atsu, const std::string& date,
												   const std::string& time);

	// ===== Glossary API (1 operation) =====

	/// Get glossary of NWS weather terms (`GET /glossary`)
	[[nodiscard]] Result<GlossaryResponse> get_glossary();

	// ===== Gridpoints & Forecasts API (4 operations) =====

	/// Get raw gridpoint numerical forecast data (`GET /gridpoints/{wfo}/{x},{y}`)
	[[nodiscard]] Result<GridpointResponse> get_gridpoint(const std::string& wfo, std::int32_t x,
														  std::int32_t y);

	/// Get 12-hour period forecast (`GET /gridpoints/{wfo}/{x},{y}/forecast`)
	[[nodiscard]] Result<ForecastResponse>
	get_forecast(const std::string& wfo, std::int32_t x, std::int32_t y,
				 std::optional<UnitSystem> units = std::nullopt);

	/// Get hourly forecast (`GET /gridpoints/{wfo}/{x},{y}/forecast/hourly`)
	[[nodiscard]] Result<ForecastResponse>
	get_forecast_hourly(const std::string& wfo, std::int32_t x, std::int32_t y,
						std::optional<UnitSystem> units = std::nullopt);

	/// Get nearby observation stations for a grid point (`GET /gridpoints/{wfo}/{x},{y}/stations`)
	[[nodiscard]] Result<StationCollectionResponse>
	get_gridpoint_stations(const std::string& wfo, std::int32_t x, std::int32_t y,
						   std::optional<std::int32_t> limit = std::nullopt);

	// ===== Icons API (3 operations, deprecated upstream) =====

	/// Get icon codes and textual descriptions (`GET /icons`)
	[[nodiscard]] Result<std::map<std::string, std::string>> get_icons_summary();

	/// Fetch a single-condition forecast icon PNG (`GET /icons/{set}/{timeOfDay}/{first}`)
	[[nodiscard]] Result<RawResponse> get_icon(const std::string& set,
											   const std::string& time_of_day,
											   const std::string& first,
											   const GetIconParams& params = {});

	/// Fetch a dual-condition forecast icon PNG (`GET /icons/{set}/{timeOfDay}/{first}/{second}`)
	[[nodiscard]] Result<RawResponse>
	get_dual_icon(const std::string& set, const std::string& time_of_day, const std::string& first,
				  const std::string& second, const GetIconParams& params = {});

	// ===== Offices API (8 operations) =====

	/// Get metadata for a Weather Forecast Office (`GET /offices/{officeId}`)
	[[nodiscard]] Result<OfficeProperties> get_office(const std::string& office_id);

	/// Get active briefing metadata for an office (`GET /offices/{officeId}/briefing`)
	[[nodiscard]] Result<OfficeBriefing> get_office_briefing(const std::string& office_id);

	/// Download the latest office briefing PDF (`GET /offices/{officeId}/briefing/download/latest`)
	[[nodiscard]] Result<RawResponse> download_latest_office_briefing(const std::string& office_id);

	/// Download a specific office briefing PDF (`GET
	/// /offices/{officeId}/briefing/download/{briefingId}`)
	[[nodiscard]] Result<RawResponse> download_office_briefing(const std::string& office_id,
															   const std::string& briefing_id);

	/// List news headlines for an office (`GET /offices/{officeId}/headlines`)
	[[nodiscard]] Result<std::vector<HeadlineProperties>>
	get_office_headlines(const std::string& office_id);

	/// Get a specific office headline (`GET /offices/{officeId}/headlines/{headlineId}`)
	[[nodiscard]] Result<HeadlineProperties> get_office_headline(const std::string& office_id,
																 const std::string& headline_id);

	/// List active weather stories for an office (`GET /offices/{officeId}/weatherstories`)
	[[nodiscard]] Result<std::vector<OfficeWeatherStory>>
	get_office_weather_stories(const std::string& office_id);

	/// Download a weather story image (`GET /offices/{officeId}/weatherstories/download/{imageId}`)
	[[nodiscard]] Result<RawResponse>
	download_office_weather_story_image(const std::string& office_id, const std::string& image_id);

	// ===== Points API (3 operations) =====

	/// Get point metadata for a lat/lon (`GET /points/{latitude},{longitude}`)
	[[nodiscard]] Result<PointResponse> get_point(double latitude, double longitude);

	/// Get NOAA Weather Radio SSML broadcast for a point (`GET
	/// /points/{latitude},{longitude}/radio`)
	[[nodiscard]] Result<RawResponse> get_point_radio(double latitude, double longitude);

	/// Get observation stations for a point (`GET /points/{latitude},{longitude}/stations`)
	[[nodiscard]] Result<StationCollectionResponse> get_point_stations(double latitude,
																	   double longitude);

	// ===== Products API (9 operations) =====

	/// Query text products (`GET /products`)
	[[nodiscard]] Result<std::vector<ProductProperties>>
	get_products(const GetProductsParams& params = {});

	/// List valid text product issuing locations (`GET /products/locations`)
	[[nodiscard]] Result<std::map<std::string, std::string>> get_product_locations();

	/// List valid product types for a location (`GET /products/locations/{locationId}/types`)
	[[nodiscard]] Result<std::vector<ProductTypeProperties>>
	get_product_types_for_location(const std::string& location_id);

	/// List valid text product types (`GET /products/types`)
	[[nodiscard]] Result<std::vector<ProductTypeProperties>> get_product_types();

	/// List text products of a given type (`GET /products/types/{typeId}`)
	[[nodiscard]] Result<std::vector<ProductProperties>>
	get_products_by_type(const std::string& type_id);

	/// List locations issuing a given product type (`GET /products/types/{typeId}/locations`)
	[[nodiscard]] Result<std::map<std::string, std::string>>
	get_product_locations_for_type(const std::string& type_id);

	/// List products of a type at a location (`GET
	/// /products/types/{typeId}/locations/{locationId}`)
	[[nodiscard]] Result<std::vector<ProductProperties>>
	get_products_by_type_and_location(const std::string& type_id, const std::string& location_id);

	/// Fetch latest product of type at location (`GET
	/// /products/types/{typeId}/locations/{locationId}/latest`)
	[[nodiscard]] Result<ProductProperties> get_latest_product(const std::string& type_id,
															   const std::string& location_id);

	/// Fetch a specific text product by ID (`GET /products/{productId}`)
	[[nodiscard]] Result<ProductProperties> get_product(const std::string& product_id);

	// ===== Radar API (8 operations) =====

	/// Get radar wind profiler metadata (`GET /radar/profilers/{stationId}`)
	[[nodiscard]] Result<RawResponse> get_radar_profiler(const std::string& station_id,
														 const GetRadarProfilerParams& params = {});

	/// Get radar queue metadata (`GET /radar/queues/{host}`)
	[[nodiscard]] Result<RawResponse> get_radar_queue(const std::string& host,
													  const GetRadarQueueParams& params = {});

	/// List radar servers (`GET /radar/servers`)
	[[nodiscard]] Result<std::vector<RadarServerProperties>>
	get_radar_servers(std::optional<std::string> reporting_host = std::nullopt);

	/// Get radar server metadata (`GET /radar/servers/{id}`)
	[[nodiscard]] Result<RadarServerProperties>
	get_radar_server(const std::string& id,
					 std::optional<std::string> reporting_host = std::nullopt);

	/// List radar SPGD records (`GET /radar/spgds`)
	[[nodiscard]] Result<RawResponse>
	get_radar_spgds(std::optional<std::string> published = std::nullopt);

	/// List radar stations (`GET /radar/stations`)
	[[nodiscard]] Result<RadarStationCollectionResponse>
	get_radar_stations(const GetRadarStationsParams& params = {});

	/// Get radar station metadata (`GET /radar/stations/{stationId}`)
	[[nodiscard]] Result<RadarStationFeature>
	get_radar_station(const std::string& station_id, const GetRadarStationParams& params = {});

	/// Get radar station alarms (`GET /radar/stations/{stationId}/alarms`)
	[[nodiscard]] Result<RawResponse> get_radar_station_alarms(const std::string& station_id);

	// ===== Radio API (3 operations) =====

	/// List NOAA Weather Radio transmitters (`GET /radio`)
	[[nodiscard]] Result<RawResponse>
	get_radio_transmitters(std::optional<std::string> cursor = std::nullopt);

	/// Get NOAA Weather Radio transmitter metadata (`GET /radio/{callSign}`)
	[[nodiscard]] Result<RawResponse> get_radio_transmitter(const std::string& call_sign);

	/// Get NOAA Weather Radio SSML broadcast (`GET /radio/{callSign}/broadcast`)
	[[nodiscard]] Result<RawResponse> get_radio_broadcast(const std::string& call_sign);

	// ===== Stations, Observations & TAFs API (7 operations) =====

	/// List observation stations (`GET /stations`)
	[[nodiscard]] Result<StationCollectionResponse>
	get_stations(const GetStationsParams& params = {});

	/// Get a single observation station (`GET /stations/{stationId}`)
	[[nodiscard]] Result<StationResponse> get_station(const std::string& station_id);

	/// List observations for a station (`GET /stations/{stationId}/observations`)
	[[nodiscard]] Result<ObservationCollectionResponse>
	get_observations(const std::string& station_id, const GetObservationsParams& params = {});

	/// Get the latest observation for a station (`GET /stations/{stationId}/observations/latest`)
	[[nodiscard]] Result<ObservationResponse>
	get_latest_observation(const std::string& station_id,
						   std::optional<bool> require_qc = std::nullopt);

	/// Get a single observation at an ISO 8601 timestamp (`GET
	/// /stations/{stationId}/observations/{time}`)
	[[nodiscard]] Result<ObservationResponse> get_observation_at_time(const std::string& station_id,
																	  const std::string& time);

	/// List Terminal Aerodrome Forecasts for a station (`GET /stations/{stationId}/tafs`)
	[[nodiscard]] Result<RawResponse> get_station_tafs(const std::string& station_id);

	/// Get a single Terminal Aerodrome Forecast XML (`GET
	/// /stations/{stationId}/tafs/{date}/{time}`)
	[[nodiscard]] Result<RawResponse> get_station_taf(const std::string& station_id,
													  const std::string& date,
													  const std::string& time);

	// ===== Thumbnails API (1 operation, deprecated upstream) =====

	/// Fetch a satellite thumbnail JPEG (`GET /thumbnails/satellite/{area}`)
	[[nodiscard]] Result<RawResponse> get_satellite_thumbnail(const std::string& area);

	// ===== Zones API (7 operations) =====

	/// List zones (`GET /zones`)
	[[nodiscard]] Result<ZoneCollectionResponse> get_zones(const GetZonesParams& params = {});

	/// List observations for a forecast zone (`GET /zones/forecast/{zoneId}/observations`)
	[[nodiscard]] Result<ObservationCollectionResponse>
	get_zone_observations(const std::string& zone_id, const GetObservationsParams& params = {});

	/// List observation stations in a forecast zone (`GET /zones/forecast/{zoneId}/stations`)
	[[nodiscard]] Result<StationCollectionResponse>
	get_zone_stations(const std::string& zone_id, const GetZoneStationsParams& params = {});

	/// List zones filtered by zone type (`GET /zones/{type}`)
	[[nodiscard]] Result<ZoneCollectionResponse>
	get_zones_by_type(const std::string& type, const GetZonesParams& params = {});

	/// Get metadata for a single zone (`GET /zones/{type}/{zoneId}`)
	[[nodiscard]] Result<ZoneFeature> get_zone(const std::string& type, const std::string& zone_id,
											   std::optional<std::string> effective = std::nullopt);

	/// Get forecast for a zone (`GET /zones/{type}/{zoneId}/forecast`)
	[[nodiscard]] Result<ZoneForecastProperties> get_zone_forecast(const std::string& type,
																   const std::string& zone_id);

	/// Get NOAA Weather Radio transmitter metadata for a zone (`GET /zones/{type}/{zoneId}/radio`)
	[[nodiscard]] Result<RawResponse> get_zone_radio(const std::string& type,
													 const std::string& zone_id);

	// ===== Convenience Methods =====

	/// Get forecast for a lat/lon (auto-resolves point -> grid -> forecast)
	[[nodiscard]] Result<ForecastResponse>
	get_forecast_for_location(double latitude, double longitude,
							  std::optional<UnitSystem> units = std::nullopt);

	/// Get current weather for a lat/lon (auto-resolves point -> station -> latest observation)
	[[nodiscard]] Result<ObservationResponse> get_current_weather(double latitude,
																  double longitude);

	/// Access the underlying HTTP client.
	/// @pre This client has not been moved from (`std::logic_error` thrown otherwise).
	[[nodiscard]] HttpClient& http_client();
	/// @copydoc http_client()
	[[nodiscard]] const HttpClient& http_client() const;

private:
	struct Impl;
	std::unique_ptr<Impl> impl_;
};

} // namespace nws

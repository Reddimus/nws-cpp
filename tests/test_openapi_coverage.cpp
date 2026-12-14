#include "nws/api.hpp"

#include <gtest/gtest.h>
#include <limits>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

#include "support/loopback_server.hpp"

namespace {

using nws::test::http_response;
using nws::test::LoopbackRequest;
using nws::test::LoopbackServer;

nws::NWSClient::Config make_config(const LoopbackServer& server) {
	nws::NWSClient::Config config;
	config.http.base_url = server.url("");
	config.http.user_agent = "(nws-cpp-openapi-test, test@example.com)";
	config.rate_limit.max_tokens = 200;
	config.rate_limit.initial_tokens = 200;
	return config;
}

TEST(OpenApiCoverage, AlertsAllEightOperations) {
	LoopbackServer server{[](const LoopbackRequest& req) {
		if (req.target == "/alerts/active/count") {
			return http_response("200 OK", R"({"total":4,"land":3,"marine":1})");
		}
		if (req.target == "/alerts/types") {
			return http_response("200 OK", R"({"eventTypes":["Flood Warning","Tornado Watch"]})");
		}
		if (req.target.starts_with("/alerts/urn%3A")) {
			return http_response("200 OK",
								 R"({"id":"urn:1","properties":{"id":"urn:1","event":"Flood"}})");
		}
		return http_response(
			"200 OK",
			R"({"type":"FeatureCollection","features":[{"id":"a1","properties":{"event":"Gale"}}]})");
	}};

	nws::NWSClient client(make_config(server));
	nws::GetAlertsParams params;
	params.active = true;
	params.start = "2026-01-01T00:00:00Z";
	params.end = "2026-01-02T00:00:00Z";
	params.region_type = "land";
	params.area = std::vector<std::string>{"TX", "OK"};
	params.limit = 5;

	nws::GetAlertsParams active_params;
	active_params.region_type = "land";
	active_params.area = std::vector<std::string>{"TX", "OK"};

	ASSERT_TRUE(client.get_alerts(params));
	ASSERT_TRUE(client.get_active_alerts(active_params));
	const nws::Result<nws::AlertCollectionResponse> bad_active = client.get_active_alerts(params);
	ASSERT_FALSE(bad_active);
	EXPECT_EQ(bad_active.error().code, nws::ErrorCode::InvalidRequest);
	ASSERT_TRUE(client.get_active_alerts_by_area("TX"));
	const nws::Result<nws::AlertActiveCount> count = client.get_active_alert_count();
	ASSERT_TRUE(count);
	EXPECT_EQ(count->total, 4);
	ASSERT_TRUE(client.get_active_alerts_by_region("GL"));
	ASSERT_TRUE(client.get_active_alerts_by_zone("TXZ192"));
	const nws::Result<std::vector<std::string>> types = client.get_alert_types();
	ASSERT_TRUE(types);
	EXPECT_EQ(types->size(), 2u);
	const nws::Result<nws::AlertFeature> single = client.get_alert("urn:oid:2.49/1");
	ASSERT_TRUE(single);
	EXPECT_EQ(single->properties.event, "Flood");

	const std::vector<LoopbackRequest> reqs = server.requests();
	ASSERT_EQ(reqs.size(), 8u);
	EXPECT_NE(reqs[0].target.find("/alerts?active=true"), std::string::npos);
	EXPECT_NE(reqs[0].target.find("region_type=land"), std::string::npos);
	EXPECT_EQ(reqs[4].target, "/alerts/active/region/GL");
	EXPECT_EQ(reqs[7].target, "/alerts/urn%3Aoid%3A2.49%2F1");
}

TEST(OpenApiCoverage, AviationAllSevenOperations) {
	LoopbackServer server{[](const LoopbackRequest& req) {
		if (req.target == "/aviation/cwsus/ZFW") {
			return http_response(
				"200 OK",
				R"({"id":"ZFW","name":"Fort Worth CWSU","address":{"streetAddress":"100 Main","addressLocality":"Fort Worth","addressRegion":"TX","postalCode":"76101"}})");
		}
		if (req.target == "/aviation/cwsus/ZFW/cwas") {
			return http_response(
				"200 OK",
				R"({"features":[{"id":"cwa1","properties":{"cwsu":"ZFW","sequence":101,"start":"2026-01-01T00:00:00Z","end":"2026-01-01T02:00:00Z","text":"TURB"}}]})");
		}
		if (req.target == "/aviation/cwsus/ZFW/cwas/2026-01-01/101") {
			return http_response(
				"200 OK",
				R"({"id":"cwa1","properties":{"cwsu":"ZFW","sequence":101,"text":"ICE"}})");
		}
		if (req.target == "/aviation/sigmets/KKCI/2026-01-01/1200") {
			return http_response(
				"200 OK",
				R"({"id":"sig1","properties":{"atsu":"KKCI","sequence":"1A","phenomenon":"CONVECTIVE","start":"2026-01-01T12:00:00Z"}})");
		}
		return http_response(
			"200 OK",
			R"({"features":[{"id":"sig1","properties":{"atsu":"KKCI","sequence":"1A"}}]})");
	}};

	nws::NWSClient client(make_config(server));
	const nws::Result<nws::OfficeProperties> cwsu = client.get_cwsu("ZFW");
	ASSERT_TRUE(cwsu);
	EXPECT_EQ(cwsu->address, "100 Main, Fort Worth, TX 76101");

	const nws::Result<nws::CWACollectionResponse> cwas = client.get_cwas("ZFW");
	ASSERT_TRUE(cwas);
	ASSERT_EQ(cwas->features.size(), 1u);
	EXPECT_EQ(cwas->features[0].properties.sequence, "101");
	EXPECT_EQ(cwas->features[0].properties.valid_time_from, "2026-01-01T00:00:00Z");

	const nws::Result<nws::CWAFeature> cwa = client.get_cwa("ZFW", "2026-01-01", 101);
	ASSERT_TRUE(cwa);
	EXPECT_EQ(cwa->properties.text, "ICE");

	nws::GetSigmetsParams sig_params;
	sig_params.atsu = "KKCI";
	sig_params.sequence = "1A";
	ASSERT_TRUE(client.get_sigmets(sig_params));
	ASSERT_TRUE(client.get_sigmets_by_atsu("KKCI"));
	ASSERT_TRUE(client.get_sigmets_by_atsu_and_date("KKCI", "2026-01-01"));
	const nws::Result<nws::SigmetFeature> sig = client.get_sigmet("KKCI", "2026-01-01", "1200");
	ASSERT_TRUE(sig);
	EXPECT_EQ(sig->properties.phenomenon, "CONVECTIVE");

	const std::vector<LoopbackRequest> reqs = server.requests();
	ASSERT_EQ(reqs.size(), 7u);
	EXPECT_EQ(reqs[3].target, "/aviation/sigmets?atsu=KKCI&sequence=1A");
}

TEST(OpenApiCoverage, GridpointsGlossaryPointsIconsAndThumbnails) {
	LoopbackServer server{[](const LoopbackRequest& req) {
		if (req.target == "/glossary") {
			return http_response("200 OK",
								 R"({"glossary":[{"term":"CAPE","definition":"Energy"}]})");
		}
		if (req.target == "/icons") {
			return http_response("200 OK", R"({"icons":{"skc":{"description":"Fair/clear"}}})");
		}
		if (req.target.starts_with("/icons/")) {
			return http_response("200 OK", "PNGDATA", "Content-Type: image/png\r\n");
		}
		if (req.target.starts_with("/thumbnails/")) {
			return http_response("200 OK", "JPGDATA", "Content-Type: image/jpeg\r\n");
		}
		if (req.target.ends_with("/radio")) {
			return http_response("200 OK", "<speak>Clear skies</speak>",
								 "Content-Type: application/ssml+xml\r\n");
		}
		if (req.target.ends_with("/stations") ||
			req.target.find("/stations?") != std::string::npos) {
			return http_response(
				"200 OK",
				R"({"features":[{"id":"s1","properties":{"stationIdentifier":"KAUS"}}]})");
		}
		if (req.target.find("/forecast") != std::string::npos) {
			return http_response("200 OK", R"({"properties":{"periods":[]}})");
		}
		if (req.target.starts_with("/points/")) {
			return http_response("200 OK",
								 R"({"properties":{"gridId":"EWX","gridX":155,"gridY":90}})");
		}
		return http_response("200 OK", R"({"properties":{"gridId":"EWX","gridX":155,"gridY":90}})");
	}};

	nws::NWSClient client(make_config(server));
	ASSERT_TRUE(client.get_glossary());
	ASSERT_TRUE(client.get_gridpoint("EWX", 155, 90));
	ASSERT_TRUE(client.get_forecast("EWX", 155, 90, nws::UnitSystem::SI));
	ASSERT_TRUE(client.get_forecast_hourly("EWX", 155, 90, nws::UnitSystem::US));
	ASSERT_TRUE(client.get_gridpoint_stations("EWX", 155, 90, 10));

	const nws::Result<std::map<std::string, std::string>> icons = client.get_icons_summary();
	ASSERT_TRUE(icons);
	EXPECT_EQ(icons->at("skc"), "Fair/clear");

	nws::GetIconParams icon_params{.size = "medium", .fontsize = 14};
	const nws::Result<nws::RawResponse> icon1 = client.get_icon("land", "day", "skc", icon_params);
	ASSERT_TRUE(icon1);
	EXPECT_EQ(icon1->body, "PNGDATA");
	EXPECT_EQ(icon1->content_type, "image/png");

	ASSERT_TRUE(client.get_dual_icon("land", "day", "skc", "rain", icon_params));
	ASSERT_TRUE(client.get_point(30.25, -97.75));

	const nws::Result<nws::RawResponse> radio = client.get_point_radio(30.25, -97.75);
	ASSERT_TRUE(radio);
	EXPECT_EQ(radio->content_type, "application/ssml+xml");
	EXPECT_EQ(radio->body, "<speak>Clear skies</speak>");

	ASSERT_TRUE(client.get_point_stations(30.25, -97.75));
	EXPECT_FALSE(client.get_point_radio(95.0, 0.0));
	EXPECT_FALSE(client.get_point_stations(0.0, std::numeric_limits<double>::quiet_NaN()));

	const nws::Result<nws::RawResponse> thumb = client.get_satellite_thumbnail("CONUS");
	ASSERT_TRUE(thumb);
	EXPECT_EQ(thumb->body, "JPGDATA");

	const std::vector<LoopbackRequest> reqs = server.requests();
	ASSERT_EQ(reqs.size(), 12u);
	EXPECT_EQ(reqs[2].target, "/gridpoints/EWX/155,90/forecast?units=si");
	EXPECT_EQ(reqs[3].target, "/gridpoints/EWX/155,90/forecast/hourly?units=us");
	EXPECT_EQ(reqs[4].target, "/gridpoints/EWX/155,90/stations?limit=10");
	EXPECT_EQ(reqs[6].header("Accept"), "image/png");
	EXPECT_EQ(reqs[9].header("Accept"), "application/ssml+xml");
	EXPECT_EQ(reqs[11].header("Accept"), "image/jpeg");
}

TEST(OpenApiCoverage, OfficesAllEightOperations) {
	LoopbackServer server{[](const LoopbackRequest& req) {
		if (req.target == "/offices/EWX") {
			return http_response("200 OK", R"({"id":"EWX","name":"Austin/San Antonio"})");
		}
		if (req.target == "/offices/EWX/briefing") {
			return http_response(
				"200 OK",
				R"({"@context":{"@version":"1.1"},"briefing":{"id":"b1","title":"Severe Outlook","priority":true,"download":"/offices/EWX/briefing/download/b1"}})");
		}
		if (req.target.find("/briefing/download/") != std::string::npos) {
			return http_response("200 OK", "%PDF-1.7", "Content-Type: application/pdf\r\n");
		}
		if (req.target == "/offices/EWX/headlines") {
			return http_response("200 OK", R"({"@graph":[{"id":"h1","title":"Freeze Watch"}]})");
		}
		if (req.target == "/offices/EWX/headlines/h1") {
			return http_response("200 OK", R"({"id":"h1","title":"Freeze Watch"})");
		}
		if (req.target == "/offices/EWX/weatherstories") {
			return http_response(
				"200 OK",
				R"({"@context":{"@version":"1.1"},"stories":[{"id":"w1","title":"Cold Front","altText":"Map","order":1,"priority":false}]})");
		}
		return http_response("200 OK", "IMG", "Content-Type: image/png\r\n");
	}};

	nws::NWSClient client(make_config(server));
	const nws::Result<nws::OfficeProperties> office = client.get_office("EWX");
	ASSERT_TRUE(office);
	EXPECT_EQ(office->name, "Austin/San Antonio");

	const nws::Result<nws::OfficeBriefing> briefing = client.get_office_briefing("EWX");
	ASSERT_TRUE(briefing);
	EXPECT_TRUE(briefing->priority);
	EXPECT_EQ(briefing->title, "Severe Outlook");

	const nws::Result<nws::RawResponse> latest_pdf = client.download_latest_office_briefing("EWX");
	ASSERT_TRUE(latest_pdf);
	EXPECT_EQ(latest_pdf->body, "%PDF-1.7");

	ASSERT_TRUE(client.download_office_briefing("EWX", "b1"));

	const nws::Result<std::vector<nws::HeadlineProperties>> headlines =
		client.get_office_headlines("EWX");
	ASSERT_TRUE(headlines);
	ASSERT_EQ(headlines->size(), 1u);
	EXPECT_EQ((*headlines)[0].title, "Freeze Watch");

	ASSERT_TRUE(client.get_office_headline("EWX", "h1"));

	const nws::Result<std::vector<nws::OfficeWeatherStory>> stories =
		client.get_office_weather_stories("EWX");
	ASSERT_TRUE(stories);
	ASSERT_EQ(stories->size(), 1u);
	EXPECT_EQ((*stories)[0].alt_text, "Map");
	EXPECT_EQ((*stories)[0].order, 1);

	nws::OfficeBriefing empty_briefing;
	ASSERT_TRUE(nws::deserialize_office_briefing(
		R"({"@context":{"@version":"1.1"},"briefing":null})", empty_briefing));
	EXPECT_TRUE(empty_briefing.id.empty());

	const nws::Result<nws::RawResponse> img =
		client.download_office_weather_story_image("EWX", "img1");
	ASSERT_TRUE(img);
	EXPECT_EQ(img->body, "IMG");

	EXPECT_EQ(server.requests().size(), 8u);
}

TEST(OpenApiCoverage, ProductsAllNineOperations) {
	LoopbackServer server{[](const LoopbackRequest& req) {
		if (req.target == "/products/locations" || req.target == "/products/types/CLI/locations") {
			return http_response("200 OK",
								 R"({"locations":{"EWX":"Austin/San Antonio","NONE":null}})");
		}
		if (req.target == "/products/types" || req.target == "/products/locations/EWX/types") {
			return http_response(
				"200 OK", R"({"@graph":[{"productCode":"CLI","productName":"Climate Report"}]})");
		}
		if (req.target == "/products/p1" ||
			req.target == "/products/types/CLI/locations/EWX/latest") {
			return http_response(
				"200 OK",
				R"({"id":"p1","productCode":"CLI","productName":"Climate Report","productText":"MAX 75"})");
		}
		return http_response("200 OK", R"({"@graph":[{"id":"p1","productCode":"CLI"}]})");
	}};

	nws::NWSClient client(make_config(server));
	nws::GetProductsParams params;
	params.type = std::vector<std::string>{"CLI"};
	params.limit = 5;
	const nws::Result<std::vector<nws::ProductProperties>> list = client.get_products(params);
	ASSERT_TRUE(list);
	ASSERT_EQ(list->size(), 1u);

	const nws::Result<std::map<std::string, std::string>> locs = client.get_product_locations();
	ASSERT_TRUE(locs);
	EXPECT_EQ(locs->at("EWX"), "Austin/San Antonio");
	EXPECT_TRUE(locs->at("NONE").empty());

	ASSERT_TRUE(client.get_product_types_for_location("EWX"));
	ASSERT_TRUE(client.get_product_types());
	ASSERT_TRUE(client.get_products_by_type("CLI"));
	ASSERT_TRUE(client.get_product_locations_for_type("CLI"));
	ASSERT_TRUE(client.get_products_by_type_and_location("CLI", "EWX"));
	ASSERT_TRUE(client.get_latest_product("CLI", "EWX"));
	ASSERT_TRUE(client.get_product("p1"));

	EXPECT_EQ(server.requests().size(), 9u);
}

TEST(OpenApiCoverage, RadarAndRadioAllElevenOperations) {
	LoopbackServer server{[](const LoopbackRequest& req) {
		if (req.target.starts_with("/radar/servers/rds1")) {
			return http_response("200 OK", R"({"id":"rds1","reportingHost":"rds1-rpt.nws"})");
		}
		if (req.target.starts_with("/radar/servers")) {
			return http_response("200 OK",
								 R"({"@graph":[{"id":"rds1","ingestHost":"rds1-in.nws"}]})");
		}
		if (req.target.starts_with("/radar/stations/KEWX/alarms")) {
			return http_response("200 OK", R"({"@graph":[]})");
		}
		if (req.target.starts_with("/radar/stations/KEWX")) {
			return http_response("200 OK", R"({"id":"KEWX","properties":{"id":"KEWX"}})");
		}
		if (req.target.starts_with("/radar/stations")) {
			return http_response("200 OK",
								 R"({"features":[{"id":"KEWX","properties":{"id":"KEWX"}}]})");
		}
		if (req.target.ends_with("/broadcast")) {
			return http_response("200 OK", "<speak>NWR</speak>",
								 "Content-Type: application/ssml+xml\r\n");
		}
		return http_response("200 OK", R"({"@graph":[]})", "Content-Type: application/ld+json\r\n");
	}};

	nws::NWSClient client(make_config(server));
	ASSERT_TRUE(client.get_radar_profiler("PR01", {.time = "2026-01-01/PT1H", .interval = "PT1H"}));
	ASSERT_TRUE(client.get_radar_queue("rds1", {.limit = 10, .station = "KEWX", .resolution = 1}));
	const nws::Result<std::vector<nws::RadarServerProperties>> servers =
		client.get_radar_servers("ldm1");
	ASSERT_TRUE(servers);
	ASSERT_EQ(servers->size(), 1u);
	EXPECT_EQ((*servers)[0].host, "rds1-in.nws");
	const nws::Result<nws::RadarServerProperties> server_info =
		client.get_radar_server("rds1", "ldm1");
	ASSERT_TRUE(server_info);
	EXPECT_EQ(server_info->host, "rds1-rpt.nws");
	ASSERT_TRUE(client.get_radar_spgds("2026-01-01/PT1H"));
	ASSERT_TRUE(client.get_radar_stations(
		{.station_type = std::vector<std::string>{"WSR-88D"}, .host = "rds1"}));
	ASSERT_TRUE(client.get_radar_station("KEWX", {.reporting_host = "ldm1"}));
	ASSERT_TRUE(client.get_radar_station_alarms("KEWX"));
	ASSERT_TRUE(client.get_radio_transmitters("cur-1"));
	ASSERT_TRUE(client.get_radio_transmitter("WXK27"));
	const nws::Result<nws::RawResponse> broadcast = client.get_radio_broadcast("WXK27");
	ASSERT_TRUE(broadcast);
	EXPECT_EQ(broadcast->body, "<speak>NWR</speak>");

	EXPECT_EQ(server.requests().size(), 11u);
}

TEST(OpenApiCoverage, StationsTafsAndZonesAllFourteenOperations) {
	LoopbackServer server{[](const LoopbackRequest& req) {
		if (req.target.ends_with("/tafs/2026-01-01/1200")) {
			return http_response("200 OK", "<iwxxm:TAF/>",
								 "Content-Type: application/vnd.wmo.iwxxm+xml\r\n");
		}
		if (req.target.ends_with("/tafs") || req.target.ends_with("/radio")) {
			return http_response("200 OK", R"({"@graph":[]})");
		}
		if (req.target.ends_with("/forecast")) {
			return http_response(
				"200 OK",
				R"({"properties":{"zone":"https://api.weather.gov/zones/forecast/TXZ192","periods":[]}})");
		}
		if (req.target.starts_with("/zones/forecast/TXZ192/observations")) {
			return http_response("200 OK", R"({"features":[]})");
		}
		if (req.target.starts_with("/zones/forecast/TXZ192/stations")) {
			return http_response("200 OK", R"({"features":[]})");
		}
		if (req.target.starts_with("/zones/forecast/TXZ192")) {
			return http_response("200 OK", R"({"id":"TXZ192","properties":{"name":"Travis"}})");
		}
		if (req.target.starts_with("/zones")) {
			return http_response("200 OK", R"({"features":[]})");
		}
		if (req.target.find("/observations") != std::string::npos) {
			if (req.target.ends_with("/observations") ||
				req.target.find("/observations?") != std::string::npos) {
				return http_response("200 OK", R"({"features":[]})");
			}
			return http_response("200 OK", R"({"id":"obs1","properties":{"stationId":"KAUS"}})");
		}
		if (req.target == "/stations/KAUS") {
			return http_response("200 OK",
								 R"({"id":"KAUS","properties":{"stationIdentifier":"KAUS"}})");
		}
		return http_response("200 OK", R"({"features":[]})");
	}};

	nws::NWSClient client(make_config(server));
	ASSERT_TRUE(client.get_stations({.state = std::vector<std::string>{"TX"}, .limit = 5}));
	ASSERT_TRUE(client.get_station("KAUS"));
	ASSERT_TRUE(client.get_observations("KAUS", {.limit = 2}));
	ASSERT_TRUE(client.get_latest_observation("KAUS", true));
	ASSERT_TRUE(client.get_observation_at_time("KAUS", "2026-01-01T12:00:00Z"));
	ASSERT_TRUE(client.get_station_tafs("KAUS"));
	const nws::Result<nws::RawResponse> taf = client.get_station_taf("KAUS", "2026-01-01", "1200");
	ASSERT_TRUE(taf);
	EXPECT_EQ(taf->body, "<iwxxm:TAF/>");

	ASSERT_TRUE(
		client.get_zones({.area = std::vector<std::string>{"TX"}, .include_geometry = false}));
	ASSERT_TRUE(client.get_zone_observations("TXZ192", {.limit = 3}));
	const nws::Result<nws::ObservationCollectionResponse> bad_zone_obs =
		client.get_zone_observations("TXZ192", {.cursor = "unsupported"});
	ASSERT_FALSE(bad_zone_obs);
	EXPECT_EQ(bad_zone_obs.error().code, nws::ErrorCode::InvalidRequest);
	ASSERT_TRUE(client.get_zone_stations("TXZ192", {.limit = 3, .cursor = "next"}));
	ASSERT_TRUE(client.get_zones_by_type("forecast", {.limit = 3}));
	ASSERT_TRUE(client.get_zone("forecast", "TXZ192", "2026-01-01T00:00:00Z"));
	const nws::Result<nws::ZoneForecastProperties> zone_forecast =
		client.get_zone_forecast("forecast", "TXZ192");
	ASSERT_TRUE(zone_forecast);
	ASSERT_EQ(zone_forecast->zone.size(), 1u);
	EXPECT_EQ(zone_forecast->zone[0], "https://api.weather.gov/zones/forecast/TXZ192");
	ASSERT_TRUE(client.get_zone_radio("forecast", "TXZ192"));

	const std::vector<LoopbackRequest> reqs = server.requests();
	ASSERT_EQ(reqs.size(), 14u);
	EXPECT_EQ(reqs[3].target, "/stations/KAUS/observations/latest?require_qc=true");
	EXPECT_EQ(reqs[4].target, "/stations/KAUS/observations/2026-01-01T12%3A00%3A00Z");
	EXPECT_EQ(reqs[6].header("Accept"), "application/vnd.wmo.iwxxm+xml");
	EXPECT_EQ(reqs[9].target, "/zones/forecast/TXZ192/stations?limit=3&cursor=next");
}

TEST(OpenApiCoverage, RawJsonLdEndpointsValidateJsonAndMovedFromClientFailsCleanly) {
	LoopbackServer server{
		[](const LoopbackRequest&) { return http_response("200 OK", R"({"@graph":[]}trailing)"); }};
	nws::NWSClient client(make_config(server));
	const nws::Result<nws::RawResponse> bad = client.get_radio_transmitters();
	ASSERT_FALSE(bad);
	EXPECT_EQ(bad.error().code, nws::ErrorCode::ParseError);

	nws::NWSClient moved = std::move(client);
	(void)moved;
	const nws::Result<nws::RawResponse> after_move = client.get_radio_transmitters();
	ASSERT_FALSE(after_move);
	EXPECT_EQ(after_move.error().code, nws::ErrorCode::InvalidRequest);
	EXPECT_THROW((void)client.http_client(), std::logic_error);
	const nws::NWSClient& const_moved = client;
	EXPECT_THROW((void)const_moved.http_client(), std::logic_error);
}

} // namespace

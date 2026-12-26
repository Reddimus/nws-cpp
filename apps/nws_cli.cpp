#include "nws/nws.hpp"

#include <cctype>
#include <charconv>
#include <cmath>
#include <cstdlib>
#include <exception>
#include <format>
#include <iostream>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace {

std::optional<std::string> get_env_var(const char* name) {
#if defined(_WIN32)
	char* raw = nullptr;
	std::size_t len = 0;
	if (_dupenv_s(&raw, &len, name) != 0 || raw == nullptr) {
		return std::nullopt;
	}
	std::string value(raw);
	std::free(raw);
	if (value.empty()) {
		return std::nullopt;
	}
	return value;
#else
	const char* raw = std::getenv(name);
	if (raw == nullptr || raw[0] == '\0') {
		return std::nullopt;
	}
	return std::string(raw);
#endif
}

std::optional<double> parse_double_strict(const std::string& text) {
	if (text.empty() || std::isspace(static_cast<unsigned char>(text.front()))) {
		return std::nullopt;
	}
	std::size_t consumed = 0;
	const double value = std::stod(text, &consumed);
	if (consumed != text.size() || !std::isfinite(value)) {
		return std::nullopt;
	}
	return value;
}

std::optional<std::size_t> parse_positive_count(std::string_view text) {
	if (text.empty()) {
		return std::nullopt;
	}
	std::size_t value = 0;
	const std::from_chars_result r = std::from_chars(text.data(), text.data() + text.size(), value);
	if (r.ec != std::errc{} || r.ptr != text.data() + text.size() || value == 0) {
		return std::nullopt;
	}
	return value;
}

void print_usage() {
	std::cout << "nws_cli - National Weather Service command-line tool\n\n"
			  << "Usage:\n"
			  << "  nws_cli forecast <lat> <lon> [--units us|si] [--periods N]\n"
			  << "  nws_cli current  <lat> <lon>\n"
			  << "  nws_cli alerts   <state_code> [--limit N]\n"
			  << "  nws_cli --help\n\n"
			  << "Options:\n"
			  << "  --base-url <url>    Override API base URL (default: https://api.weather.gov)\n"
			  << "  --units us|si       Forecast unit system (default: us)\n"
			  << "  --periods N         Max forecast periods to print (default: 4)\n"
			  << "  --limit N           Max alerts to print (default: 5)\n";
}

nws::NWSClient make_client(const std::string& base_url) {
	nws::NWSClient::Config config;
	config.http.base_url = base_url;
	const std::optional<std::string> env_ua = get_env_var("NWS_USER_AGENT");
	config.http.user_agent = env_ua.value_or("(nws-cpp-cli, nws-cpp@example.com)");
	return nws::NWSClient(std::move(config));
}

int cmd_forecast(nws::NWSClient& client, double lat, double lon, std::optional<nws::UnitSystem> u,
				 std::size_t max_periods) {
	const nws::Result<nws::PointResponse> point = client.get_point(lat, lon);
	if (!point) {
		std::cerr << "Error resolving point: " << point.error().message << '\n';
		return 1;
	}
	const nws::Result<nws::ForecastResponse> forecast = client.get_forecast(
		point->properties.grid_id, point->properties.grid_x, point->properties.grid_y, u);
	if (!forecast) {
		std::cerr << "Error fetching forecast: " << forecast.error().message << '\n';
		return 1;
	}

	const std::string& city = point->properties.relative_location.properties.city;
	const std::string& state = point->properties.relative_location.properties.state;
	if (!city.empty()) {
		std::cout << "Forecast for " << city << ", " << state << " (" << point->properties.grid_id
				  << " " << point->properties.grid_x << "," << point->properties.grid_y << ")\n";
	} else {
		std::cout << "Forecast for " << lat << ", " << lon << " (" << point->properties.grid_id
				  << " " << point->properties.grid_x << "," << point->properties.grid_y << ")\n";
	}
	std::cout << "------------------------------------------------------------\n";

	std::size_t shown = 0;
	for (const nws::ForecastPeriod& period : forecast->properties.periods) {
		if (shown >= max_periods) {
			break;
		}
		std::cout << period.name << ": " << period.temperature << period.temperature_unit << " | "
				  << period.wind_direction << " " << period.wind_speed << " | "
				  << period.short_forecast << '\n';
		++shown;
	}
	return 0;
}

int cmd_current(nws::NWSClient& client, double lat, double lon) {
	const nws::Result<nws::ObservationResponse> obs = client.get_current_weather(lat, lon);
	if (!obs) {
		std::cerr << "Error fetching current weather: " << obs.error().message << '\n';
		return 1;
	}
	std::cout << "Station: " << obs->properties.station_id << " (" << obs->properties.station_name
			  << ")\n";
	if (obs->properties.temperature.has_value()) {
		const nws::QuantitativeValue temp_c =
			obs->properties.temperature.unit == nws::Unit::DegC
				? obs->properties.temperature
				: obs->properties.temperature.converted_to(nws::Unit::DegC);
		const nws::QuantitativeValue temp_f =
			obs->properties.temperature.unit == nws::Unit::DegF
				? obs->properties.temperature
				: obs->properties.temperature.converted_to(nws::Unit::DegF);
		if (temp_c.has_value()) {
			std::cout << std::format("Temperature: {:.1f} C", *temp_c.value);
			if (temp_f.has_value()) {
				std::cout << std::format(" ({:.1f} F)", *temp_f.value);
			}
		} else {
			std::cout << std::format("Temperature: {:.1f} {}", *obs->properties.temperature.value,
									 nws::to_string(obs->properties.temperature.unit));
		}
		std::cout << '\n';
	}
	if (!obs->properties.text_description.empty()) {
		std::cout << "Conditions:  " << obs->properties.text_description << '\n';
	}
	if (obs->properties.relative_humidity.has_value()) {
		std::cout << std::format("Humidity:    {:.1f}%\n",
								 *obs->properties.relative_humidity.value);
	}
	return 0;
}

int cmd_alerts(nws::NWSClient& client, const std::string& area, std::size_t max_alerts) {
	const nws::Result<nws::AlertCollectionResponse> alerts = client.get_active_alerts_by_area(area);
	if (!alerts) {
		std::cerr << "Error fetching alerts: " << alerts.error().message << '\n';
		return 1;
	}
	std::cout << "Active NWS Alerts for " << area << " (" << alerts->features.size() << " total)\n";
	std::cout << "------------------------------------------------------------\n";
	if (alerts->features.empty()) {
		std::cout << "No active alerts.\n";
		return 0;
	}
	std::size_t shown = 0;
	for (const nws::AlertFeature& feat : alerts->features) {
		if (shown >= max_alerts) {
			break;
		}
		std::cout << "[" << nws::to_string(feat.properties.severity) << "] "
				  << feat.properties.event << " - " << feat.properties.area_desc << '\n';
		if (feat.properties.headline && !feat.properties.headline->empty()) {
			std::cout << "  " << *feat.properties.headline << '\n';
		}
		++shown;
	}
	return 0;
}

} // namespace

int main(int argc, char** argv) {
	if (argc < 2) {
		print_usage();
		return 1;
	}
	const std::string_view command = argv[1];
	if (command == "--help" || command == "-h") {
		print_usage();
		return 0;
	}

	std::string base_url = "https://api.weather.gov";
	std::optional<nws::UnitSystem> units;
	std::size_t periods = 4;
	std::size_t limit = 5;
	std::vector<std::string> positional;

	for (int i = 2; i < argc; ++i) {
		const std::string_view arg = argv[i];
		if (arg == "--help" || arg == "-h") {
			print_usage();
			return 0;
		}
		auto require_value = [&](std::string_view flag) -> std::optional<std::string_view> {
			if (i + 1 >= argc) {
				std::cerr << "Missing value for " << flag << '\n';
				return std::nullopt;
			}
			return std::string_view(argv[++i]);
		};
		if (arg == "--base-url") {
			const std::optional<std::string_view> val = require_value(arg);
			if (!val) {
				return 1;
			}
			if (val->empty()) {
				std::cerr << "Invalid --base-url value (must be non-empty)\n";
				return 1;
			}
			base_url = std::string(*val);
		} else if (arg == "--units") {
			const std::optional<std::string_view> val = require_value(arg);
			if (!val) {
				return 1;
			}
			if (*val == "si" || *val == "SI") {
				units = nws::UnitSystem::SI;
			} else if (*val == "us" || *val == "US") {
				units = nws::UnitSystem::US;
			} else {
				std::cerr << "Invalid --units value '" << *val << "' (expected us or si)\n";
				return 1;
			}
		} else if (arg == "--periods") {
			const std::optional<std::string_view> val = require_value(arg);
			const std::optional<std::size_t> parsed =
				val ? parse_positive_count(*val) : std::nullopt;
			if (!parsed) {
				std::cerr << "Invalid --periods value (expected positive integer)\n";
				return 1;
			}
			periods = *parsed;
		} else if (arg == "--limit") {
			const std::optional<std::string_view> val = require_value(arg);
			const std::optional<std::size_t> parsed =
				val ? parse_positive_count(*val) : std::nullopt;
			if (!parsed) {
				std::cerr << "Invalid --limit value (expected positive integer)\n";
				return 1;
			}
			limit = *parsed;
		} else if (arg.starts_with("--") ||
				   (arg.size() >= 2 && arg[0] == '-' &&
					!std::isdigit(static_cast<unsigned char>(arg[1])) && arg[1] != '.')) {
			std::cerr << "Unknown option: " << arg << '\n';
			return 1;
		} else {
			positional.emplace_back(arg);
		}
	}

	nws::NWSClient client = make_client(base_url);
	try {
		if (command == "forecast" && positional.size() == 2) {
			const std::optional<double> lat = parse_double_strict(positional[0]);
			const std::optional<double> lon = parse_double_strict(positional[1]);
			if (!lat || !lon) {
				std::cerr << "Invalid coordinates\n";
				return 1;
			}
			return cmd_forecast(client, *lat, *lon, units, periods);
		}
		if (command == "current" && positional.size() == 2) {
			const std::optional<double> lat = parse_double_strict(positional[0]);
			const std::optional<double> lon = parse_double_strict(positional[1]);
			if (!lat || !lon) {
				std::cerr << "Invalid coordinates\n";
				return 1;
			}
			return cmd_current(client, *lat, *lon);
		}
		if (command == "alerts" && positional.size() == 1) {
			return cmd_alerts(client, positional[0], limit);
		}
	} catch (const std::exception& ex) {
		std::cerr << "Invalid argument: " << ex.what() << '\n';
		return 1;
	}

	print_usage();
	return 1;
}

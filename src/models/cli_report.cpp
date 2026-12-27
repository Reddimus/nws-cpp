// Copyright (c) 2026 PredictionMarketsAI
// SPDX-License-Identifier: MIT

#include "nws/models/cli_report.hpp"

#include <array>
#include <cctype>
#include <charconv>
#include <glaze/glaze.hpp>
#include <glaze/json/generic.hpp>
#include <string>
#include <string_view>

#include "glaze_detail.hpp"

namespace nws {

namespace {

std::vector<std::string_view> lines_of(std::string_view text) {
	std::vector<std::string_view> out;
	std::size_t start = 0;
	while (start <= text.size()) {
		std::size_t nl = text.find('\n', start);
		if (nl == std::string_view::npos) {
			out.push_back(text.substr(start));
			break;
		}
		std::string_view ln = text.substr(start, nl - start);
		if (!ln.empty() && ln.back() == '\r') {
			ln.remove_suffix(1);
		}
		out.push_back(ln);
		start = nl + 1;
	}
	return out;
}

std::size_t ifind(std::string_view hay, std::string_view needle) {
	if (needle.size() > hay.size()) {
		return std::string_view::npos;
	}
	for (std::size_t i = 0; i + needle.size() <= hay.size(); ++i) {
		bool ok = true;
		for (std::size_t j = 0; j < needle.size(); ++j) {
			if (std::toupper(static_cast<unsigned char>(hay[i + j])) !=
				std::toupper(static_cast<unsigned char>(needle[j]))) {
				ok = false;
				break;
			}
		}
		if (ok) {
			return i;
		}
	}
	return std::string_view::npos;
}

bool icontains(std::string_view hay, std::string_view needle) {
	return ifind(hay, needle) != std::string_view::npos;
}

// Parse the first whitespace-delimited observed-value token after MAXIMUM/MINIMUM.
// Missing sentinels ("M", "MM", "MSG") and non-temperature tokens yield nullopt
// rather than scanning across into the TIME or RECORD columns.
std::optional<double> first_observed_temp(std::string_view s) {
	std::size_t start = 0;
	while (start < s.size() && std::isspace(static_cast<unsigned char>(s[start]))) {
		++start;
	}
	if (start >= s.size()) {
		return std::nullopt;
	}
	std::size_t end = start;
	while (end < s.size() && !std::isspace(static_cast<unsigned char>(s[end]))) {
		++end;
	}
	std::string_view tok = s.substr(start, end - start);
	// NWS suffixes record-setting or record-tying observed temperatures with 'R' (or '*').
	if (tok.size() >= 2 && (tok.back() == 'R' || tok.back() == 'r' || tok.back() == '*')) {
		tok.remove_suffix(1);
	}
	int v = 0;
	const std::from_chars_result r = std::from_chars(tok.data(), tok.data() + tok.size(), v);
	if (r.ec != std::errc{} || r.ptr != tok.data() + tok.size()) {
		return std::nullopt;
	}
	return static_cast<double>(v);
}

// Month number from the first WHOLE word in `line` that exactly matches a
// 3-letter abbreviation ("JAN".."DEC", "SEPT") or full month name. Exact word
// matching avoids false positives on place names like "AUGUSTA", "MARQUETTE",
// or "JUNEAU".
int month_num(std::string_view line, std::size_t* month_end = nullptr) {
	static constexpr std::array<std::string_view, 12> kAbbr = {
		"JAN", "FEB", "MAR", "APR", "MAY", "JUN", "JUL", "AUG", "SEP", "OCT", "NOV", "DEC"};
	static constexpr std::array<std::string_view, 12> kFull = {
		"JANUARY", "FEBRUARY", "MARCH",		"APRIL",   "MAY",	   "JUNE",
		"JULY",	   "AUGUST",   "SEPTEMBER", "OCTOBER", "NOVEMBER", "DECEMBER"};
	std::size_t i = 0;
	while (i < line.size()) {
		while (i < line.size() && !std::isalpha(static_cast<unsigned char>(line[i]))) {
			++i;
		}
		std::size_t j = i;
		while (j < line.size() && std::isalpha(static_cast<unsigned char>(line[j]))) {
			++j;
		}
		const std::size_t len = j - i;
		if (len >= 3 && len <= 9) {
			std::array<char, 9> buf{};
			for (std::size_t k = 0; k < len; ++k) {
				buf[k] = static_cast<char>(std::toupper(static_cast<unsigned char>(line[i + k])));
			}
			const std::string_view word(buf.data(), len);
			for (int m = 0; m < 12; ++m) {
				const std::size_t idx = static_cast<std::size_t>(m);
				if (word == kAbbr[idx] || word == kFull[idx] || (m == 8 && word == "SEPT")) {
					if (month_end != nullptr) {
						*month_end = j;
					}
					return m + 1;
				}
			}
		}
		i = j;
	}
	return 0;
}

// Advance `pos` to the next unsigned integer token in `line`, returning its value.
std::optional<int> next_unsigned_int(std::string_view line, std::size_t& pos) {
	while (pos < line.size()) {
		while (pos < line.size() && !std::isdigit(static_cast<unsigned char>(line[pos]))) {
			++pos;
		}
		std::size_t end = pos;
		while (end < line.size() && std::isdigit(static_cast<unsigned char>(line[end]))) {
			++end;
		}
		if (end == pos) {
			return std::nullopt;
		}
		int value = 0;
		const std::from_chars_result parsed =
			std::from_chars(line.data() + pos, line.data() + end, value);
		pos = end;
		if (parsed.ec == std::errc{}) {
			return value;
		}
	}
	return std::nullopt;
}

bool is_upper_alnum(char c) noexcept {
	return (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
}

bool is_non_conus_wmo_header(std::string_view ln) noexcept {
	return ln.size() >= 11 && (ln.starts_with("CD") || ln.starts_with("CX")) && ln[6] == ' ' &&
		   (ln[7] == 'P' || ln[7] == 'T');
}

/// Parse the fixed-width tabular CF6 (Preliminary Local Climatological Data,
/// WS Form F-6) layout. CF6 differs from CLI by carrying a full month of
/// daily rows; we return the most recent day with both tmax and tmin present.
/// CF6 sample row: " 1  66  57  62  -5   3   0    T  0.0 ..."
/// columns: DY MAX MIN AVG DEP HDD CDD WTR SNW ...
Result<CliReport> parse_cf6_product_text(std::string_view product_text) {
	CliReport r;
	r.source = "nws_api_cf6";
	r.is_preliminary = icontains(product_text, "PRELIMINARY");
	r.is_corrected = icontains(product_text, "CORRECTED") || icontains(product_text, "...COR");

	int month = 0;
	int year = 0;
	std::string station_3letter;
	bool non_conus_wmo = false;
	bool past_data_header = false;
	int best_day = 0;
	std::optional<double> best_tmax;
	std::optional<double> best_tmin;

	const std::vector<std::string_view> ls = lines_of(product_text);
	for (std::string_view ln : ls) {
		if (!non_conus_wmo && is_non_conus_wmo_header(ln)) {
			non_conus_wmo = true;
		}

		// "CF6ATL" / "CF61V4" / "CF6HNL" -> station_3letter
		if (station_3letter.empty()) {
			std::size_t cf6_pos = ln.find("CF6");
			if (cf6_pos != std::string_view::npos && cf6_pos + 6 <= ln.size()) {
				const bool at_boundary = cf6_pos + 6 == ln.size() ||
										 !std::isalnum(static_cast<unsigned char>(ln[cf6_pos + 6]));
				const std::string_view cand = ln.substr(cf6_pos + 3, 3);
				bool valid = at_boundary && cand.size() == 3;
				for (char c : cand) {
					if (!is_upper_alnum(c)) {
						valid = false;
						break;
					}
				}
				if (valid) {
					station_3letter = std::string(cand);
				}
			}
		}

		if (month == 0) {
			const std::size_t month_pos = ifind(ln, "MONTH:");
			if (month_pos != std::string_view::npos) {
				const int m = month_num(ln.substr(month_pos + 6));
				if (m != 0) {
					month = m;
				}
			}
		}

		if (year == 0) {
			const std::size_t year_pos = ifind(ln, "YEAR:");
			if (year_pos != std::string_view::npos) {
				std::size_t p = year_pos + 5;
				while (std::optional<int> v = next_unsigned_int(ln, p)) {
					if (*v >= 1900 && *v <= 2200) {
						year = *v;
						break;
					}
				}
			}
		}

		// Data header line carries both "DY" near start and "MAX" + "MIN" elsewhere.
		if (!past_data_header) {
			const std::size_t dy = ln.find("DY");
			if (dy != std::string_view::npos && dy < 5 &&
				ln.find("MAX") != std::string_view::npos &&
				ln.find("MIN") != std::string_view::npos) {
				past_data_header = true;
				continue;
			}
		} else {
			// Trim leading whitespace + skip blanks / separators.
			std::size_t s = 0;
			while (s < ln.size() && std::isspace(static_cast<unsigned char>(ln[s]))) {
				++s;
			}
			if (s >= ln.size() || ln[s] == '=') {
				continue;
			}
			// Stop on summary rows ("SM ...", "AV ...", "NOTES:", "$$").
			std::string_view body = ln.substr(s);
			if (body.starts_with("SM ") || body.starts_with("AV ") || body.starts_with("NOTES") ||
				body.starts_with("$$") || body.starts_with("MAX(") || body.starts_with("MISC")) {
				break;
			}
			// Tokenize whitespace-separated columns.
			std::vector<std::string_view> toks;
			std::size_t i = s;
			while (i < ln.size()) {
				while (i < ln.size() && std::isspace(static_cast<unsigned char>(ln[i]))) {
					++i;
				}
				std::size_t j = i;
				while (j < ln.size() && !std::isspace(static_cast<unsigned char>(ln[j]))) {
					++j;
				}
				if (j > i) {
					toks.push_back(ln.substr(i, j - i));
				}
				i = j;
			}
			if (toks.size() < 3) {
				continue;
			}
			// Token 0 must be a complete day integer (1..31).
			int day = 0;
			const std::from_chars_result day_parsed =
				std::from_chars(toks[0].data(), toks[0].data() + toks[0].size(), day);
			if (day_parsed.ec != std::errc{} || day_parsed.ptr != toks[0].data() + toks[0].size() ||
				day < 1 || day > 31) {
				continue;
			}
			// Tokens 1 and 2 = MAX, MIN. "M" means missing.
			auto parse_temp = [](std::string_view t) -> std::optional<double> {
				if (t == "M" || t == "T") {
					return std::nullopt;
				}
				int v = 0;
				const std::from_chars_result parsed =
					std::from_chars(t.data(), t.data() + t.size(), v);
				if (parsed.ec != std::errc{} || parsed.ptr != t.data() + t.size()) {
					return std::nullopt;
				}
				return static_cast<double>(v);
			};
			const std::optional<double> tmax = parse_temp(toks[1]);
			const std::optional<double> tmin = parse_temp(toks[2]);
			if (tmax.has_value() && tmin.has_value() && day > best_day) {
				best_day = day;
				best_tmax = tmax;
				best_tmin = tmin;
			}
		}
	}

	if (month == 0 || year == 0 || best_day == 0) {
		return std::unexpected(Error::parse("unrecognized CLI/CF6 product layout"));
	}
	char buf[11];
	std::snprintf(buf, sizeof(buf), "%04d-%02d-%02d", year, month, best_day);
	r.date = buf;
	if (!station_3letter.empty()) {
		r.station = non_conus_wmo ? station_3letter : ("K" + station_3letter);
	}
	r.tmax_f = best_tmax;
	r.tmin_f = best_tmin;
	return r;
}

} // namespace

Result<CliReport> parse_cli_product_text(std::string_view product_text) {
	if (product_text.empty()) {
		return std::unexpected(Error::parse("empty CLI product text"));
	}
	// CF6 (PRELIMINARY LOCAL CLIMATOLOGICAL DATA, WS Form F-6) uses a fixed-
	// width tabular format that the CLI keyword parser below cannot read.
	// Detect on the F-6 banner and route to the CF6-specific parser.
	if (icontains(product_text, "WS FORM: F-6") || icontains(product_text, "WS FORM F-6") ||
		icontains(product_text, "WS FORM:  F-6")) {
		return parse_cf6_product_text(product_text);
	}
	CliReport r;
	r.source = "nws_api_cli";
	r.is_preliminary = true;
	r.is_corrected = icontains(product_text, "CORRECTED") || icontains(product_text, "...COR");

	const std::vector<std::string_view> ls = lines_of(product_text);
	std::string cli_site_3letter;
	std::string fallback_k_icao;
	bool non_conus_wmo = false;
	bool seen_temperature = false;
	bool in_temperature = false;
	for (std::string_view raw : ls) {
		std::string_view ln = raw;

		// AWIPS PIL line: "CLINYC" or "CLINYC...CORRECTED" -> preferred CLI site id.
		if (cli_site_3letter.empty()) {
			std::size_t s = 0;
			while (s < ln.size() && std::isspace(static_cast<unsigned char>(ln[s]))) {
				++s;
			}
			const std::string_view trimmed = ln.substr(s);
			if (trimmed.size() >= 6 && trimmed.starts_with("CLI")) {
				const bool at_boundary =
					trimmed.size() == 6 || !std::isalnum(static_cast<unsigned char>(trimmed[6]));
				const std::string_view cand = trimmed.substr(3, 3);
				bool valid = at_boundary;
				for (char c : cand) {
					if (!is_upper_alnum(c)) {
						valid = false;
						break;
					}
				}
				if (valid) {
					cli_site_3letter = std::string(cand);
				}
			}
		}

		// WMO/AWIPS header: "CDUS41 KOKX 170800" (CONUS) or "CDAK47 PAJK 261350" (AK/HI/PR).
		if (!non_conus_wmo && is_non_conus_wmo_header(ln)) {
			non_conus_wmo = true;
		}
		if (fallback_k_icao.empty()) {
			std::size_t kpos = ln.find(" K");
			while (kpos != std::string_view::npos && kpos + 5 <= ln.size()) {
				const bool at_boundary = kpos + 5 == ln.size() ||
										 !std::isalnum(static_cast<unsigned char>(ln[kpos + 5]));
				const std::string_view cand = ln.substr(kpos + 1, 4);
				bool icao = at_boundary && cand.size() == 4 && cand[0] == 'K';
				for (std::size_t j = 1; j < cand.size() && icao; ++j) {
					if (!std::isupper(static_cast<unsigned char>(cand[j]))) {
						icao = false;
					}
				}
				if (icao) {
					fallback_k_icao = std::string(cand);
					break;
				}
				kpos = ln.find(" K", kpos + 1);
			}
		}

		// "CLIMATE SUMMARY FOR MAY 16 2026" / "...FOR DECEMBER 25 2026..."
		if (r.date.empty()) {
			const std::size_t for_pos = ifind(ln, "FOR ");
			if (for_pos != std::string_view::npos) {
				const std::string_view after_for = ln.substr(for_pos + 4);
				std::size_t month_end = 0;
				const int mm = month_num(after_for, &month_end);
				if (mm != 0) {
					std::optional<int> dd;
					std::optional<int> yyyy;
					// Scan the day and year after the month.
					std::size_t p = month_end;
					while (std::optional<int> v = next_unsigned_int(after_for, p)) {
						if (!dd && *v >= 1 && *v <= 31) {
							dd = v;
						} else if (!yyyy && *v >= 1900 && *v <= 2200) {
							yyyy = v;
						}
					}
					if (dd && yyyy) {
						char buf[11];
						std::snprintf(buf, sizeof(buf), "%04d-%02d-%02d", *yyyy, mm, *dd);
						r.date = buf;
					}
				}
			}
		}

		if (!seen_temperature && icontains(ln, "TEMPERATURE")) {
			seen_temperature = true;
			in_temperature = true;
			continue;
		}
		if (in_temperature && (icontains(ln, "PRECIPITATION") || icontains(ln, "WIND") ||
							   icontains(ln, "RELATIVE") || icontains(ln, "NORMALS"))) {
			in_temperature = false;
		}
		if (in_temperature && !r.tmax_f && icontains(ln, "MAXIMUM")) {
			r.tmax_f = first_observed_temp(ln.substr(ifind(ln, "MAXIMUM") + 7));
		}
		if (in_temperature && !r.tmin_f && icontains(ln, "MINIMUM")) {
			r.tmin_f = first_observed_temp(ln.substr(ifind(ln, "MINIMUM") + 7));
		}
	}

	if (!cli_site_3letter.empty()) {
		r.station = non_conus_wmo ? cli_site_3letter : ("K" + cli_site_3letter);
	} else if (!fallback_k_icao.empty()) {
		r.station = std::move(fallback_k_icao);
	}

	if (r.station.empty() && r.date.empty() && !r.tmax_f && !r.tmin_f) {
		return std::unexpected(Error::parse("unrecognized CLI/CF6 product layout"));
	}
	return r;
}

Result<std::vector<CliReport>> parse_iem_cli_json(std::string_view json) {
	Result<glz::generic> root = detail::parse_root(json);
	if (!root) {
		return std::unexpected(root.error());
	}
	const glz::generic* results = detail::find_array(*root, "results");
	if (!results) {
		results = detail::find_array(*root, "data");
	}
	if (!results) {
		return std::unexpected(Error::parse("IEM cli.py: no results array"));
	}
	std::vector<CliReport> out;
	const glz::generic::array_t& arr = results->get_array();
	for (const glz::generic& row : arr) {
		CliReport r;
		r.source = "iem_json";
		r.is_preliminary = true;
		r.station = detail::get_string(row, "station");
		r.date = detail::get_string(row, "valid");
		if (r.date.empty()) {
			r.date = detail::get_string(row, "date");
		}
		r.tmax_f = detail::get_optional_double(row, "high");
		r.tmin_f = detail::get_optional_double(row, "low");
		if (!r.date.empty()) {
			out.push_back(std::move(r));
		}
	}
	return out;
}

} // namespace nws

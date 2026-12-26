// Copyright (c) 2026 PredictionMarketsAI
// SPDX-License-Identifier: MIT

#include "nws/models/cli_report.hpp"
#include "nws/models/nbp_bulletin.hpp"

#include <gtest/gtest.h>
#include <string>
#include <vector>

namespace nws {
namespace {

constexpr const char* kCli = "000\n"
							 "CDUS41 KOKX 161000\n"
							 "CLINYC\n"
							 "\n"
							 "CLIMATE REPORT\n"
							 "NATIONAL WEATHER SERVICE NEW YORK NY\n"
							 "600 AM EDT FRI MAY 16 2026\n"
							 "\n"
							 "...THE NEW YORK CENTRAL PARK CLIMATE SUMMARY FOR MAY 16 2026...\n"
							 "\n"
							 "TEMPERATURE (F)\n"
							 " YESTERDAY\n"
							 "  MAXIMUM         72   320 PM\n"
							 "  MINIMUM         55   500 AM\n"
							 "PRECIPITATION (IN)\n"
							 "  YESTERDAY        0.00\n";

TEST(CliReport, ParsesProductText) {
	Result<CliReport> r = parse_cli_product_text(kCli);
	ASSERT_TRUE(r.has_value()) << r.error().message;
	EXPECT_EQ(r->date, "2026-05-16");
	ASSERT_TRUE(r->tmax_f.has_value());
	ASSERT_TRUE(r->tmin_f.has_value());
	EXPECT_DOUBLE_EQ(*r->tmax_f, 72.0);
	EXPECT_DOUBLE_EQ(*r->tmin_f, 55.0);
	EXPECT_FALSE(r->is_corrected);
	EXPECT_TRUE(r->is_preliminary);
	EXPECT_EQ(r->station, "KNYC");
	EXPECT_EQ(r->source, "nws_api_cli");
}

TEST(CliReport, DetectsCorrectedReissue) {
	std::string corrected = std::string("CDUS41 KOKX 161200 CCA\nCLINYC...CORRECTED\n") + kCli;
	Result<CliReport> r = parse_cli_product_text(corrected);
	ASSERT_TRUE(r.has_value());
	EXPECT_TRUE(r->is_corrected);
	EXPECT_EQ(r->station, "KNYC");
}

TEST(CliReport, RejectsEmpty) {
	EXPECT_FALSE(parse_cli_product_text("").has_value());
}

TEST(CliReport, OverflowIntegerDoesNotFlipSign) {
	const std::string text = "CDUS41 KOKX 161000\nCLINYC\nCLIMATE SUMMARY FOR MAY 16 2026\n"
							 "TEMPERATURE (F)\n  MAXIMUM -999999999999999 320 PM\n";
	Result<CliReport> r = parse_cli_product_text(text);
	ASSERT_TRUE(r.has_value());
	EXPECT_FALSE(r->tmax_f.has_value());
}

TEST(CliReport, CityNameWithMonthPrefixDoesNotCorruptDate) {
	struct Case {
		const char* header;
		const char* headline;
		const char* expected_station;
	};
	for (const Case& tc : {
			 Case{"CDUS42 KCAE 260530\nCLIAGS\n",
				  "...THE AUGUSTA BUSH FIELD GA CLIMATE SUMMARY FOR DECEMBER 25 2026...", "KAGS"},
			 Case{"CDUS43 KMQT 260511\nCLIMQT\n",
				  "...THE MARQUETTE MI CLIMATE SUMMARY FOR DECEMBER 25 2026...", "KMQT"},
			 Case{"CDAK47 PAJK 261350\nCLIJNU\n",
				  "...THE JUNEAU CLIMATE SUMMARY FOR DECEMBER 25 2026...", "JNU"},
			 Case{"CDUS45 KPUB 260530\nCLI1V4\n",
				  "...THE ALAMOSA CO CLIMATE SUMMARY FOR DECEMBER 25 2026...", "K1V4"},
			 Case{"CDUS42 KCAE 260530\n",
				  "...THE AUGUSTA BUSH FIELD GA CLIMATE SUMMARY FOR DECEMBER 25 2026...", "KCAE"},
		 }) {
		const std::string text = std::string(tc.header) + tc.headline +
								 "\nTEMPERATURE (F)\n  MAXIMUM         47   4:35 PM  81 2015\n"
								 "  MINIMUM         27  11:59 PM   6 1983\n";
		const Result<CliReport> r = parse_cli_product_text(text);
		ASSERT_TRUE(r.has_value()) << tc.headline;
		EXPECT_EQ(r->station, tc.expected_station) << tc.headline;
		EXPECT_EQ(r->date, "2026-12-25") << tc.headline;
		ASSERT_TRUE(r->tmax_f.has_value());
		ASSERT_TRUE(r->tmin_f.has_value());
		EXPECT_DOUBLE_EQ(*r->tmax_f, 47.0);
		EXPECT_DOUBLE_EQ(*r->tmin_f, 27.0);
	}
}

TEST(CliReport, MissingObservedTempReturnsNulloptAndSupportsRecordSuffix) {
	const std::string missing_text =
		"CDUS42 KCAE 260530\n"
		"...THE AUGUSTA BUSH FIELD GA CLIMATE SUMMARY FOR DECEMBER 25 2026...\n"
		"TEMPERATURE (F)\n"
		" YESTERDAY\n"
		"  MAXIMUM         MM      MM    81  2015  60  MM  80\n"
		"  MINIMUM         M       M      6  1983  36   M  47\n"
		"PRECIPITATION (IN)\n"
		"  YESTERDAY        0.00\n"
		"THE AUGUSTA BUSH FIELD GA CLIMATE NORMALS FOR TODAY\n"
		" MAXIMUM TEMPERATURE (F)   60   81   2021\n"
		" MINIMUM TEMPERATURE (F)   36    9   1983\n";
	const Result<CliReport> missing = parse_cli_product_text(missing_text);
	ASSERT_TRUE(missing.has_value());
	EXPECT_EQ(missing->date, "2026-12-25");
	EXPECT_FALSE(missing->tmax_f.has_value());
	EXPECT_FALSE(missing->tmin_f.has_value());

	const std::string record_text = "NATIONAL WEATHER SERVICE KANSAS CITY MO\n"
									"CLIMATE SUMMARY FOR MAY 16 2026\n"
									"TEMPERATURE (F)\n"
									"  MAXIMUM         92R   315 PM  92  2026\n"
									"  MINIMUM         -5*   545 AM  -5  2026\n";
	const Result<CliReport> record = parse_cli_product_text(record_text);
	ASSERT_TRUE(record.has_value());
	EXPECT_TRUE(record->station.empty()); // " KANSAS" must not match as "KANS"
	ASSERT_TRUE(record->tmax_f.has_value());
	ASSERT_TRUE(record->tmin_f.has_value());
	EXPECT_DOUBLE_EQ(*record->tmax_f, 92.0);
	EXPECT_DOUBLE_EQ(*record->tmin_f, -5.0);
}

TEST(CliReport, Cf6RejectsPartialTokenDaysAndTemps) {
	const std::string cf6 = "CF6ATL\n"
							"PRELIMINARY LOCAL CLIMATOLOGICAL DATA (WS FORM: F-6)\n"
							"STATION: MARBLEHEAD   MONTH: DECEMBER\n"
							"YEAR: 2026\n"
							"DY MAX MIN AVG\n"
							" 5  70  50  60\n"
							"12-26-2026 99 88 93\n"
							" 6  75X 55  65\n";
	const Result<CliReport> r = parse_cli_product_text(cf6);
	ASSERT_TRUE(r.has_value());
	EXPECT_EQ(r->date, "2026-12-05");
	ASSERT_TRUE(r->tmax_f.has_value());
	ASSERT_TRUE(r->tmin_f.has_value());
	EXPECT_DOUBLE_EQ(*r->tmax_f, 70.0);
	EXPECT_DOUBLE_EQ(*r->tmin_f, 50.0);

	const std::string cf6_hnl = "CDHW40 PHFO 261010\nCF6HNL\n"
								"PRELIMINARY LOCAL CLIMATOLOGICAL DATA (WS FORM: F-6)\n"
								"MONTH: DECEMBER\nYEAR: 2026\nDY MAX MIN AVG\n 5  84  71  78\n";
	const Result<CliReport> hnl = parse_cli_product_text(cf6_hnl);
	ASSERT_TRUE(hnl.has_value());
	EXPECT_EQ(hnl->station, "HNL");

	const std::string cf6_alnum = "CXUS55 KBOU 261010\nCF61V4\n"
								  "PRELIMINARY LOCAL CLIMATOLOGICAL DATA (WS FORM: F-6)\n"
								  "MONTH: DECEMBER\nYEAR: 2026\nDY MAX MIN AVG\n 5  44  18  31\n";
	const Result<CliReport> alnum = parse_cli_product_text(cf6_alnum);
	ASSERT_TRUE(alnum.has_value());
	EXPECT_EQ(alnum->station, "K1V4");
}

// CF6 sample modelled on the live `api.weather.gov` `CF6ATL` product format
// (May 2026). Verifies the fixed-width tabular parser branch.
constexpr const char* kCf6 =
	"\n000\n"
	"CXUS52 KFFC 241010\n"
	"CF6ATL\n"
	"PRELIMINARY LOCAL CLIMATOLOGICAL DATA (WS FORM: F-6)\n"
	"\n"
	"                                          STATION:   ATLANTA\n"
	"                                          MONTH:     MAY\n"
	"                                          YEAR:      2026\n"
	"                                          LATITUDE:   33 39 N      \n"
	"                                          LONGITUDE:  84 26 W    \n"
	"\n"
	"  TEMPERATURE IN F:       :PCPN:    SNOW:  WIND      :SUNSHINE: SKY     :PK WND \n"
	"================================================================================\n"
	"1   2   3   4   5  6A  6B    7    8   9   10  11  12  13   14  15   16   17  18\n"
	"                                     12Z  AVG MX 2MIN\n"
	"DY MAX MIN AVG DEP HDD CDD  WTR  SNW DPTH SPD SPD DIR MIN PSBL S-S WX    SPD DR\n"
	"================================================================================\n"
	"\n"
	" 1  66  57  62  -5   3   0    T  0.0    0  5.6 12  50   M    M  10        15  70\n"
	" 2  72  53  63  -5   2   0 0.01  0.0    0  9.3 26 310   M    M   6        37 320\n"
	"22  88  70  79   6   0  14 0.05  0.0    M  8.9 22 220   M    M   9 3      30 220\n"
	"23  85  69  77   4   0  12 0.43  0.0    0  8.5 17  80   M    M   9 13     22 100\n"
	"================================================================================\n"
	"SM 1848 1400        12 147  1.01  0.0    172.1          M      134              \n"
	"================================================================================\n";

TEST(CliReport, ParsesCf6Product) {
	Result<CliReport> r = parse_cli_product_text(kCf6);
	ASSERT_TRUE(r.has_value()) << r.error().message;
	// CF6 sample's most-recent populated day is May 23, 2026 — high 85, low 69.
	EXPECT_EQ(r->date, "2026-05-23");
	ASSERT_TRUE(r->tmax_f.has_value());
	ASSERT_TRUE(r->tmin_f.has_value());
	EXPECT_DOUBLE_EQ(*r->tmax_f, 85.0);
	EXPECT_DOUBLE_EQ(*r->tmin_f, 69.0);
	EXPECT_EQ(r->source, "nws_api_cf6");
	EXPECT_TRUE(r->is_preliminary); // sample carries the PRELIMINARY banner
	EXPECT_FALSE(r->is_corrected);
	EXPECT_EQ(r->station, "KATL"); // 3-letter ATL + K prefix
}

TEST(CliReport, ParsesIemJson) {
	const std::string json = R"({"results":[)"
							 R"({"station":"KNYC","valid":"2026-05-16","high":72,"low":55},)"
							 R"({"station":"KNYC","valid":"2026-05-15","high":70,"low":52}]})";
	Result<std::vector<CliReport>> r = parse_iem_cli_json(json);
	ASSERT_TRUE(r.has_value()) << r.error().message;
	ASSERT_EQ(r->size(), 2u);
	EXPECT_EQ((*r)[0].date, "2026-05-16");
	ASSERT_TRUE((*r)[0].tmax_f.has_value());
	EXPECT_DOUBLE_EQ(*(*r)[0].tmax_f, 72.0);
	EXPECT_DOUBLE_EQ(*(*r)[0].tmin_f, 55.0);
	EXPECT_EQ((*r)[0].source, "iem_json");
}

constexpr const char* kNbp = " KNYC   NBM V4.2 NBP GUIDANCE   5/17/2026  1200 UTC\n"
							 " UTC  18 00 06 12\n"
							 " TXN  68 55 52 70\n"
							 " TXNP5 67 54 51 69\n"
							 " TXNSD  3  2  2  3\n"
							 "$$\n"
							 " KBOS   NBM V4.2 NBP GUIDANCE   5/17/2026  1200 UTC\n"
							 " UTC  18 00 06 12\n"
							 " TXN  60 48 45 62\n"
							 "$$\n";

TEST(NbpBulletin, ParsesStationsRowsColumns) {
	Result<std::vector<NbpStation>> r = parse_nbp_bulletin(kNbp);
	ASSERT_TRUE(r.has_value()) << r.error().message;
	ASSERT_EQ(r->size(), 2u);

	const NbpStation& nyc = (*r)[0];
	EXPECT_EQ(nyc.station, "KNYC");
	EXPECT_NE(nyc.cycle_utc.find("1200 UTC"), std::string::npos);
	ASSERT_EQ(nyc.columns.size(), 4u);
	EXPECT_EQ(nyc.columns[0], "18");
	EXPECT_EQ(nyc.columns[3], "12");

	bool saw_p5 = false;
	for (const NbpRow& row : nyc.rows) {
		if (row.label == "TXNP5") {
			saw_p5 = true;
			ASSERT_EQ(row.values.size(), 4u);
			ASSERT_TRUE(row.values[0].has_value());
			EXPECT_EQ(*row.values[0], 67);
			EXPECT_EQ(*row.values[3], 69);
		}
	}
	EXPECT_TRUE(saw_p5);

	EXPECT_EQ((*r)[1].station, "KBOS");
}

TEST(NbpBulletin, RejectsEmpty) {
	EXPECT_FALSE(parse_nbp_bulletin("").has_value());
}

} // namespace
} // namespace nws

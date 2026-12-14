#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <string>
#include <string_view>
#include <vector>

#include "fuzz/fuzz_targets.hpp"

namespace {

std::vector<char> read_exact_bytes(const std::filesystem::path& path) {
	std::ifstream file(path, std::ios::binary | std::ios::ate);
	if (!file) {
		return {};
	}
	const std::streamsize size = file.tellg();
	if (size <= 0) {
		return {};
	}
	file.seekg(0, std::ios::beg);
	// Exact-sized allocation without a trailing NUL so ASan redzones detect any over-read.
	std::vector<char> buffer(static_cast<std::size_t>(size));
	file.read(buffer.data(), size);
	return buffer;
}

std::vector<std::filesystem::path> sorted_seed_files(std::string_view target_name) {
	const std::filesystem::path dir =
		std::filesystem::path(NWS_FUZZ_CORPUS_DIR) / std::filesystem::path(target_name);
	std::vector<std::filesystem::path> files;
	if (!std::filesystem::exists(dir)) {
		return files;
	}
	for (const std::filesystem::directory_entry& entry : std::filesystem::directory_iterator(dir)) {
		if (entry.is_regular_file()) {
			files.push_back(entry.path());
		}
	}
	std::sort(files.begin(), files.end());
	return files;
}

template <typename Runner>
void replay_corpus(std::string_view target_name, Runner&& run) {
	const std::vector<std::filesystem::path> files = sorted_seed_files(target_name);
	ASSERT_FALSE(files.empty()) << "No seed files found for " << target_name;
	for (const std::filesystem::path& path : files) {
		const std::vector<char> exact = read_exact_bytes(path);
		const std::string_view view(exact.data(), exact.size());
		run(view);
		// Also test every non-empty prefix in an exact-sized buffer for bounded-read safety.
		const std::size_t prefix_cap = std::min<std::size_t>(exact.size(), 32);
		for (std::size_t len = 1; len < prefix_cap; ++len) {
			const std::vector<char> prefix(exact.begin(),
										   exact.begin() + static_cast<std::ptrdiff_t>(len));
			run(std::string_view(prefix.data(), prefix.size()));
		}
	}
}

TEST(FuzzCorpusReplay, Models) {
	replay_corpus("fuzz_models", nws::fuzz::run_models);
}

TEST(FuzzCorpusReplay, Error) {
	replay_corpus("fuzz_error", nws::fuzz::run_error);
}

TEST(FuzzCorpusReplay, UrlAndPagination) {
	replay_corpus("fuzz_url_pagination", nws::fuzz::run_url_pagination);
}

TEST(FuzzCorpusReplay, TextProducts) {
	replay_corpus("fuzz_text_products", nws::fuzz::run_text_products);
}

} // namespace

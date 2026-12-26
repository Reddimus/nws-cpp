#include "nws/http_client.hpp"

#include <algorithm>
#include <curl/curl.h>
#include <limits>
#include <memory>

namespace nws {
namespace {

class CurlRuntime {
public:
	CurlRuntime() : status_(curl_global_init(CURL_GLOBAL_DEFAULT)) {}
	~CurlRuntime() {
		if (status_ == CURLE_OK) {
			curl_global_cleanup();
		}
	}
	CurlRuntime(const CurlRuntime&) = delete;
	CurlRuntime& operator=(const CurlRuntime&) = delete;
	[[nodiscard]] CURLcode status() const noexcept { return status_; }

private:
	CURLcode status_;
};

std::shared_ptr<const CurlRuntime> runtime() {
	static const std::shared_ptr<const CurlRuntime> value = std::make_shared<const CurlRuntime>();
	return value;
}

struct ResponseSink {
	HttpResponse response{};
	std::size_t limit;
	bool overflowed{false};
};

// Libcurl's C stack must never unwind through a C++ allocation failure.
template <typename Handler>
std::size_t run_sink_callback(char* data, std::size_t size, std::size_t count, void* userdata,
							  Handler&& handler) noexcept {
	if (size != 0 && count > std::numeric_limits<std::size_t>::max() / size) {
		return 0;
	}
	const std::size_t bytes = size * count;
	ResponseSink& sink = *static_cast<ResponseSink*>(userdata);
	try {
		return handler(sink, std::string_view(data, bytes)) ? bytes : 0;
	} catch (...) {
		return 0;
	}
}

std::size_t write_callback(char* data, std::size_t size, std::size_t count,
						   void* userdata) noexcept {
	return run_sink_callback(
		data, size, count, userdata, [](ResponseSink& sink, std::string_view chunk) {
			if (sink.limit > 0 && chunk.size() > sink.limit - sink.response.body.size()) {
				sink.overflowed = true;
				return false;
			}
			sink.response.body.append(chunk.data(), chunk.size());
			return true;
		});
}

std::size_t header_callback(char* data, std::size_t size, std::size_t count,
							void* userdata) noexcept {
	return run_sink_callback(
		data, size, count, userdata, [](ResponseSink& sink, std::string_view line) {
			if (line.starts_with("HTTP/")) {
				sink.response.headers.clear();
				sink.response.body.clear();
				return true;
			}
			const std::size_t colon = line.find(':');
			if (colon != std::string_view::npos) {
				const std::string_view raw = line.substr(colon + 1);
				const std::size_t start = raw.find_first_not_of(" \t\r\n");
				const std::size_t end = raw.find_last_not_of(" \t\r\n");
				const std::string_view value = start == std::string_view::npos
												   ? std::string_view{}
												   : raw.substr(start, end - start + 1);
				sink.response.headers.emplace_back(line.substr(0, colon), value);
			}
			return true;
		});
}

bool invalid_header(std::string_view value) {
	return value.find_first_of(std::string_view{"\r\n\0", 3}) != std::string_view::npos;
}

bool starts_with_ci(std::string_view value, std::string_view prefix_lower) noexcept {
	if (value.size() < prefix_lower.size()) {
		return false;
	}
	return std::equal(
		prefix_lower.begin(), prefix_lower.end(), value.begin(), [](char expected, char actual) {
			const char lower =
				(actual >= 'A' && actual <= 'Z') ? static_cast<char>(actual + ('a' - 'A')) : actual;
			return lower == expected;
		});
}

bool is_https_url(std::string_view url) noexcept {
	return starts_with_ci(url, "https://");
}

bool is_http_or_https_url(std::string_view url) noexcept {
	return starts_with_ci(url, "http://") || is_https_url(url);
}
} // namespace

struct HttpClient::Impl {
	// Kept alive until after this instance's easy handle has been closed.
	std::shared_ptr<const CurlRuntime> global{runtime()};
	ClientConfig config;
	CURL* curl{global->status() == CURLE_OK ? curl_easy_init() : nullptr};
	explicit Impl(ClientConfig value) : config(std::move(value)) {}
	~Impl() {
		if (curl != nullptr) {
			curl_easy_cleanup(curl);
		}
	}
	Impl(const Impl&) = delete;
	Impl& operator=(const Impl&) = delete;
};

HttpClient::HttpClient(ClientConfig config) : impl_(std::make_unique<Impl>(std::move(config))) {}
HttpClient::~HttpClient() = default;
HttpClient::HttpClient(HttpClient&&) noexcept = default;
HttpClient& HttpClient::operator=(HttpClient&&) noexcept = default;

Result<HttpResponse> HttpClient::get(std::string_view path) const {
	return get(path, {});
}

Result<HttpResponse> HttpClient::get(std::string_view path,
									 std::string_view accept_override) const {
	if (!impl_ || impl_->curl == nullptr) {
		return std::unexpected(Error::network("CURL not initialized"));
	}
	const ClientConfig& config = impl_->config;
	const std::string_view accept_value =
		accept_override.empty() ? std::string_view(config.accept) : accept_override;
	std::string_view base = config.base_url;
	if (base.ends_with('/') && path.starts_with('/')) {
		base.remove_suffix(1);
	}
	const std::string url = std::string(base) + std::string(path);
	if (!is_http_or_https_url(url) || invalid_header(url) || invalid_header(config.user_agent) ||
		invalid_header(accept_value) || config.timeout < std::chrono::seconds::zero()) {
		return std::unexpected(Error::invalid_request("Invalid URL, header, or timeout"));
	}
	using Headers = std::unique_ptr<curl_slist, decltype(&curl_slist_free_all)>;
	const std::string accept = "Accept: " + std::string(accept_value);
	const Headers headers(curl_slist_append(nullptr, accept.c_str()), &curl_slist_free_all);
	if (!headers) {
		return std::unexpected(Error::network("Could not allocate HTTP headers"));
	}
	ResponseSink sink{.response = {}, .limit = config.max_response_bytes, .overflowed = false};
	CURL* curl = impl_->curl;
	curl_easy_reset(curl);
	const long timeout = static_cast<long>(
		std::min(config.timeout.count(),
				 static_cast<std::chrono::seconds::rep>(std::numeric_limits<long>::max())));
	const long verify = config.verify_ssl ? 1L : 0L;
	const char* redir_protocols = is_https_url(url) ? "https" : "http,https";
	const bool configured =
		curl_easy_setopt(curl, CURLOPT_URL, url.c_str()) == CURLE_OK &&
		curl_easy_setopt(curl, CURLOPT_PROTOCOLS_STR, "http,https") == CURLE_OK &&
		curl_easy_setopt(curl, CURLOPT_REDIR_PROTOCOLS_STR, redir_protocols) == CURLE_OK &&
		curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, &write_callback) == CURLE_OK &&
		curl_easy_setopt(curl, CURLOPT_WRITEDATA, &sink) == CURLE_OK &&
		curl_easy_setopt(curl, CURLOPT_HEADERFUNCTION, &header_callback) == CURLE_OK &&
		curl_easy_setopt(curl, CURLOPT_HEADERDATA, &sink) == CURLE_OK &&
		curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers.get()) == CURLE_OK &&
		curl_easy_setopt(curl, CURLOPT_TIMEOUT, timeout) == CURLE_OK &&
		curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L) == CURLE_OK &&
		curl_easy_setopt(curl, CURLOPT_USERAGENT, config.user_agent.c_str()) == CURLE_OK &&
		curl_easy_setopt(curl, CURLOPT_ACCEPT_ENCODING, "") == CURLE_OK &&
		curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L) == CURLE_OK &&
		curl_easy_setopt(curl, CURLOPT_MAXREDIRS, 10L) == CURLE_OK &&
		curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, verify) == CURLE_OK &&
		curl_easy_setopt(curl, CURLOPT_SSL_VERIFYHOST, verify * 2L) == CURLE_OK;
	if (!configured) {
		return std::unexpected(Error::network("libcurl rejected a required option"));
	}
	const CURLcode result = curl_easy_perform(curl);
	if (sink.overflowed) {
		return std::unexpected(
			Error::invalid_request("Response exceeded ClientConfig::max_response_bytes"));
	}
	if (result != CURLE_OK) {
		return std::unexpected(Error::network(curl_easy_strerror(result)));
	}
	long status = 0;
	if (curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status) != CURLE_OK) {
		return std::unexpected(Error::network("libcurl did not return HTTP status"));
	}
	sink.response.status_code = static_cast<std::int16_t>(status);
	return std::move(sink.response);
}

const ClientConfig& HttpClient::config() const noexcept {
	if (impl_) {
		return impl_->config;
	}
	static const ClientConfig moved_from{.base_url = {}, .user_agent = {}, .accept = {}};
	return moved_from;
}
} // namespace nws

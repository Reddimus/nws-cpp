#include "nws/http_client.hpp"

#include <chrono>
#include <iostream>

int main(int argc, char** argv) {
	if (argc != 2) {
		return 1;
	}
	// The loopback server generates its own short-lived, self-signed certificate.
	nws::HttpClient client(
		{.base_url = argv[1], .timeout = std::chrono::seconds{5}, .verify_ssl = false});
	const nws::Result<nws::HttpResponse> secure = client.get("/secure");
	if (!secure) {
		std::cerr << "HTTPS redirect failed: " << secure.error().message << '\n';
		return 1;
	}
	if (secure->status_code != 200 || secure->body != "ok") {
		std::cerr << "Expected the HTTPS redirect to succeed\n";
		return 1;
	}
	const nws::Result<nws::HttpResponse> downgrade = client.get("/downgrade");
	if (downgrade || downgrade.error().code != nws::ErrorCode::NetworkError) {
		std::cerr << "Expected the HTTP downgrade to fail\n";
		return 1;
	}
}

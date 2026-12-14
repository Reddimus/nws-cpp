#include "nws/retry.hpp"

namespace nws {

RetryingClient::RetryingClient(HttpClient& client, RetryPolicy policy)
	: client_(client), policy_(policy) {}

Result<HttpResponse> RetryingClient::get(std::string_view path) {
	return with_retry([&]() { return client_.get(path); }, policy_);
}

const RetryPolicy& RetryingClient::policy() const noexcept {
	return policy_;
}

void RetryingClient::set_policy(RetryPolicy policy) noexcept {
	policy_ = policy;
}

} // namespace nws

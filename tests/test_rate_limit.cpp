#include "nws/rate_limit.hpp"

#include <chrono>
#include <gtest/gtest.h>
#include <thread>

namespace nws {
namespace {

using namespace std::chrono_literals;
using std::chrono::steady_clock;

TEST(RateLimiterTest, DepletionAndResetRespectInitialTokens) {
	RateLimiter limiter({.max_tokens = 10, .refill_interval = 1h, .initial_tokens = 3});
	EXPECT_EQ(limiter.config().max_tokens, 10);
	EXPECT_EQ(limiter.config().initial_tokens, 3);
	EXPECT_EQ(limiter.available_tokens(), 3);
	for (int remaining = 2; remaining >= 0; --remaining) {
		ASSERT_TRUE(limiter.try_acquire());
		EXPECT_EQ(limiter.available_tokens(), remaining);
	}
	EXPECT_FALSE(limiter.try_acquire());
	EXPECT_FALSE(limiter.acquire_for(0ms));
	limiter.reset();
	EXPECT_EQ(limiter.available_tokens(), 3);
}

TEST(RateLimiterTest, AcquireForWaitsForRefill) {
	const steady_clock::time_point start = steady_clock::now();
	RateLimiter limiter({.max_tokens = 1, .refill_interval = 10ms, .initial_tokens = 0});

	ASSERT_TRUE(limiter.acquire_for(5s));
	EXPECT_GE(steady_clock::now() - start, limiter.config().refill_interval);
}

TEST(RateLimiterTest, IdleRefillsStopAtCapacity) {
	RateLimiter limiter({.max_tokens = 2, .refill_interval = 1ms, .initial_tokens = 0});

	// Wait past capacity. Extra scheduler delay cannot change the expected count.
	const RateLimiter::Config& config = limiter.config();
	std::this_thread::sleep_for((config.max_tokens + 1) * config.refill_interval);
	EXPECT_EQ(limiter.available_tokens(), 2);
	EXPECT_TRUE(limiter.try_acquire());
	EXPECT_TRUE(limiter.try_acquire());
}

TEST(RateLimiterTest, AcquireForTimesOut) {
	RateLimiter limiter({.max_tokens = 1, .refill_interval = 1h, .initial_tokens = 0});
	EXPECT_FALSE(limiter.acquire_for(1ms));
}

TEST(ScopedRateLimitTest, AcquiresToken) {
	RateLimiter limiter({.max_tokens = 1, .refill_interval = 1h, .initial_tokens = 1});
	{
		ScopedRateLimit scoped(limiter);
		EXPECT_TRUE(scoped.acquired());
		EXPECT_TRUE(static_cast<bool>(scoped));
	}
	EXPECT_EQ(limiter.available_tokens(), 0);
}

} // namespace
} // namespace nws

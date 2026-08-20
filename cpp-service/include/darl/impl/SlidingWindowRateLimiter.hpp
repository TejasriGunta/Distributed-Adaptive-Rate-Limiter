#pragma once
// Sliding Window Log algorithm -- ported verbatim from
// SlidingWindowRateLimiter.java. Redis key: rl:sliding:{clientId} (sorted set)

#include "darl/RateLimiter.hpp"
#include "darl/RedisPool.hpp"

namespace darl::impl {

class SlidingWindowRateLimiter : public RateLimiter {
public:
    explicit SlidingWindowRateLimiter(RedisPool& redis) : redis_(redis) {}

    RateLimitResult checkAndConsume(const std::string& clientId, int limit,
                                     int windowSeconds, int burstSize) override;

    std::string algorithmName() const override { return "SLIDING_WINDOW"; }

private:
    RedisPool& redis_;
};

} // namespace darl::impl

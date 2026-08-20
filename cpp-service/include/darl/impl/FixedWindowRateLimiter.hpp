#pragma once
// Fixed Window Counter algorithm -- ported verbatim from
// FixedWindowRateLimiter.java. Redis key: rl:fixed:{clientId}:{window_bucket}

#include "darl/RateLimiter.hpp"
#include "darl/RedisPool.hpp"

namespace darl::impl {

class FixedWindowRateLimiter : public RateLimiter {
public:
    explicit FixedWindowRateLimiter(RedisPool& redis) : redis_(redis) {}

    RateLimitResult checkAndConsume(const std::string& clientId, int limit,
                                     int windowSeconds, int burstSize) override;

    std::string algorithmName() const override { return "FIXED_WINDOW"; }

private:
    RedisPool& redis_;
};

} // namespace darl::impl

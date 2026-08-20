#pragma once
// Token Bucket algorithm -- ported verbatim from TokenBucketRateLimiter.java.
// Redis key: rl:tokenbucket:{clientId} (Hash: tokens, last_refill)

#include "darl/RateLimiter.hpp"
#include "darl/RedisPool.hpp"

namespace darl::impl {

class TokenBucketRateLimiter : public RateLimiter {
public:
    explicit TokenBucketRateLimiter(RedisPool& redis) : redis_(redis) {}

    RateLimitResult checkAndConsume(const std::string& clientId, int limit,
                                     int windowSeconds, int burstSize) override;

    std::string algorithmName() const override { return "TOKEN_BUCKET"; }

private:
    RedisPool& redis_;
};

} // namespace darl::impl

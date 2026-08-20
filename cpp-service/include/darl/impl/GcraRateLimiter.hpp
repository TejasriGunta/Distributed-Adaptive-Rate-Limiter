#pragma once
// Generic Cell Rate Algorithm (GCRA) -- also known as the Virtual
// Scheduling Algorithm. Ported verbatim (same Lua script, same key
// layout) from the original GcraRateLimiter.java.
//
// - Tracks a single value: the "theoretical arrival time" (TAT) of the
//   next allowed request.
// - If arrival time >= TAT - burst_tolerance -> allowed, TAT updated.
// - If arrival time <  TAT - burst_tolerance -> rejected.
//
// Redis key: rl:gcra:{clientId} (single string value = TAT in microseconds)

#include "darl/RateLimiter.hpp"
#include "darl/RedisPool.hpp"

namespace darl::impl {

class GcraRateLimiter : public RateLimiter {
public:
    explicit GcraRateLimiter(RedisPool& redis) : redis_(redis) {}

    RateLimitResult checkAndConsume(const std::string& clientId, int limit,
                                     int windowSeconds, int burstSize) override;

    std::string algorithmName() const override { return "GCRA"; }

private:
    RedisPool& redis_;
};

} // namespace darl::impl

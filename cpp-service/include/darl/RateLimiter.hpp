#pragma once
// Common contract for all rate limiting algorithms -- identical semantics
// to the original RateLimiter.java interface:
// - Atomic: check-and-consume in a single Redis operation (Lua script)
// - Stateless: no instance state -- all state lives in Redis
// - Thread-safe: safe to call from concurrent request threads

#include "darl/Models.hpp"
#include <string>

namespace darl {

class RateLimiter {
public:
    virtual ~RateLimiter() = default;

    // clientId      identifies the caller (API key, user ID, IP, service name)
    // limit         maximum allowed requests in the configured window
    // windowSeconds window length in seconds (used by sliding/fixed window)
    // burstSize     max burst capacity (used by token bucket and GCRA)
    virtual RateLimitResult checkAndConsume(const std::string& clientId, int limit,
                                             int windowSeconds, int burstSize) = 0;

    virtual std::string algorithmName() const = 0;
};

} // namespace darl

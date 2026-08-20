#include "darl/impl/FixedWindowRateLimiter.hpp"
#include "darl/Logger.hpp"

#include <chrono>

namespace darl::impl {

namespace {
constexpr const char* kTag = "FixedWindow";

// KEYS[1] = counter key (includes window bucket in name)
// ARGV[1] = limit
// ARGV[2] = TTL (window length in seconds)
// Returns: { allowed (1/0), current_count }
constexpr const char* kScript = R"LUA(
local key   = KEYS[1]
local limit = tonumber(ARGV[1])
local ttl   = tonumber(ARGV[2])

local count = redis.call('INCR', key)

if count == 1 then
    redis.call('EXPIRE', key, ttl)
end

if count <= limit then
    return {1, count}
else
    return {0, count}
end
)LUA";
} // namespace

RateLimitResult FixedWindowRateLimiter::checkAndConsume(const std::string& clientId, int limit,
                                                          int windowSeconds, int burstSize) {
    (void)burstSize;
    int64_t nowSecs = std::chrono::duration_cast<std::chrono::seconds>(
                           std::chrono::system_clock::now().time_since_epoch()).count();
    int64_t windowBucket = nowSecs / windowSeconds;
    int64_t windowStart = windowBucket * windowSeconds;
    int64_t resetAt = windowStart + windowSeconds;

    std::string key = "rl:fixed:" + clientId + ":" + std::to_string(windowBucket);

    auto result = redis_.evalInts(kScript, {key},
                                   {std::to_string(limit), std::to_string(windowSeconds)});

    bool allowed = result[0] == 1;
    int64_t count = result[1];

    DARL_LOG_DEBUG(kTag, "clientId=" + clientId + " allowed=" + (allowed ? "true" : "false") +
                              " count=" + std::to_string(count) + "/" + std::to_string(limit) +
                              " bucket=" + std::to_string(windowBucket));

    if (allowed) {
        return RateLimitResult::makeAllowed(limit, static_cast<int>(limit - count), resetAt,
                                             count, algorithmName(), key);
    }
    return RateLimitResult::makeRejected(limit, resetAt, count, algorithmName(), key);
}

} // namespace darl::impl

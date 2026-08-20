#include "darl/impl/SlidingWindowRateLimiter.hpp"
#include "darl/Logger.hpp"

#include <chrono>

namespace darl::impl {

namespace {
constexpr const char* kTag = "SlidingWindow";

// KEYS[1] = the sorted set key
// ARGV[1] = current timestamp (ms)
// ARGV[2] = window start timestamp (ms) = now - windowMs
// ARGV[3] = limit (max requests)
// ARGV[4] = TTL in seconds (window length + buffer)
// Returns: { current_count_after_add, count_in_window }
constexpr const char* kScript = R"LUA(
local key         = KEYS[1]
local now         = tonumber(ARGV[1])
local windowStart = tonumber(ARGV[2])
local limit       = tonumber(ARGV[3])
local ttl         = tonumber(ARGV[4])

redis.call('ZREMRANGEBYSCORE', key, '-inf', windowStart)

local count = redis.call('ZCARD', key)

if count < limit then
    redis.call('ZADD', key, now, now .. '-' .. math.random(1000000))
    redis.call('EXPIRE', key, ttl)
    return {1, count + 1}
else
    return {0, count}
end
)LUA";
} // namespace

RateLimitResult SlidingWindowRateLimiter::checkAndConsume(const std::string& clientId, int limit,
                                                            int windowSeconds, int burstSize) {
    (void)burstSize;
    std::string key = "rl:sliding:" + clientId;

    auto now = std::chrono::system_clock::now();
    int64_t nowMs = std::chrono::duration_cast<std::chrono::milliseconds>(
                        now.time_since_epoch()).count();
    int64_t windowStartMs = nowMs - static_cast<int64_t>(windowSeconds) * 1000LL;
    int64_t resetAt = nowMs / 1000 + windowSeconds;

    auto result = redis_.evalInts(kScript, {key},
                                   {std::to_string(nowMs), std::to_string(windowStartMs),
                                    std::to_string(limit), std::to_string(windowSeconds + 1)});

    bool allowed = result[0] == 1;
    int64_t count = result[1];

    DARL_LOG_DEBUG(kTag, "clientId=" + clientId + " allowed=" + (allowed ? "true" : "false") +
                              " count=" + std::to_string(count) + "/" + std::to_string(limit));

    if (allowed) {
        return RateLimitResult::makeAllowed(limit, static_cast<int>(limit - count), resetAt,
                                             count, algorithmName(), key);
    }
    return RateLimitResult::makeRejected(limit, resetAt, count, algorithmName(), key);
}

} // namespace darl::impl

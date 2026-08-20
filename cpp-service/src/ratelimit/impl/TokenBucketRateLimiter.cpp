#include "darl/impl/TokenBucketRateLimiter.hpp"
#include "darl/Logger.hpp"

#include <chrono>

namespace darl::impl {

namespace {
constexpr const char* kTag = "TokenBucket";

// KEYS[1] = hash key
// ARGV[1] = current timestamp (seconds)
// ARGV[2] = refill rate (tokens per second) = limit / windowSeconds
// ARGV[3] = burst size (max tokens)
// ARGV[4] = TTL seconds
// Returns: { allowed (1/0), current_tokens_after }
constexpr const char* kScript = R"LUA(
local key         = KEYS[1]
local now         = tonumber(ARGV[1])
local refillRate  = tonumber(ARGV[2])
local burstSize   = tonumber(ARGV[3])
local ttl         = tonumber(ARGV[4])

local data = redis.call('HMGET', key, 'tokens', 'last_refill')
local tokens     = tonumber(data[1]) or burstSize
local lastRefill = tonumber(data[2]) or now

local elapsed = math.max(0, now - lastRefill)
local newTokens = math.min(burstSize, tokens + elapsed * refillRate)

if newTokens >= 1 then
    newTokens = newTokens - 1
    redis.call('HMSET', key, 'tokens', newTokens, 'last_refill', now)
    redis.call('EXPIRE', key, ttl)
    return {1, math.floor(newTokens)}
else
    redis.call('HMSET', key, 'tokens', newTokens, 'last_refill', now)
    redis.call('EXPIRE', key, ttl)
    return {0, math.floor(newTokens)}
end
)LUA";
} // namespace

RateLimitResult TokenBucketRateLimiter::checkAndConsume(const std::string& clientId, int limit,
                                                          int windowSeconds, int burstSize) {
    std::string key = "rl:tokenbucket:" + clientId;
    int64_t nowSecs = std::chrono::duration_cast<std::chrono::seconds>(
                           std::chrono::system_clock::now().time_since_epoch()).count();
    double refillRate = static_cast<double>(limit) / windowSeconds;
    int64_t resetAt = nowSecs + windowSeconds;
    int ttl = windowSeconds * 2;

    auto result = redis_.evalInts(kScript, {key},
                                   {std::to_string(nowSecs), std::to_string(refillRate),
                                    std::to_string(burstSize), std::to_string(ttl)});

    bool allowed = result[0] == 1;
    int64_t tokens = result[1];

    DARL_LOG_DEBUG(kTag, "clientId=" + clientId + " allowed=" + (allowed ? "true" : "false") +
                              " tokens_remaining=" + std::to_string(tokens));

    if (allowed) {
        return RateLimitResult::makeAllowed(burstSize, static_cast<int>(tokens), resetAt,
                                             burstSize - tokens, algorithmName(), key);
    }
    return RateLimitResult::makeRejected(burstSize, resetAt, tokens, algorithmName(), key);
}

} // namespace darl::impl

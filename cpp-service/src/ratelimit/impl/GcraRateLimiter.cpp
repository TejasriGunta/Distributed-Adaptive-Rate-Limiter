#include "darl/impl/GcraRateLimiter.hpp"
#include "darl/Logger.hpp"

#include <chrono>

namespace darl::impl {

namespace {
constexpr const char* kTag = "GCRA";

// KEYS[1] = TAT key
// ARGV[1] = now in microseconds
// ARGV[2] = emission interval (microseconds per request) = windowUs / limit
// ARGV[3] = burst tolerance in microseconds = (burstSize - 1) * emissionInterval
// ARGV[4] = TTL seconds
// Returns: { allowed (1/0), tat_microseconds, next_allowed_in_ms }
constexpr const char* kScript = R"LUA(
local key              = KEYS[1]
local now              = tonumber(ARGV[1])
local emissionInterval = tonumber(ARGV[2])
local burstTolerance   = tonumber(ARGV[3])
local ttl              = tonumber(ARGV[4])

local tat = tonumber(redis.call('GET', key)) or now

local newTat  = math.max(tat, now) + emissionInterval
local allowed = (now >= tat - burstTolerance)

if allowed then
    redis.call('SET', key, newTat, 'EX', ttl)
    local nextAllowedIn = math.max(0, math.floor((tat - burstTolerance - now) / 1000))
    return {1, newTat, nextAllowedIn}
else
    local nextAllowedIn = math.ceil((tat - burstTolerance - now) / 1000)
    return {0, tat, nextAllowedIn}
end
)LUA";
} // namespace

RateLimitResult GcraRateLimiter::checkAndConsume(const std::string& clientId, int limit,
                                                  int windowSeconds, int burstSize) {
    std::string key = "rl:gcra:" + clientId;

    auto now = std::chrono::system_clock::now();
    int64_t nowMs = std::chrono::duration_cast<std::chrono::milliseconds>(
                        now.time_since_epoch()).count();
    int64_t nowUs = nowMs * 1000LL;
    int64_t windowUs = static_cast<int64_t>(windowSeconds) * 1'000'000LL;
    int64_t emissionInterval = windowUs / limit;
    int64_t burstTolerance = static_cast<int64_t>(burstSize - 1) * emissionInterval;
    int ttl = windowSeconds * 2;
    int64_t resetAt = nowMs / 1000 + windowSeconds;

    auto result = redis_.evalInts(kScript, {key},
                                   {std::to_string(nowUs), std::to_string(emissionInterval),
                                    std::to_string(burstTolerance), std::to_string(ttl)});

    bool allowed = result[0] == 1;
    int64_t tat = result[1];
    int64_t nextAllowedInMs = result[2];

    DARL_LOG_DEBUG(kTag, "clientId=" + clientId + " allowed=" + (allowed ? "true" : "false"));

    if (allowed) {
        return RateLimitResult::makeAllowed(limit, limit - 1, resetAt, 1, algorithmName(), key);
    }
    return RateLimitResult::makeRejected(limit, resetAt + nextAllowedInMs / 1000, tat,
                                          algorithmName(), key);
}

} // namespace darl::impl

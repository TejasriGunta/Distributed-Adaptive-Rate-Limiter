#pragma once
// Plain data structs used by the rate limiter and its audit repository.

#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>

namespace darl {

enum class Algorithm { TOKEN_BUCKET, SLIDING_WINDOW, FIXED_WINDOW, GCRA };

inline std::string toString(Algorithm a) {
    switch (a) {
        case Algorithm::TOKEN_BUCKET:   return "TOKEN_BUCKET";
        case Algorithm::SLIDING_WINDOW: return "SLIDING_WINDOW";
        case Algorithm::FIXED_WINDOW:   return "FIXED_WINDOW";
        case Algorithm::GCRA:           return "GCRA";
    }
    throw std::invalid_argument("unreachable");
}

inline Algorithm algorithmFromString(const std::string& s) {
    if (s == "TOKEN_BUCKET")   return Algorithm::TOKEN_BUCKET;
    if (s == "SLIDING_WINDOW") return Algorithm::SLIDING_WINDOW;
    if (s == "FIXED_WINDOW")   return Algorithm::FIXED_WINDOW;
    if (s == "GCRA")           return Algorithm::GCRA;
    throw std::invalid_argument("Unknown algorithm: " + s);
}

// client_configs row
struct ClientConfig {
    std::string clientId;
    Algorithm algorithm = Algorithm::GCRA;
    int ratePerSecond = 100;
    int burstSize = 200;
    int windowSeconds = 60;
    bool active = true;
};

// Result of a single rate limit check -- everything needed for the
// response headers, gRPC response, and audit record.
struct RateLimitResult {
    bool allowed = false;
    int limit = 0;
    int remaining = 0;
    int64_t resetAtEpochSecond = 0;
    int64_t currentCount = 0;
    std::string algorithm;
    std::string redisKey;

    static RateLimitResult makeAllowed(int limit, int remaining, int64_t resetAt,
                                        int64_t count, std::string algorithm, std::string key) {
        RateLimitResult r;
        r.allowed = true;
        r.limit = limit;
        r.remaining = remaining;
        r.resetAtEpochSecond = resetAt;
        r.currentCount = count;
        r.algorithm = std::move(algorithm);
        r.redisKey = std::move(key);
        return r;
    }

    static RateLimitResult makeRejected(int limit, int64_t resetAt, int64_t count,
                                         std::string algorithm, std::string key) {
        RateLimitResult r;
        r.allowed = false;
        r.limit = limit;
        r.remaining = 0;
        r.resetAtEpochSecond = resetAt;
        r.currentCount = count;
        r.algorithm = std::move(algorithm);
        r.redisKey = std::move(key);
        return r;
    }
};

// rate_limit_audit_log row
struct AuditLog {
    int64_t id = 0;
    std::string clientId;
    std::string decision; // "ALLOWED" | "REJECTED"
    std::string algorithm;
    int limitApplied = 0;
    int64_t currentCount = 0;
    std::string redisShard;
    std::string traceId;
};

} // namespace darl

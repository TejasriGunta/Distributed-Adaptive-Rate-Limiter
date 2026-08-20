#pragma once
// Calls the Python FastAPI /predict endpoint and caches results in Redis.
// Direct port of AdaptiveRateLimitService.java.
//
// Hot-path contract: getCachedLimit() reads only from Redis -- it never
// blocks on network I/O. Predictions are refreshed asynchronously via
// refreshAsync(), submitted to a dedicated thread pool so the calling
// (rate-limit hot-path) thread never waits.
//
// Circuit breaker: after circuitBreakerThreshold consecutive HTTP failures
// the breaker opens for 30s. Requests during open state skip the ML call
// and fall back to the static config limit.

#include "darl/AppConfig.hpp"
#include "darl/MetricsService.hpp"
#include "darl/RedisPool.hpp"
#include "darl/ThreadPool.hpp"
#include "darl/storage/AuditLogRepository.hpp"

#include <atomic>
#include <optional>
#include <string>

namespace darl {

class AdaptiveRateLimitService {
public:
    AdaptiveRateLimitService(RedisPool& redis, storage::AuditLogRepository& auditRepo,
                              MetricsService& metrics, ThreadPool& executor,
                              const AdaptiveConfig& config);

    // Non-blocking Redis read.
    std::optional<int> getCachedLimit(const std::string& clientId);

    // Submits a background prediction refresh to the executor pool.
    void refreshAsync(const std::string& clientId);

private:
    void doRefresh(const std::string& clientId);
    bool isCircuitOpen();
    std::string buildFeaturesJson(const std::string& clientId, double& outRps1m);
    int callInferenceService(const std::string& clientId, const std::string& featuresJson);
    void writeToCache(const std::string& clientId, int limit);

    RedisPool& redis_;
    storage::AuditLogRepository& auditRepo_;
    MetricsService& metrics_;
    ThreadPool& executor_;
    AdaptiveConfig config_;

    std::atomic<int> consecutiveFailures_{0};
    std::atomic<int64_t> circuitOpenedAtMs_{0};

    static constexpr int64_t kRecoveryMs = 30'000;
    static constexpr const char* kRedisKeyPrefix = "adaptive:limit:";
};

} // namespace darl

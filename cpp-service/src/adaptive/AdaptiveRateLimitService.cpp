#include "darl/AdaptiveRateLimitService.hpp"
#include "darl/HttpClient.hpp"
#include "darl/Logger.hpp"

#include <nlohmann/json.hpp>

#include <chrono>
#include <ctime>

namespace darl {

namespace {
constexpr const char* kTag = "Adaptive";

int64_t nowMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::system_clock::now().time_since_epoch())
        .count();
}
} // namespace

AdaptiveRateLimitService::AdaptiveRateLimitService(RedisPool& redis,
                                                     storage::AuditLogRepository& auditRepo,
                                                     MetricsService& metrics, ThreadPool& executor,
                                                     const AdaptiveConfig& config)
    : redis_(redis), auditRepo_(auditRepo), metrics_(metrics), executor_(executor), config_(config) {}

std::optional<int> AdaptiveRateLimitService::getCachedLimit(const std::string& clientId) {
    auto value = redis_.get(std::string(kRedisKeyPrefix) + clientId);
    if (!value) return std::nullopt;
    try {
        return std::stoi(*value);
    } catch (const std::exception&) {
        DARL_LOG_WARN(kTag, "corrupt adaptive cache entry for " + clientId + ": '" + *value + "'");
        return std::nullopt;
    }
}

void AdaptiveRateLimitService::refreshAsync(const std::string& clientId) {
    executor_.submit([this, clientId] { doRefresh(clientId); });
}

bool AdaptiveRateLimitService::isCircuitOpen() {
    int64_t openedAt = circuitOpenedAtMs_.load();
    if (openedAt == 0) return false;
    if (nowMs() - openedAt > kRecoveryMs) {
        // Allow one probe request (half-open).
        circuitOpenedAtMs_.store(0);
        consecutiveFailures_.store(0);
        metrics_.setCircuitBreakerOpen(false);
        DARL_LOG_INFO(kTag, "circuit HALF-OPEN -- probing inference service");
        return false;
    }
    return true;
}

std::string AdaptiveRateLimitService::buildFeaturesJson(const std::string& clientId,
                                                          double& outRps1m) {
    long count1m = auditRepo_.countByClientIdSince(clientId, 60);
    long count5m = auditRepo_.countByClientIdSince(clientId, 300);

    double rps1m = count1m / 60.0;
    double rps5m = count5m / 300.0;
    outRps1m = rps1m;

    std::time_t t = std::time(nullptr);
    std::tm local{};
#if defined(_WIN32)
    localtime_s(&local, &t);
#else
    localtime_r(&t, &local);
#endif
    int hour = local.tm_hour;
    int isoDow = local.tm_wday == 0 ? 7 : local.tm_wday; // Java DayOfWeek: Mon=1..Sun=7

    nlohmann::json features = {
        {"rolling_mean_rps_1m", rps1m}, {"rolling_mean_rps_5m", rps5m},
        {"rps_p99_1m", rps1m * 1.5},    {"latency_p99_ms", 5.0},
        {"hour_of_day", hour},          {"day_of_week", isoDow},
    };
    nlohmann::json body = {{"client_id", clientId}, {"features", features}};
    return body.dump();
}

int AdaptiveRateLimitService::callInferenceService(const std::string& clientId,
                                                     const std::string& bodyJson) {
    HttpResponse resp = HttpClient::postJson(config_.inferenceUrl + "/predict", bodyJson);
    if (resp.status != 200) {
        throw HttpError("inference service returned status " + std::to_string(resp.status));
    }
    nlohmann::json parsed = nlohmann::json::parse(resp.body);
    if (!parsed.contains("predicted_limit")) {
        throw HttpError("no predicted_limit in response");
    }
    return parsed["predicted_limit"].get<int>();
}

void AdaptiveRateLimitService::writeToCache(const std::string& clientId, int limit) {
    redis_.setex(std::string(kRedisKeyPrefix) + clientId, config_.cacheTtlSeconds,
                 std::to_string(limit));
    metrics_.setAdaptiveLimit(clientId, limit);
}

void AdaptiveRateLimitService::doRefresh(const std::string& clientId) {
    if (isCircuitOpen()) {
        DARL_LOG_DEBUG(kTag, "circuit open -- skipping ML call for " + clientId);
        return;
    }
    try {
        double rps1m = 0.0;
        std::string featuresJson = buildFeaturesJson(clientId, rps1m);
        int predicted = callInferenceService(clientId, featuresJson);
        writeToCache(clientId, predicted);
        consecutiveFailures_.store(0);
        DARL_LOG_DEBUG(kTag, "clientId=" + clientId + " predicted=" + std::to_string(predicted) + " rps");
    } catch (const HttpError& e) {
        int failures = consecutiveFailures_.fetch_add(1) + 1;
        DARL_LOG_WARN(kTag, "inference call failed for " + clientId +
                                 " (failures=" + std::to_string(failures) + "): " + e.what());
        if (failures >= config_.circuitBreakerThreshold) {
            circuitOpenedAtMs_.store(nowMs());
            metrics_.setCircuitBreakerOpen(true);
            DARL_LOG_WARN(kTag, "circuit OPENED after " + std::to_string(failures) + " consecutive failures");
        }
    } catch (const std::exception& e) {
        DARL_LOG_WARN(kTag, "unexpected error refreshing limit for " + clientId + ": " + e.what());
    }
}

} // namespace darl

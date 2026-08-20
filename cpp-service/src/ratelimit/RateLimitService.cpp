#include "darl/RateLimitService.hpp"
#include "darl/Logger.hpp"

#include <chrono>

namespace darl {

namespace {
constexpr const char* kTag = "RateLimitService";
}

RateLimitService::RateLimitService(ClientConfigCache& configCache, RateLimiterFactory& factory,
                                    const RateLimiterDefaults& defaults, AuditService& auditService,
                                    AdaptiveRateLimitService& adaptiveService,
                                    ShadowModeService& shadowService, MetricsService& metricsService,
                                    bool adaptiveEnabled, bool shadowModeEnabled)
    : configCache_(configCache), factory_(factory), defaults_(defaults), auditService_(auditService),
      adaptiveService_(adaptiveService), shadowService_(shadowService), metricsService_(metricsService),
      adaptiveEnabled_(adaptiveEnabled), shadowModeEnabled_(shadowModeEnabled) {}

RateLimitResult RateLimitService::checkLimit(const std::string& clientId) {
    auto configOpt = configCache_.get(clientId);
    ClientConfig config = configOpt ? *configOpt : defaultConfig(clientId);

    auto start = std::chrono::steady_clock::now();
    RateLimitResult result = doCheckLimit(clientId, config);
    double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    metricsService_.recordLatency(config.algorithm == Algorithm::GCRA ? "GCRA" : toString(config.algorithm),
                                   seconds);
    return result;
}

RateLimitResult RateLimitService::doCheckLimit(const std::string& clientId, const ClientConfig& config) {
    int staticLimit = config.ratePerSecond;
    int effectiveLimit = resolveLimit(clientId, config);
    RateLimiter& limiter = factory_.forAlgorithm(config.algorithm);

    RateLimitResult result =
        limiter.checkAndConsume(clientId, effectiveLimit, config.windowSeconds, effectiveLimit);

    metricsService_.recordDecision(clientId, result);
    auditService_.record(clientId, result);

    if (shadowModeEnabled_) {
        auto adaptiveLimit = adaptiveService_.getCachedLimit(clientId);
        shadowService_.runShadow(clientId, result, effectiveLimit,
                                  adaptiveLimit.value_or(staticLimit), config);
    }

    DARL_LOG_DEBUG(kTag, "rate_limit_check clientId=" + clientId + " algorithm=" + result.algorithm +
                              " limit=" + std::to_string(effectiveLimit) +
                              " allowed=" + (result.allowed ? "true" : "false") +
                              " remaining=" + std::to_string(result.remaining));

    return result;
}

int RateLimitService::resolveLimit(const std::string& clientId, const ClientConfig& config) {
    if (!adaptiveEnabled_) {
        return config.ratePerSecond;
    }
    auto cached = adaptiveService_.getCachedLimit(clientId);
    if (cached) {
        metricsService_.recordAdaptiveCacheHit();
        DARL_LOG_DEBUG(kTag, "using adaptive limit " + std::to_string(*cached) + " for " + clientId);
        return *cached;
    }
    metricsService_.recordAdaptiveCacheMiss();
    adaptiveService_.refreshAsync(clientId);
    return config.ratePerSecond;
}

ClientConfig RateLimitService::defaultConfig(const std::string& clientId) const {
    ClientConfig config;
    config.clientId = clientId;
    config.algorithm = algorithmFromString(defaults_.defaultAlgorithm);
    config.ratePerSecond = defaults_.defaultRatePerSecond;
    config.burstSize = defaults_.defaultBurstSize;
    config.windowSeconds = defaults_.defaultWindowSeconds;
    return config;
}

} // namespace darl

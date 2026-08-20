#include "darl/RateLimitService.hpp"
#include "darl/Logger.hpp"

#include <chrono>

namespace darl {

namespace {
constexpr const char* kTag = "RateLimitService";
}

RateLimitService::RateLimitService(ClientConfigCache& configCache, RateLimiterFactory& factory,
                                    const RateLimiterDefaults& defaults, AuditService& auditService,
                                                                        MetricsService& metricsService)
    : configCache_(configCache), factory_(factory), defaults_(defaults), auditService_(auditService),
            metricsService_(metricsService) {}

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
    RateLimiter& limiter = factory_.forAlgorithm(config.algorithm);

    RateLimitResult result =
        limiter.checkAndConsume(clientId, config.ratePerSecond, config.windowSeconds, config.burstSize);

    metricsService_.recordDecision(clientId, result);
    auditService_.record(clientId, result);

    DARL_LOG_DEBUG(kTag, "rate_limit_check clientId=" + clientId + " algorithm=" + result.algorithm +
                              " limit=" + std::to_string(config.ratePerSecond) +
                              " allowed=" + (result.allowed ? "true" : "false") +
                              " remaining=" + std::to_string(result.remaining));

    return result;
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

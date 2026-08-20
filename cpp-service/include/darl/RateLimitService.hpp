#pragma once
// Orchestrates a rate limit check -- direct port of RateLimitService.java:
// 1. Load client config from in-memory cache (falls back to default)
// 2. Override limit with ML-predicted value from Redis if available
// 3. Select algorithm via RateLimiterFactory and execute Lua script on Redis
// 4. Async-write audit record to PostgreSQL (never blocks the request)
// 5. On adaptive cache miss, trigger background prediction refresh
// 6. When shadow mode is on, replay the check with the adaptive limit in
//    an isolated key namespace and record any divergence

#include "darl/AdaptiveRateLimitService.hpp"
#include "darl/AppConfig.hpp"
#include "darl/AuditService.hpp"
#include "darl/ClientConfigCache.hpp"
#include "darl/MetricsService.hpp"
#include "darl/Models.hpp"
#include "darl/RateLimiterFactory.hpp"
#include "darl/ShadowModeService.hpp"

namespace darl {

class RateLimitService {
public:
    RateLimitService(ClientConfigCache& configCache, RateLimiterFactory& factory,
                      const RateLimiterDefaults& defaults, AuditService& auditService,
                      AdaptiveRateLimitService& adaptiveService, ShadowModeService& shadowService,
                      MetricsService& metricsService, bool adaptiveEnabled, bool shadowModeEnabled);

    RateLimitResult checkLimit(const std::string& clientId);

private:
    RateLimitResult doCheckLimit(const std::string& clientId, const ClientConfig& config);
    int resolveLimit(const std::string& clientId, const ClientConfig& config);
    ClientConfig defaultConfig(const std::string& clientId) const;

    ClientConfigCache& configCache_;
    RateLimiterFactory& factory_;
    RateLimiterDefaults defaults_;
    AuditService& auditService_;
    AdaptiveRateLimitService& adaptiveService_;
    ShadowModeService& shadowService_;
    MetricsService& metricsService_;
    bool adaptiveEnabled_;
    bool shadowModeEnabled_;
};

} // namespace darl

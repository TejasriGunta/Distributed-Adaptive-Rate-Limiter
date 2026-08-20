#pragma once
// Orchestrates a deterministic rate limit check:
// 1. Load client config from the in-memory cache (falls back to defaults)
// 2. Select the configured algorithm
// 3. Execute its atomic Lua script in Redis
// 4. Record metrics and asynchronously write an audit record

#include "darl/AppConfig.hpp"
#include "darl/AuditService.hpp"
#include "darl/ClientConfigCache.hpp"
#include "darl/MetricsService.hpp"
#include "darl/Models.hpp"
#include "darl/RateLimiterFactory.hpp"

namespace darl {

class RateLimitService {
public:
    RateLimitService(ClientConfigCache& configCache, RateLimiterFactory& factory,
                      const RateLimiterDefaults& defaults, AuditService& auditService,
                      MetricsService& metricsService);

    RateLimitResult checkLimit(const std::string& clientId);

private:
    RateLimitResult doCheckLimit(const std::string& clientId, const ClientConfig& config);
    ClientConfig defaultConfig(const std::string& clientId) const;

    ClientConfigCache& configCache_;
    RateLimiterFactory& factory_;
    RateLimiterDefaults defaults_;
    AuditService& auditService_;
    MetricsService& metricsService_;
};

} // namespace darl

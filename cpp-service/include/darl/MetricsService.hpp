#pragma once
// Domain-specific facade over MetricsRegistry -- equivalent to
// RateLimitMetricsService.java. Metric names match the original exactly
// so the existing Grafana dashboard JSON keeps working unmodified.

#include "darl/MetricsRegistry.hpp"
#include "darl/Models.hpp"

#include <string>

namespace darl {

class MetricsService {
public:
    explicit MetricsService(MetricsRegistry& registry) : registry_(registry) {}

    void recordDecision(const std::string& clientId, const RateLimitResult& result);
    void recordLatency(const std::string& algorithm, double seconds);
    void setAdaptiveLimit(const std::string& clientId, int limit);
    void recordAnomalyEvent(const std::string& clientId);
    void recordAdaptiveCacheHit();
    void recordAdaptiveCacheMiss();
    void setCircuitBreakerOpen(bool open);
    void recordShadowDivergence();

private:
    MetricsRegistry& registry_;
};

} // namespace darl

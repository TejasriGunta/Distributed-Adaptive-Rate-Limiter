#pragma once
// Domain-specific facade over MetricsRegistry for decision and latency metrics.

#include "darl/MetricsRegistry.hpp"
#include "darl/Models.hpp"

#include <string>

namespace darl {

class MetricsService {
public:
    explicit MetricsService(MetricsRegistry& registry) : registry_(registry) {}

    void recordDecision(const std::string& clientId, const RateLimitResult& result);
    void recordLatency(const std::string& algorithm, double seconds);

private:
    MetricsRegistry& registry_;
};

} // namespace darl

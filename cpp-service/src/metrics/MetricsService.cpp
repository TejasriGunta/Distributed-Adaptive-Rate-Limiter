#include "darl/MetricsService.hpp"

namespace darl {

void MetricsService::recordDecision(const std::string& clientId, const RateLimitResult& result) {
    registry_.incrementCounter("rate_limit_decisions_total",
                                {{"clientId", clientId},
                                 {"algorithm", result.algorithm},
                                 {"decision", result.allowed ? "allowed" : "rejected"}});
}

void MetricsService::recordLatency(const std::string& algorithm, double seconds) {
    registry_.observeHistogram("rate_limit_latency_seconds", {{"algorithm", algorithm}}, seconds);
}

} // namespace darl

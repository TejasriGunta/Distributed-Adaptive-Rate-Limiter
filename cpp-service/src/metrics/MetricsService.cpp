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

void MetricsService::setAdaptiveLimit(const std::string& clientId, int limit) {
    registry_.setGauge("adaptive_limit_value", {{"clientId", clientId}}, static_cast<double>(limit));
}

void MetricsService::recordAnomalyEvent(const std::string& clientId) {
    registry_.incrementCounter("anomaly_detected_total", {{"clientId", clientId}});
}

void MetricsService::recordAdaptiveCacheHit() {
    registry_.incrementCounter("darl_adaptive_cache_hits_total", {});
}

void MetricsService::recordAdaptiveCacheMiss() {
    registry_.incrementCounter("darl_adaptive_cache_misses_total", {});
}

void MetricsService::setCircuitBreakerOpen(bool open) {
    registry_.setGauge("darl_circuit_breaker_open", {}, open ? 1.0 : 0.0);
}

void MetricsService::recordShadowDivergence() {
    registry_.incrementCounter("darl_shadow_divergences_total", {});
}

} // namespace darl

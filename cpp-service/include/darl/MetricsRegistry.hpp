#pragma once
// Hand-rolled Prometheus text-exposition registry -- a dependency-free
// replacement for Micrometer + micrometer-registry-prometheus. Produces
// the same metric families the original Grafana dashboard (darl-dashboard
// .json) already queries:
//   rate_limit_decisions_total{clientId,algorithm,decision}
//   rate_limit_latency_seconds{algorithm}            (histogram: _bucket/_sum/_count)
//   adaptive_limit_value{clientId}                   (gauge)
//   anomaly_detected_total{clientId}
//   darl_circuit_breaker_open                        (gauge 0/1)
//   darl_adaptive_cache_hits_total / _misses_total
//   darl_shadow_divergences_total

#include <map>
#include <mutex>
#include <string>
#include <vector>

namespace darl {

using Labels = std::vector<std::pair<std::string, std::string>>;

class MetricsRegistry {
public:
    void incrementCounter(const std::string& name, const Labels& labels, double delta = 1.0);
    void setGauge(const std::string& name, const Labels& labels, double value);

    // Records one latency observation (seconds) into a histogram family.
    void observeHistogram(const std::string& name, const Labels& labels, double valueSeconds);

    // Renders the full registry in Prometheus text exposition format
    // (served at GET /actuator/prometheus).
    std::string render() const;

private:
    struct Histogram {
        std::vector<double> bucketCounts; // parallel to kBucketBounds, cumulative
        double sum = 0.0;
        uint64_t count = 0;
    };

    static std::string labelKey(const Labels& labels);
    static std::string renderLabels(const Labels& labels);

    mutable std::mutex mutex_;
    // metric name -> (label-string -> value)
    std::map<std::string, std::map<std::string, double>> counters_;
    std::map<std::string, std::map<std::string, double>> gauges_;
    std::map<std::string, std::map<std::string, Histogram>> histograms_;
    // preserves insertion order of distinct label sets per metric, for stable rendering
    std::map<std::string, std::vector<Labels>> labelOrder_;
};

} // namespace darl

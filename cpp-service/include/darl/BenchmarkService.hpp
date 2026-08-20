#pragma once
// Benchmarks all four rate limiting algorithms by sending N sequential
// requests and recording per-request latency in microseconds. Direct port
// of BenchmarkService.java / BenchmarkResult.java.

#include "darl/Models.hpp"
#include "darl/RateLimiterFactory.hpp"

#include <cstdint>
#include <vector>

namespace darl {

struct BenchmarkResult {
    std::string algorithm;
    int totalRequests = 0;
    int allowedCount = 0;
    int rejectedCount = 0;
    int64_t p50Micros = 0, p95Micros = 0, p99Micros = 0;
    int64_t maxMicros = 0, minMicros = 0, avgMicros = 0;
    int64_t durationMs = 0;
    double throughputRps = 0.0;

    static BenchmarkResult compute(const std::string& algorithm, std::vector<int64_t> latencies,
                                    int allowed, int rejected, int64_t durationMs);
};

class BenchmarkService {
public:
    explicit BenchmarkService(RateLimiterFactory& factory) : factory_(factory) {}

    BenchmarkResult run(Algorithm algorithm, int requests, int limit, int windowSeconds, int burstSize);
    std::vector<BenchmarkResult> runAll(int requests, int limit, int windowSeconds, int burstSize);

private:
    RateLimiterFactory& factory_;
};

} // namespace darl

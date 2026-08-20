#include "darl/BenchmarkService.hpp"
#include "darl/Logger.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <numeric>
#include <random>
#include <sstream>

namespace darl {

namespace {
constexpr const char* kTag = "Benchmark";

std::string randomSuffix() {
    static thread_local std::mt19937_64 rng(std::random_device{}());
    std::ostringstream ss;
    ss << std::hex << (rng() & 0xFFFFFFFFULL);
    return ss.str().substr(0, 8);
}

std::string algoLower(Algorithm a) {
    std::string s = toString(a);
    std::transform(s.begin(), s.end(), s.begin(), ::tolower);
    return s;
}
} // namespace

BenchmarkResult BenchmarkResult::compute(const std::string& algorithm, std::vector<int64_t> latencies,
                                          int allowed, int rejected, int64_t durationMs) {
    std::sort(latencies.begin(), latencies.end());
    int n = static_cast<int>(latencies.size());

    BenchmarkResult r;
    r.algorithm = algorithm;
    r.totalRequests = n;
    r.allowedCount = allowed;
    r.rejectedCount = rejected;
    r.p50Micros = latencies[static_cast<size_t>(n * 0.50)];
    r.p95Micros = latencies[static_cast<size_t>(n * 0.95)];
    r.p99Micros = latencies[static_cast<size_t>(std::min(n - 1, static_cast<int>(n * 0.99)))];
    r.maxMicros = latencies[n - 1];
    r.minMicros = latencies[0];
    r.avgMicros = std::accumulate(latencies.begin(), latencies.end(), int64_t{0}) / n;
    r.durationMs = durationMs;
    r.throughputRps = n / (durationMs / 1000.0);
    return r;
}

BenchmarkResult BenchmarkService::run(Algorithm algorithm, int requests, int limit,
                                       int windowSeconds, int burstSize) {
    RateLimiter& limiter = factory_.forAlgorithm(algorithm);
    std::string clientId = "bench-" + algoLower(algorithm) + "-" + randomSuffix();

    std::vector<int64_t> latencies;
    latencies.reserve(requests);
    int allowed = 0, rejected = 0;

    DARL_LOG_INFO(kTag, "starting " + toString(algorithm) + " -- " + std::to_string(requests) +
                             " requests, limit=" + std::to_string(limit) + "/" +
                             std::to_string(windowSeconds) + "s burst=" + std::to_string(burstSize));

    auto wallStart = std::chrono::steady_clock::now();

    for (int i = 0; i < requests; ++i) {
        auto t0 = std::chrono::steady_clock::now();
        RateLimitResult result = limiter.checkAndConsume(clientId, limit, windowSeconds, burstSize);
        auto micros = std::chrono::duration_cast<std::chrono::microseconds>(
                          std::chrono::steady_clock::now() - t0)
                          .count();
        latencies.push_back(micros);
        if (result.allowed) ++allowed; else ++rejected;
    }

    auto durationMs = std::chrono::duration_cast<std::chrono::milliseconds>(
                           std::chrono::steady_clock::now() - wallStart)
                           .count();

    BenchmarkResult result = BenchmarkResult::compute(toString(algorithm), std::move(latencies),
                                                        allowed, rejected, durationMs);

    DARL_LOG_INFO(kTag, toString(algorithm) + " done -- p50=" + std::to_string(result.p50Micros) +
                             "us p99=" + std::to_string(result.p99Micros) +
                             "us max=" + std::to_string(result.maxMicros) +
                             "us allowed=" + std::to_string(allowed) +
                             " rejected=" + std::to_string(rejected));
    return result;
}

std::vector<BenchmarkResult> BenchmarkService::runAll(int requests, int limit, int windowSeconds,
                                                        int burstSize) {
    std::vector<BenchmarkResult> results;
    for (Algorithm a : {Algorithm::SLIDING_WINDOW, Algorithm::TOKEN_BUCKET, Algorithm::FIXED_WINDOW,
                         Algorithm::GCRA}) {
        results.push_back(run(a, requests, limit, windowSeconds, burstSize));
    }
    return results;
}

} // namespace darl

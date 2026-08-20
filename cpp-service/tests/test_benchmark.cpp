// Unit test for BenchmarkResult::compute -- verifies percentile math on a
// synthetic, known latency distribution (no Redis required).

#include "darl/BenchmarkService.hpp"

#include <cassert>
#include <iostream>
#include <vector>

using namespace darl;

static void testPercentileMath() {
    // 100 latencies: 1..100 microseconds.
    std::vector<int64_t> latencies;
    for (int64_t i = 1; i <= 100; ++i) latencies.push_back(i);

    BenchmarkResult r = BenchmarkResult::compute("GCRA", latencies, 90, 10, 1000);

    assert(r.totalRequests == 100);
    assert(r.minMicros == 1);
    assert(r.maxMicros == 100);
    assert(r.p50Micros == 51); // sorted[100*0.50] == sorted[50] == 51 (1-indexed value)
    assert(r.throughputRps == 100.0); // 100 requests / 1.0s
    std::cout << "testPercentileMath OK\n";
}

int main() {
    testPercentileMath();
    std::cout << "test_benchmark: all tests passed\n";
    return 0;
}

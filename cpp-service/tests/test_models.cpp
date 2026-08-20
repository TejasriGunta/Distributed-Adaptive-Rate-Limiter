// Unit tests for Models.hpp -- Algorithm <-> string round trip, and the
// RateLimitResult convenience factories.

#include "darl/Models.hpp"

#include <cassert>
#include <iostream>

using namespace darl;

static void testAlgorithmRoundTrip() {
    for (Algorithm a : {Algorithm::TOKEN_BUCKET, Algorithm::SLIDING_WINDOW,
                         Algorithm::FIXED_WINDOW, Algorithm::GCRA}) {
        assert(algorithmFromString(toString(a)) == a);
    }
    std::cout << "testAlgorithmRoundTrip OK\n";
}

static void testRateLimitResultFactories() {
    auto allowed = RateLimitResult::makeAllowed(100, 99, 12345, 1, "GCRA", "rl:gcra:x");
    assert(allowed.allowed == true);
    assert(allowed.remaining == 99);
    assert(allowed.limit == 100);

    auto rejected = RateLimitResult::makeRejected(100, 12345, 100, "GCRA", "rl:gcra:x");
    assert(rejected.allowed == false);
    assert(rejected.remaining == 0);
    std::cout << "testRateLimitResultFactories OK\n";
}

int main() {
    testAlgorithmRoundTrip();
    testRateLimitResultFactories();
    std::cout << "test_models: all tests passed\n";
    return 0;
}

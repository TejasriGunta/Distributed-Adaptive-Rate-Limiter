#pragma once
// Selects the correct RateLimiter implementation for a given algorithm.
// Owns the four singleton limiter instances (each is stateless -- all
// state lives in Redis -- so sharing one instance per algorithm across
// threads is safe, same as the original @Component beans).

#include "darl/Models.hpp"
#include "darl/RateLimiter.hpp"
#include "darl/RedisPool.hpp"

#include <memory>

namespace darl {

class RateLimiterFactory {
public:
    explicit RateLimiterFactory(RedisPool& redis);

    RateLimiter& forAlgorithm(Algorithm algorithm);

private:
    std::unique_ptr<RateLimiter> slidingWindow_;
    std::unique_ptr<RateLimiter> tokenBucket_;
    std::unique_ptr<RateLimiter> fixedWindow_;
    std::unique_ptr<RateLimiter> gcra_;
};

} // namespace darl

#include "darl/RateLimiterFactory.hpp"
#include "darl/impl/FixedWindowRateLimiter.hpp"
#include "darl/impl/GcraRateLimiter.hpp"
#include "darl/impl/SlidingWindowRateLimiter.hpp"
#include "darl/impl/TokenBucketRateLimiter.hpp"

#include <stdexcept>

namespace darl {

RateLimiterFactory::RateLimiterFactory(RedisPool& redis)
    : slidingWindow_(std::make_unique<impl::SlidingWindowRateLimiter>(redis)),
      tokenBucket_(std::make_unique<impl::TokenBucketRateLimiter>(redis)),
      fixedWindow_(std::make_unique<impl::FixedWindowRateLimiter>(redis)),
      gcra_(std::make_unique<impl::GcraRateLimiter>(redis)) {}

RateLimiter& RateLimiterFactory::forAlgorithm(Algorithm algorithm) {
    switch (algorithm) {
        case Algorithm::SLIDING_WINDOW: return *slidingWindow_;
        case Algorithm::TOKEN_BUCKET:   return *tokenBucket_;
        case Algorithm::FIXED_WINDOW:   return *fixedWindow_;
        case Algorithm::GCRA:           return *gcra_;
    }
    throw std::invalid_argument("Unknown algorithm");
}

} // namespace darl

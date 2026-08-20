#include "darl/RateLimiterFactory.hpp"
#include "darl/impl/GcraRateLimiter.hpp"
#include "darl/impl/TokenBucketRateLimiter.hpp"

#include <stdexcept>

namespace darl {

RateLimiterFactory::RateLimiterFactory(RedisPool& redis)
    : tokenBucket_(std::make_unique<impl::TokenBucketRateLimiter>(redis)),
      gcra_(std::make_unique<impl::GcraRateLimiter>(redis)) {}

RateLimiter& RateLimiterFactory::forAlgorithm(Algorithm algorithm) {
    switch (algorithm) {
        case Algorithm::TOKEN_BUCKET:   return *tokenBucket_;
        case Algorithm::GCRA:           return *gcra_;
    }
    throw std::invalid_argument("Unknown algorithm");
}

} // namespace darl

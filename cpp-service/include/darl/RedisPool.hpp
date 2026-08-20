#pragma once
// Thin connection-pooled wrapper over hiredis. Plays the role of
// StringRedisTemplate + DefaultRedisScript from the original Spring code:
// every rate limiter's Lua script is executed here via EVAL, and the
// adaptive-limit cache reads/writes plain GET/SETEX.
//
// hiredis contexts are not thread-safe for concurrent commands, so this
// pool hands out one exclusive connection per call (RAII "Lease") drawn
// from a fixed-size pool, matching Lettuce's connection-per-thread model
// closely enough for our purposes.

#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <optional>
#include <queue>
#include <string>
#include <vector>

struct redisContext;

namespace darl {

class RedisPool {
public:
    RedisPool(std::string host, int port, size_t poolSize = 16);
    ~RedisPool();

    RedisPool(const RedisPool&) = delete;
    RedisPool& operator=(const RedisPool&) = delete;

    // Returns the PONG reply, throws std::runtime_error on failure.
    std::string ping();

    std::optional<std::string> get(const std::string& key);
    void setex(const std::string& key, long ttlSeconds, const std::string& value);
    void del(const std::string& key);

    // Runs KEYS[]/ARGV[] through EVAL and returns the reply as a flat list
    // of integers -- every Lua script in ratelimit/impl/ returns only
    // integers (Redis converts Lua numbers to RESP integers on EVAL).
    std::vector<int64_t> evalInts(const std::string& script,
                                   const std::vector<std::string>& keys,
                                   const std::vector<std::string>& args);

private:
    struct Lease {
        RedisPool& pool;
        redisContext* ctx;
        explicit Lease(RedisPool& p);
        ~Lease();
        Lease(const Lease&) = delete;
    };
    friend struct Lease;

    redisContext* acquire();
    void release(redisContext* ctx);
    redisContext* connect() const;

    std::string host_;
    int port_;
    size_t poolSize_;
    std::queue<redisContext*> idle_;
    std::mutex mutex_;
    std::condition_variable cv_;
};

} // namespace darl

#include "darl/RedisPool.hpp"
#include "darl/Logger.hpp"

#include <hiredis/hiredis.h>

#include <stdexcept>

namespace darl {

namespace {
constexpr const char* kTag = "RedisPool";
}

RedisPool::RedisPool(std::string host, int port, size_t poolSize)
    : host_(std::move(host)), port_(port), poolSize_(poolSize) {
    for (size_t i = 0; i < poolSize_; ++i) {
        idle_.push(connect());
    }
    DARL_LOG_INFO(kTag, "connected pool of " + std::to_string(poolSize_) +
                             " connections to " + host_ + ":" + std::to_string(port_));
}

RedisPool::~RedisPool() {
    std::lock_guard<std::mutex> lock(mutex_);
    while (!idle_.empty()) {
        redisFree(idle_.front());
        idle_.pop();
    }
}

redisContext* RedisPool::connect() const {
    struct timeval timeout { 2, 0 }; // 2s connect timeout
    redisContext* ctx = redisConnectWithTimeout(host_.c_str(), port_, timeout);
    if (ctx == nullptr || ctx->err) {
        std::string err = ctx ? ctx->errstr : "allocation failed";
        if (ctx) redisFree(ctx);
        throw std::runtime_error("Redis connection failed: " + err);
    }
    return ctx;
}

redisContext* RedisPool::acquire() {
    std::unique_lock<std::mutex> lock(mutex_);
    cv_.wait(lock, [this] { return !idle_.empty(); });
    redisContext* ctx = idle_.front();
    idle_.pop();
    return ctx;
}

void RedisPool::release(redisContext* ctx) {
    std::lock_guard<std::mutex> lock(mutex_);
    idle_.push(ctx);
    cv_.notify_one();
}

RedisPool::Lease::Lease(RedisPool& p) : pool(p), ctx(p.acquire()) {}
RedisPool::Lease::~Lease() { pool.release(ctx); }

std::string RedisPool::ping() {
    Lease lease(*this);
    redisReply* reply = static_cast<redisReply*>(redisCommand(lease.ctx, "PING"));
    if (reply == nullptr) throw std::runtime_error("Redis PING failed: no reply");
    std::string result = (reply->type == REDIS_REPLY_STATUS || reply->type == REDIS_REPLY_STRING)
                              ? std::string(reply->str, reply->len)
                              : "UNKNOWN";
    freeReplyObject(reply);
    return result;
}

std::optional<std::string> RedisPool::get(const std::string& key) {
    Lease lease(*this);
    redisReply* reply = static_cast<redisReply*>(
        redisCommand(lease.ctx, "GET %s", key.c_str()));
    if (reply == nullptr) throw std::runtime_error("Redis GET failed: no reply");
    std::optional<std::string> result;
    if (reply->type == REDIS_REPLY_STRING) {
        result = std::string(reply->str, reply->len);
    }
    freeReplyObject(reply);
    return result;
}

void RedisPool::setex(const std::string& key, long ttlSeconds, const std::string& value) {
    Lease lease(*this);
    redisReply* reply = static_cast<redisReply*>(
        redisCommand(lease.ctx, "SETEX %s %ld %s", key.c_str(), ttlSeconds, value.c_str()));
    if (reply == nullptr) throw std::runtime_error("Redis SETEX failed: no reply");
    freeReplyObject(reply);
}

void RedisPool::del(const std::string& key) {
    Lease lease(*this);
    redisReply* reply = static_cast<redisReply*>(redisCommand(lease.ctx, "DEL %s", key.c_str()));
    if (reply == nullptr) throw std::runtime_error("Redis DEL failed: no reply");
    freeReplyObject(reply);
}

std::vector<int64_t> RedisPool::evalInts(const std::string& script,
                                          const std::vector<std::string>& keys,
                                          const std::vector<std::string>& args) {
    Lease lease(*this);

    std::vector<const char*> argv;
    std::vector<size_t> argvLen;
    argv.push_back("EVAL");
    argvLen.push_back(4);
    argv.push_back(script.c_str());
    argvLen.push_back(script.size());
    std::string numKeys = std::to_string(keys.size());
    argv.push_back(numKeys.c_str());
    argvLen.push_back(numKeys.size());
    for (const auto& k : keys) {
        argv.push_back(k.c_str());
        argvLen.push_back(k.size());
    }
    for (const auto& a : args) {
        argv.push_back(a.c_str());
        argvLen.push_back(a.size());
    }

    redisReply* reply = static_cast<redisReply*>(
        redisCommandArgv(lease.ctx, static_cast<int>(argv.size()), argv.data(), argvLen.data()));

    if (reply == nullptr) {
        throw std::runtime_error("Redis EVAL failed: no reply (connection error)");
    }
    if (reply->type == REDIS_REPLY_ERROR) {
        std::string err(reply->str, reply->len);
        freeReplyObject(reply);
        throw std::runtime_error("Redis EVAL error: " + err);
    }
    if (reply->type != REDIS_REPLY_ARRAY) {
        freeReplyObject(reply);
        throw std::runtime_error("Redis EVAL: unexpected reply type");
    }

    std::vector<int64_t> result;
    result.reserve(reply->elements);
    for (size_t i = 0; i < reply->elements; ++i) {
        redisReply* el = reply->element[i];
        if (el->type == REDIS_REPLY_INTEGER) {
            result.push_back(el->integer);
        } else if (el->type == REDIS_REPLY_STRING) {
            result.push_back(std::stoll(std::string(el->str, el->len)));
        } else {
            result.push_back(0);
        }
    }
    freeReplyObject(reply);
    return result;
}

} // namespace darl

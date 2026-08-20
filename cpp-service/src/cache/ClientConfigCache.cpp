#include "darl/ClientConfigCache.hpp"
#include "darl/Logger.hpp"

#include <chrono>

namespace darl {

namespace {
constexpr const char* kTag = "ConfigCache";
}

ClientConfigCache::ClientConfigCache(storage::ClientConfigRepository& repository)
    : repository_(repository) {}

ClientConfigCache::~ClientConfigCache() {
    stopping_ = true;
    if (refreshThread_.joinable()) refreshThread_.join();
}

void ClientConfigCache::warmUp() {
    loadAll();
    DARL_LOG_INFO(kTag, "warmed up with " + std::to_string(size()) + " active configs");
}

void ClientConfigCache::startBackgroundRefresh() {
    refreshThread_ = std::thread([this] {
        while (!stopping_) {
            std::this_thread::sleep_for(std::chrono::seconds(60));
            if (stopping_) break;
            size_t before = size();
            loadAll();
            DARL_LOG_DEBUG(kTag, "refreshed -- " + std::to_string(size()) +
                                      " configs loaded (was " + std::to_string(before) + ")");
        }
    });
}

std::optional<ClientConfig> ClientConfigCache::get(const std::string& clientId) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = cache_.find(clientId);
        if (it != cache_.end()) return it->second;
    }
    auto fromDb = repository_.findByClientId(clientId);
    if (fromDb) {
        std::lock_guard<std::mutex> lock(mutex_);
        cache_[clientId] = *fromDb;
        DARL_LOG_DEBUG(kTag, "cache miss for clientId=" + clientId + ", loaded from DB");
    }
    return fromDb;
}

void ClientConfigCache::put(const std::string& clientId, const ClientConfig& config) {
    std::lock_guard<std::mutex> lock(mutex_);
    cache_[clientId] = config;
}

void ClientConfigCache::evict(const std::string& clientId) {
    std::lock_guard<std::mutex> lock(mutex_);
    cache_.erase(clientId);
}

size_t ClientConfigCache::size() {
    std::lock_guard<std::mutex> lock(mutex_);
    return cache_.size();
}

void ClientConfigCache::loadAll() {
    auto configs = repository_.findAllByActiveTrue();
    std::lock_guard<std::mutex> lock(mutex_);
    for (const auto& c : configs) {
        cache_[c.clientId] = c;
    }
}

} // namespace darl

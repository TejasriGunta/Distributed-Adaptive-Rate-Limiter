#pragma once
// In-memory client config cache -- equivalent to ClientConfigCache.java.
// Warms up from PostgreSQL on construction and refreshes every 60s on a
// background thread; a get() miss falls through to a direct DB read and
// populates the cache (same lazy-load behavior as the original).

#include "darl/Models.hpp"
#include "darl/storage/ClientConfigRepository.hpp"

#include <atomic>
#include <mutex>
#include <optional>
#include <thread>
#include <unordered_map>

namespace darl {

class ClientConfigCache {
public:
    explicit ClientConfigCache(storage::ClientConfigRepository& repository);
    ~ClientConfigCache();

    ClientConfigCache(const ClientConfigCache&) = delete;
    ClientConfigCache& operator=(const ClientConfigCache&) = delete;

    void warmUp();
    std::optional<ClientConfig> get(const std::string& clientId);
    void put(const std::string& clientId, const ClientConfig& config);
    void evict(const std::string& clientId);
    size_t size();

    // Starts the 60s background refresh loop (call once after warmUp()).
    void startBackgroundRefresh();

private:
    void loadAll();

    storage::ClientConfigRepository& repository_;
    std::mutex mutex_;
    std::unordered_map<std::string, ClientConfig> cache_;

    std::thread refreshThread_;
    std::atomic<bool> stopping_{false};
};

} // namespace darl

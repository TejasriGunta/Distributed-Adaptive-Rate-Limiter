#include "darl/StartupValidator.hpp"
#include "darl/Logger.hpp"

#include <stdexcept>

namespace darl {

namespace {
constexpr const char* kTag = "Startup";
}

void StartupValidator::run(RedisPool& redis, PostgresPool& pg, storage::ClientConfigRepository& repo) {
    DARL_LOG_INFO(kTag, "=== distributed_adaptive_rate_limiter (C++) starting up ===");

    try {
        std::string pong = redis.ping();
        DARL_LOG_INFO(kTag, "[Redis] ping=" + pong);
    } catch (const std::exception& e) {
        DARL_LOG_ERROR(kTag, std::string("[Redis] health check FAILED: ") + e.what());
        throw std::runtime_error("Redis unavailable on startup");
    }

    try {
        long count = pg.countClientConfigs();
        DARL_LOG_INFO(kTag, "[Postgres] connected -- client_configs rows: " + std::to_string(count));
        for (const auto& cfg : repo.findAllByActiveTrue()) {
            DARL_LOG_INFO(kTag, "[Postgres] loaded config: clientId=" + cfg.clientId +
                                     " algorithm=" + toString(cfg.algorithm) +
                                     " rps=" + std::to_string(cfg.ratePerSecond));
        }
    } catch (const std::exception& e) {
        DARL_LOG_ERROR(kTag, std::string("[Postgres] health check FAILED: ") + e.what());
        throw std::runtime_error("PostgreSQL unavailable on startup");
    }

    DARL_LOG_INFO(kTag, "=== All storage backends healthy. Ready. ===");
}

} // namespace darl

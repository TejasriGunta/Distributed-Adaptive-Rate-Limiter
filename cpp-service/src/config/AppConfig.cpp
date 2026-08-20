#include "darl/AppConfig.hpp"
#include "darl/Logger.hpp"

#include <yaml-cpp/yaml.h>
#include <cstdlib>

namespace darl {

namespace {
constexpr const char* kTag = "AppConfig";

std::string envOr(const char* name, const std::string& fallback) {
    const char* v = std::getenv(name);
    return v != nullptr ? std::string(v) : fallback;
}

int envOr(const char* name, int fallback) {
    const char* v = std::getenv(name);
    if (v == nullptr) return fallback;
    try {
        return std::stoi(v);
    } catch (...) {
        return fallback;
    }
}

void applyJdbcUrlOverride(PostgresConfig& pg) {
    const char* v = std::getenv("SPRING_DATASOURCE_URL");
    if (v == nullptr) return;
    std::string url(v);
    const std::string prefix = "jdbc:postgresql://";
    if (url.rfind(prefix, 0) != 0) return;
    std::string rest = url.substr(prefix.size());
    auto slashPos = rest.find('/');
    if (slashPos == std::string::npos) return;
    std::string hostPort = rest.substr(0, slashPos);
    pg.database = rest.substr(slashPos + 1);
    auto colonPos = hostPort.find(':');
    if (colonPos == std::string::npos) {
        pg.host = hostPort;
    } else {
        pg.host = hostPort.substr(0, colonPos);
        try {
            pg.port = std::stoi(hostPort.substr(colonPos + 1));
        } catch (...) {}
    }
}
} // namespace

AppConfig AppConfig::load(const std::string& yamlPath) {
    AppConfig cfg;

    try {
        YAML::Node root = YAML::LoadFile(yamlPath);

        if (auto n = root["postgres"]) {
            if (n["host"]) cfg.postgres.host = n["host"].as<std::string>();
            if (n["port"]) cfg.postgres.port = n["port"].as<int>();
            if (n["database"]) cfg.postgres.database = n["database"].as<std::string>();
            if (n["user"]) cfg.postgres.user = n["user"].as<std::string>();
            if (n["password"]) cfg.postgres.password = n["password"].as<std::string>();
            if (n["pool_size"]) cfg.postgres.poolSize = n["pool_size"].as<int>();
        }
        if (auto n = root["redis"]) {
            if (n["host"]) cfg.redis.host = n["host"].as<std::string>();
            if (n["port"]) cfg.redis.port = n["port"].as<int>();
        }
        if (auto n = root["server"]) {
            if (n["http_port"]) cfg.server.httpPort = n["http_port"].as<int>();
            if (n["grpc_port"]) cfg.server.grpcPort = n["grpc_port"].as<int>();
        }
        if (auto n = root["rate_limiter"]) {
            if (n["default_algorithm"]) cfg.rateLimiter.defaultAlgorithm = n["default_algorithm"].as<std::string>();
            if (n["default_rate_per_second"]) cfg.rateLimiter.defaultRatePerSecond = n["default_rate_per_second"].as<int>();
            if (n["default_burst_size"]) cfg.rateLimiter.defaultBurstSize = n["default_burst_size"].as<int>();
            if (n["default_window_seconds"]) cfg.rateLimiter.defaultWindowSeconds = n["default_window_seconds"].as<int>();
        }
    } catch (const std::exception& e) {
        DARL_LOG_WARN(kTag, std::string("could not load ") + yamlPath +
                                 " (" + e.what() + ") -- using built-in defaults");
    }

    // Environment overrides are useful when running the service locally.
    applyJdbcUrlOverride(cfg.postgres);
    cfg.postgres.user = envOr("SPRING_DATASOURCE_USERNAME", cfg.postgres.user);
    cfg.postgres.password = envOr("SPRING_DATASOURCE_PASSWORD", cfg.postgres.password);
    cfg.redis.host = envOr("SPRING_DATA_REDIS_HOST", cfg.redis.host);
    cfg.redis.port = envOr("SPRING_DATA_REDIS_PORT", cfg.redis.port);
    cfg.server.httpPort = envOr("DARL_HTTP_PORT", cfg.server.httpPort);
    cfg.server.grpcPort = envOr("DARL_GRPC_PORT", cfg.server.grpcPort);

    return cfg;
}

} // namespace darl

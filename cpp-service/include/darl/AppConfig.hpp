#pragma once
// Typed configuration, equivalent to application.yml + AppProperties.java.
// Loaded from config/config.yaml, with values overridable by environment
// variables for local or hosted deployments.

#include <string>

namespace darl {

struct PostgresConfig {
    std::string host = "localhost";
    int port = 5432;
    std::string database = "rate_limiter";
    std::string user = "darl";
    std::string password = "darl_secret";
    int poolSize = 10;
};

struct RedisConfig {
    std::string host = "localhost";
    int port = 6379;
};

struct RateLimiterDefaults {
    std::string defaultAlgorithm = "GCRA";
    int defaultRatePerSecond = 100;
    int defaultBurstSize = 200;
    int defaultWindowSeconds = 60;
};

struct ServerConfig {
    int httpPort = 8080;
    int grpcPort = 9091;
};

struct AppConfig {
    PostgresConfig postgres;
    RedisConfig redis;
    RateLimiterDefaults rateLimiter;
    ServerConfig server;

    // Loads config/config.yaml (if present) then applies environment
    // variable overrides. Returns defaults if no file is found.
    static AppConfig load(const std::string& yamlPath);
};

} // namespace darl

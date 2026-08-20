#pragma once
// Typed configuration, equivalent to application.yml + AppProperties.java.
// Loaded from config/config.yaml, with every value overridable by an
// environment variable -- same override names used in the original
// docker-compose / Kubernetes deployment so existing ops tooling still works:
//   SPRING_DATASOURCE_URL, SPRING_DATASOURCE_USERNAME, SPRING_DATASOURCE_PASSWORD,
//   SPRING_DATA_REDIS_HOST, SPRING_DATA_REDIS_PORT, DARL_ADAPTIVE_INFERENCE_URL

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

struct AdaptiveConfig {
    bool enabled = true;
    std::string inferenceUrl = "http://localhost:8000";
    long cacheTtlSeconds = 300;
    int circuitBreakerThreshold = 5;
};

struct ShadowModeConfig {
    bool enabled = false;
    std::string experimentId = "exp-001";
};

struct ServerConfig {
    int httpPort = 8080;
    // 9091, not 9090, to avoid colliding with Prometheus's host port when
    // both run alongside the app in docker-compose (matches the original
    // project's application.yml grpc.server.port, the authoritative value --
    // the README's grpcurl example used 9090, which was a doc inconsistency
    // in the original repo).
    int grpcPort = 9091;
};

struct AppConfig {
    PostgresConfig postgres;
    RedisConfig redis;
    RateLimiterDefaults rateLimiter;
    AdaptiveConfig adaptive;
    ShadowModeConfig shadowMode;
    ServerConfig server;

    // Loads config/config.yaml (if present) then applies environment
    // variable overrides. Returns defaults if no file is found.
    static AppConfig load(const std::string& yamlPath);
};

} // namespace darl

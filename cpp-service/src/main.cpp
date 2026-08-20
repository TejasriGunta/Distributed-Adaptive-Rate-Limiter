// Entry point -- equivalent of RateLimiterApplication.java. Wires every
// component together (no DI framework: plain constructor injection),
// runs migrations, validates storage backends, warms the config cache,
// starts the background threads (config-cache refresh, anomaly detector),
// and serves REST (http_port) + optionally gRPC (grpc_port) until SIGINT/SIGTERM.

#include "darl/AdaptiveRateLimitService.hpp"
#include "darl/AnomalyDetector.hpp"
#include "darl/AppConfig.hpp"
#include "darl/AuditService.hpp"
#include "darl/BenchmarkService.hpp"
#include "darl/ClientConfigCache.hpp"
#include "darl/HttpServer.hpp"
#include "darl/Logger.hpp"
#include "darl/MetricsRegistry.hpp"
#include "darl/MetricsService.hpp"
#include "darl/MigrationRunner.hpp"
#include "darl/PostgresPool.hpp"
#include "darl/RateLimitService.hpp"
#include "darl/RateLimiterFactory.hpp"
#include "darl/RedisPool.hpp"
#include "darl/ShadowModeService.hpp"
#include "darl/StartupValidator.hpp"
#include "darl/ThreadPool.hpp"
#include "darl/rest/ActuatorController.hpp"
#include "darl/rest/BenchmarkController.hpp"
#include "darl/rest/CacheAdminController.hpp"
#include "darl/rest/ExperimentController.hpp"
#include "darl/rest/RateLimitController.hpp"
#include "darl/storage/AbExperimentResultRepository.hpp"
#include "darl/storage/AnomalyEventRepository.hpp"
#include "darl/storage/AuditLogRepository.hpp"
#include "darl/storage/ClientConfigRepository.hpp"

#ifdef DARL_WITH_GRPC
#include "darl/grpc/RateLimitGrpcService.hpp"
#endif

#include <csignal>
#include <cstdlib>
#include <thread>

namespace {
constexpr const char* kTag = "Main";
darl::web::HttpServer* g_server = nullptr;

void handleSignal(int) {
    if (g_server != nullptr) g_server->stop();
}
} // namespace

int main(int argc, char** argv) {
    std::signal(SIGINT, handleSignal);
    std::signal(SIGTERM, handleSignal);

    std::string configPath = argc > 1 ? argv[1] : "config/config.yaml";
    darl::AppConfig config = darl::AppConfig::load(configPath);

    DARL_LOG_INFO(kTag, "config loaded: postgres=" + config.postgres.host + ":" +
                             std::to_string(config.postgres.port) +
                             " redis=" + config.redis.host + ":" + std::to_string(config.redis.port));

    darl::RedisPool redis(config.redis.host, config.redis.port, 16);
    darl::PostgresPool postgres(config.postgres.host, config.postgres.port, config.postgres.database,
                                 config.postgres.user, config.postgres.password,
                                 static_cast<size_t>(config.postgres.poolSize));

    darl::MigrationRunner::run(postgres, "migrations");

    darl::storage::ClientConfigRepository clientConfigRepo(postgres);
    darl::storage::AuditLogRepository auditLogRepo(postgres);
    darl::storage::AnomalyEventRepository anomalyEventRepo(postgres);
    darl::storage::AbExperimentResultRepository abExperimentRepo(postgres);

    darl::StartupValidator::run(redis, postgres, clientConfigRepo);

    darl::MetricsRegistry metricsRegistry;
    darl::MetricsService metricsService(metricsRegistry);

    darl::ClientConfigCache configCache(clientConfigRepo);
    configCache.warmUp();
    configCache.startBackgroundRefresh();

    darl::RateLimiterFactory limiterFactory(redis);

    // Thread pools -- pool sizes mirror the original AsyncConfig.java
    // executors (auditExecutor max=8, adaptiveExecutor max=4, shadowExecutor max=4).
    darl::ThreadPool auditExecutor(8, "audit");
    darl::ThreadPool adaptiveExecutor(4, "adaptive");
    darl::ThreadPool shadowExecutor(4, "shadow");

    darl::AuditService auditService(auditLogRepo, auditExecutor);
    darl::AdaptiveRateLimitService adaptiveService(redis, auditLogRepo, metricsService,
                                                    adaptiveExecutor, config.adaptive);
    darl::ShadowModeService shadowService(abExperimentRepo, limiterFactory, metricsService,
                                           shadowExecutor, config.shadowMode.experimentId);

    darl::RateLimitService rateLimitService(configCache, limiterFactory, config.rateLimiter,
                                             auditService, adaptiveService, shadowService,
                                             metricsService, config.adaptive.enabled,
                                             config.shadowMode.enabled);

    darl::AnomalyDetector anomalyDetector(auditLogRepo, anomalyEventRepo, metricsService);
    anomalyDetector.start();

    darl::BenchmarkService benchmarkService(limiterFactory);

#ifdef DARL_WITH_GRPC
    std::thread grpcThread;
    if (config.server.grpcPort > 0) {
        std::string bindAddress = "0.0.0.0:" + std::to_string(config.server.grpcPort);
        grpcThread = std::thread([&rateLimitService, bindAddress] {
            darl::grpcsvc::runGrpcServer(bindAddress, rateLimitService);
        });
    }
#else
    DARL_LOG_WARN(kTag, "built without gRPC support (DARL_WITH_GRPC=OFF) -- REST API only");
#endif

    darl::web::HttpServer server(32);
    g_server = &server;

    darl::rest::registerRateLimitController(server, rateLimitService);
    darl::rest::registerCacheAdminController(server, configCache);
    darl::rest::registerBenchmarkController(server, benchmarkService);
    darl::rest::registerExperimentController(server, abExperimentRepo);
    darl::rest::registerActuatorController(server, redis, postgres, metricsRegistry);

    DARL_LOG_INFO(kTag, "=== darl-cpp ready ===");
    server.listen(config.server.httpPort);

#ifdef DARL_WITH_GRPC
    if (grpcThread.joinable()) {
        // gRPC's Server::Wait() blocks forever; on process shutdown the
        // container is stopped, so we don't attempt a clean gRPC shutdown here.
        grpcThread.detach();
    }
#endif

    DARL_LOG_INFO(kTag, "shutdown complete");
    return 0;
}

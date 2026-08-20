#pragma once
// A/B shadow testing -- direct port of ShadowModeService.java. On every
// request (when shadow mode is enabled) replays the rate-limit check in an
// isolated Redis key namespace ("shadow:<clientId>") using the ML-predicted
// adaptive limit. The primary decision and primary Redis counters are
// never touched. Results land in ab_experiment_results; divergences
// (static ALLOW vs adaptive REJECT or vice-versa) bump a metric.

#include "darl/AppConfig.hpp"
#include "darl/MetricsService.hpp"
#include "darl/Models.hpp"
#include "darl/RateLimiterFactory.hpp"
#include "darl/ThreadPool.hpp"
#include "darl/storage/AbExperimentResultRepository.hpp"

namespace darl {

class ShadowModeService {
public:
    ShadowModeService(storage::AbExperimentResultRepository& repo, RateLimiterFactory& factory,
                       MetricsService& metrics, ThreadPool& executor, std::string experimentId);

    void runShadow(const std::string& clientId, const RateLimitResult& primaryResult,
                    int staticLimit, int adaptiveLimit, const ClientConfig& config);

private:
    storage::AbExperimentResultRepository& repo_;
    RateLimiterFactory& factory_;
    MetricsService& metrics_;
    ThreadPool& executor_;
    std::string experimentId_;
};

} // namespace darl

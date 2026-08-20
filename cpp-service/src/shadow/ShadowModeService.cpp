#include "darl/ShadowModeService.hpp"
#include "darl/Logger.hpp"

#include <cmath>
#include <sstream>

namespace darl {

namespace {
constexpr const char* kTag = "Shadow";

std::string fmt1(double v) {
    std::ostringstream ss;
    ss.precision(1);
    ss << std::fixed << v;
    return ss.str();
}
} // namespace

ShadowModeService::ShadowModeService(storage::AbExperimentResultRepository& repo,
                                      RateLimiterFactory& factory, MetricsService& metrics,
                                      ThreadPool& executor, std::string experimentId)
    : repo_(repo), factory_(factory), metrics_(metrics), executor_(executor),
      experimentId_(std::move(experimentId)) {}

void ShadowModeService::runShadow(const std::string& clientId, const RateLimitResult& primaryResult,
                                   int staticLimit, int adaptiveLimit, const ClientConfig& config) {
    executor_.submit([this, clientId, primaryResult, staticLimit, adaptiveLimit, config] {
        try {
            RateLimiter& limiter = factory_.forAlgorithm(config.algorithm);
            // Isolated shadow key space -- does not consume tokens from the
            // live rate-limit counters (see RateLimiter key prefixes, which
            // all embed clientId verbatim into the Redis key).
            RateLimitResult shadowResult = limiter.checkAndConsume(
                "shadow:" + clientId, adaptiveLimit, config.windowSeconds, adaptiveLimit);

            double divergencePct = staticLimit > 0
                ? std::abs(adaptiveLimit - staticLimit) * 100.0 / staticLimit
                : 0.0;

            std::string decisionStatic = primaryResult.allowed ? "ALLOWED" : "REJECTED";
            std::string decisionAdaptive = shadowResult.allowed ? "ALLOWED" : "REJECTED";

            AbExperimentResult record;
            record.experimentId = experimentId_;
            record.clientId = clientId;
            record.staticLimit = staticLimit;
            record.adaptiveLimit = adaptiveLimit;
            record.divergencePct = divergencePct;
            record.actualRps = primaryResult.currentCount / static_cast<double>(config.windowSeconds);
            record.decisionStatic = decisionStatic;
            record.decisionAdaptive = decisionAdaptive;
            repo_.save(record);

            if (decisionStatic != decisionAdaptive) {
                metrics_.recordShadowDivergence();
                DARL_LOG_INFO(kTag, "DIVERGENCE clientId=" + clientId + " experimentId=" + experimentId_ +
                                         " staticLimit=" + std::to_string(staticLimit) +
                                         " adaptiveLimit=" + std::to_string(adaptiveLimit) +
                                         " divergencePct=" + fmt1(divergencePct) + "% " +
                                         "staticDecision=" + decisionStatic +
                                         " adaptiveDecision=" + decisionAdaptive);
            }
        } catch (const std::exception& e) {
            DARL_LOG_WARN(kTag, "failed to record shadow result for " + clientId + ": " + e.what());
        }
    });
}

} // namespace darl

#include "darl/AuditService.hpp"
#include "darl/Logger.hpp"

namespace darl {

namespace {
constexpr const char* kTag = "Audit";
}

void AuditService::record(const std::string& clientId, const RateLimitResult& result) {
    executor_.submit([this, clientId, result] {
        try {
            AuditLog entry;
            entry.clientId = clientId;
            entry.decision = result.allowed ? "ALLOWED" : "REJECTED";
            entry.algorithm = result.algorithm;
            entry.limitApplied = result.limit;
            entry.currentCount = result.currentCount;
            entry.redisShard = "localhost:6379";
            repo_.save(entry);
        } catch (const std::exception& e) {
            DARL_LOG_WARN(kTag, "failed to write record for " + clientId + ": " + e.what());
        }
    });
}

} // namespace darl

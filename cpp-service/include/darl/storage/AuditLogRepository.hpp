#pragma once
// Equivalent to AuditLogRepository.java. Writes rate_limit_audit_log rows
// and answers the two aggregate queries used by AdaptiveRateLimitService
// (per-client rolling count) and AnomalyDetector (per-client-grouped count).

#include "darl/Models.hpp"
#include "darl/PostgresPool.hpp"

#include <string>
#include <utility>
#include <vector>

namespace darl::storage {

class AuditLogRepository {
public:
    explicit AuditLogRepository(PostgresPool& pg) : pg_(pg) {}

    void save(const AuditLog& entry);

    // COUNT(*) FROM rate_limit_audit_log WHERE client_id = ? AND created_at >= now() - sinceSeconds
    long countByClientIdSince(const std::string& clientId, int sinceSeconds);

    // Same, grouped by client_id -- {clientId, count} pairs.
    std::vector<std::pair<std::string, long>> countByClientSince(int sinceSeconds);

private:
    PostgresPool& pg_;
};

} // namespace darl::storage

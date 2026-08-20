#include "darl/storage/AuditLogRepository.hpp"

#include <pqxx/pqxx>

namespace darl::storage {

void AuditLogRepository::save(const AuditLog& entry) {
    auto lease = pg_.acquire();
    pqxx::work tx(lease.conn());
    tx.exec_params(
        "INSERT INTO rate_limit_audit_log "
        "(client_id, decision, algorithm, limit_applied, current_count, redis_shard, trace_id) "
        "VALUES ($1, $2, $3, $4, $5, $6, $7)",
        entry.clientId, entry.decision, entry.algorithm, entry.limitApplied,
        entry.currentCount, entry.redisShard, entry.traceId);
    tx.commit();
}

long AuditLogRepository::countByClientIdSince(const std::string& clientId, int sinceSeconds) {
    auto lease = pg_.acquire();
    pqxx::work tx(lease.conn());
    auto row = tx.exec_params1(
        "SELECT COUNT(*) FROM rate_limit_audit_log "
        "WHERE client_id = $1 AND created_at >= NOW() - ($2 * INTERVAL '1 second')",
        clientId, sinceSeconds);
    tx.commit();
    return row[0].as<long>();
}

std::vector<std::pair<std::string, long>> AuditLogRepository::countByClientSince(int sinceSeconds) {
    auto lease = pg_.acquire();
    pqxx::work tx(lease.conn());
    auto result = tx.exec_params(
        "SELECT client_id, COUNT(*) FROM rate_limit_audit_log "
        "WHERE created_at >= NOW() - ($1 * INTERVAL '1 second') GROUP BY client_id",
        sinceSeconds);
    tx.commit();

    std::vector<std::pair<std::string, long>> counts;
    counts.reserve(result.size());
    for (const auto& row : result) {
        counts.emplace_back(row[0].as<std::string>(), row[1].as<long>());
    }
    return counts;
}

} // namespace darl::storage

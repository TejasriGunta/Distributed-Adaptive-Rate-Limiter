#include "darl/storage/AbExperimentResultRepository.hpp"

#include <pqxx/pqxx>

namespace darl::storage {

void AbExperimentResultRepository::save(const AbExperimentResult& result) {
    auto lease = pg_.acquire();
    pqxx::work tx(lease.conn());
    tx.exec_params(
        "INSERT INTO ab_experiment_results "
        "(experiment_id, client_id, static_limit, adaptive_limit, divergence_pct, actual_rps, "
        " decision_static, decision_adaptive) "
        "VALUES ($1, $2, $3, $4, $5, $6, $7, $8)",
        result.experimentId, result.clientId, result.staticLimit, result.adaptiveLimit,
        result.divergencePct, result.actualRps, result.decisionStatic, result.decisionAdaptive);
    tx.commit();
}

std::vector<AbExperimentResult> AbExperimentResultRepository::findByExperimentIdPaged(
    const std::string& experimentId, int page, int size) {
    auto lease = pg_.acquire();
    pqxx::work tx(lease.conn());
    auto result = tx.exec_params(
        "SELECT id, experiment_id, client_id, recorded_at, static_limit, adaptive_limit, "
        "       divergence_pct, actual_rps, decision_static, decision_adaptive "
        "FROM ab_experiment_results WHERE experiment_id = $1 "
        "ORDER BY recorded_at DESC LIMIT $2 OFFSET $3",
        experimentId, size, page * size);
    tx.commit();

    std::vector<AbExperimentResult> rows;
    rows.reserve(result.size());
    for (const auto& r : result) {
        AbExperimentResult row;
        row.id = r["id"].as<int64_t>();
        row.experimentId = r["experiment_id"].as<std::string>();
        row.clientId = r["client_id"].as<std::string>();
        row.recordedAt = r["recorded_at"].as<std::string>();
        row.staticLimit = r["static_limit"].as<int>();
        row.adaptiveLimit = r["adaptive_limit"].as<int>();
        row.divergencePct = r["divergence_pct"].is_null() ? 0.0 : r["divergence_pct"].as<double>();
        row.actualRps = r["actual_rps"].is_null() ? 0.0 : r["actual_rps"].as<double>();
        row.decisionStatic = r["decision_static"].as<std::string>();
        row.decisionAdaptive = r["decision_adaptive"].as<std::string>();
        rows.push_back(std::move(row));
    }
    return rows;
}

ExperimentSummaryTotals AbExperimentResultRepository::experimentSummary(
    const std::string& experimentId) {
    auto lease = pg_.acquire();
    pqxx::work tx(lease.conn());
    auto row = tx.exec_params1(
        "SELECT COUNT(*), AVG(divergence_pct), "
        "       SUM(CASE WHEN decision_static != decision_adaptive THEN 1 ELSE 0 END) "
        "FROM ab_experiment_results WHERE experiment_id = $1",
        experimentId);
    tx.commit();

    ExperimentSummaryTotals totals;
    totals.total = row[0].as<long>();
    totals.avgDivergencePct = row[1].is_null() ? 0.0 : row[1].as<double>();
    totals.divergences = row[2].is_null() ? 0L : row[2].as<long>();
    return totals;
}

std::vector<ClientSummaryRow> AbExperimentResultRepository::summaryByClient(
    const std::string& experimentId) {
    auto lease = pg_.acquire();
    pqxx::work tx(lease.conn());
    auto result = tx.exec_params(
        "SELECT client_id, COUNT(*) AS total, AVG(divergence_pct) AS avg_divergence, "
        "       SUM(CASE WHEN decision_static != decision_adaptive THEN 1 ELSE 0 END) AS divergences "
        "FROM ab_experiment_results WHERE experiment_id = $1 "
        "GROUP BY client_id ORDER BY divergences DESC",
        experimentId);
    tx.commit();

    std::vector<ClientSummaryRow> rows;
    rows.reserve(result.size());
    for (const auto& r : result) {
        ClientSummaryRow row;
        row.clientId = r["client_id"].as<std::string>();
        row.total = r["total"].as<long>();
        row.avgDivergencePct = r["avg_divergence"].is_null() ? 0.0 : r["avg_divergence"].as<double>();
        row.divergences = r["divergences"].is_null() ? 0L : r["divergences"].as<long>();
        rows.push_back(std::move(row));
    }
    return rows;
}

} // namespace darl::storage

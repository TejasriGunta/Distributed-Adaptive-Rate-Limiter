#include "darl/storage/AnomalyEventRepository.hpp"

#include <pqxx/pqxx>

namespace darl::storage {

void AnomalyEventRepository::save(const AnomalyEvent& event) {
    auto lease = pg_.acquire();
    pqxx::work tx(lease.conn());
    tx.exec_params(
        "INSERT INTO anomaly_events "
        "(client_id, z_score, rps_at_spike, rolling_mean, rolling_stddev, action_taken) "
        "VALUES ($1, $2, $3, $4, $5, $6)",
        event.clientId, event.zScore, event.rpsAtSpike, event.rollingMean,
        event.rollingStddev, event.actionTaken);
    tx.commit();
}

} // namespace darl::storage

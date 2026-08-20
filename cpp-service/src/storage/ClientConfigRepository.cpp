#include "darl/storage/ClientConfigRepository.hpp"

#include <pqxx/pqxx>

namespace darl::storage {

namespace {
ClientConfig rowToConfig(const pqxx::row& row) {
    ClientConfig c;
    c.clientId = row["client_id"].as<std::string>();
    c.algorithm = algorithmFromString(row["algorithm"].as<std::string>());
    c.ratePerSecond = row["rate_per_second"].as<int>();
    c.burstSize = row["burst_size"].as<int>();
    c.windowSeconds = row["window_seconds"].as<int>();
    c.active = row["is_active"].as<bool>();
    return c;
}
} // namespace

std::optional<ClientConfig> ClientConfigRepository::findByClientId(const std::string& clientId) {
    auto lease = pg_.acquire();
    pqxx::work tx(lease.conn());
    auto result = tx.exec(
        "SELECT client_id, algorithm, rate_per_second, burst_size, window_seconds, is_active "
        "FROM client_configs WHERE client_id = " + tx.quote(clientId));
    tx.commit();
    if (result.empty()) return std::nullopt;
    return rowToConfig(result[0]);
}

std::vector<ClientConfig> ClientConfigRepository::findAllByActiveTrue() {
    auto lease = pg_.acquire();
    pqxx::work tx(lease.conn());
    auto result = tx.exec(
        "SELECT client_id, algorithm, rate_per_second, burst_size, window_seconds, is_active "
        "FROM client_configs WHERE is_active = TRUE");
    tx.commit();

    std::vector<ClientConfig> configs;
    configs.reserve(result.size());
    for (const auto& row : result) {
        configs.push_back(rowToConfig(row));
    }
    return configs;
}

} // namespace darl::storage

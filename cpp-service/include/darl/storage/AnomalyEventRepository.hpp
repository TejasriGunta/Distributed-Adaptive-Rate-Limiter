#pragma once
// Equivalent to AnomalyEventRepository.java -- writes anomaly_events rows.

#include "darl/Models.hpp"
#include "darl/PostgresPool.hpp"

namespace darl::storage {

class AnomalyEventRepository {
public:
    explicit AnomalyEventRepository(PostgresPool& pg) : pg_(pg) {}

    void save(const AnomalyEvent& event);

private:
    PostgresPool& pg_;
};

} // namespace darl::storage

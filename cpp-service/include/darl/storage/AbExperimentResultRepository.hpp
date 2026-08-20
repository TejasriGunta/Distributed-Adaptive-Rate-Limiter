#pragma once
// Equivalent to AbExperimentResultRepository.java -- read/write access to
// ab_experiment_results, including the two native-SQL summary queries used
// by the /api/v1/experiment/results/summary endpoint.

#include "darl/Models.hpp"
#include "darl/PostgresPool.hpp"

#include <vector>

namespace darl::storage {

struct ExperimentSummaryTotals {
    long total = 0;
    double avgDivergencePct = 0.0;
    long divergences = 0;
};

struct ClientSummaryRow {
    std::string clientId;
    long total = 0;
    double avgDivergencePct = 0.0;
    long divergences = 0;
};

class AbExperimentResultRepository {
public:
    explicit AbExperimentResultRepository(PostgresPool& pg) : pg_(pg) {}

    void save(const AbExperimentResult& result);

    // Page of raw rows, newest first.
    std::vector<AbExperimentResult> findByExperimentIdPaged(const std::string& experimentId,
                                                              int page, int size);

    ExperimentSummaryTotals experimentSummary(const std::string& experimentId);

    std::vector<ClientSummaryRow> summaryByClient(const std::string& experimentId);

private:
    PostgresPool& pg_;
};

} // namespace darl::storage

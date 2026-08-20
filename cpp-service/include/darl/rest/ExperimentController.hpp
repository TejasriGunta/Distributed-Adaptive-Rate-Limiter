#pragma once
// Direct port of ABExperimentController.java.
//   GET /api/v1/experiment/results?experimentId=exp-001&page=0&size=50
//   GET /api/v1/experiment/results/summary?experimentId=exp-001

#include "darl/HttpServer.hpp"
#include "darl/storage/AbExperimentResultRepository.hpp"

namespace darl::rest {

void registerExperimentController(web::HttpServer& server,
                                   storage::AbExperimentResultRepository& repo);

} // namespace darl::rest

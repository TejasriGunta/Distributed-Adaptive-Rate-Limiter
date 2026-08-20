#pragma once
// Direct port of BenchmarkController.java.
//   POST /api/v1/benchmark/run?algorithm=GCRA&requests=1000&limit=100&windowSeconds=60&burstSize=200
//   POST /api/v1/benchmark/run-all?requests=1000&limit=100&windowSeconds=60&burstSize=200

#include "darl/BenchmarkService.hpp"
#include "darl/HttpServer.hpp"

namespace darl::rest {

void registerBenchmarkController(web::HttpServer& server, BenchmarkService& service);

} // namespace darl::rest

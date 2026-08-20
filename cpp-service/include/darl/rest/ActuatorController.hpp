#pragma once
// Minimal stand-in for Spring Boot Actuator's /actuator/health and
// /actuator/prometheus endpoints (the only two the original README
// documents as part of the public contract).

#include "darl/HttpServer.hpp"
#include "darl/MetricsRegistry.hpp"
#include "darl/PostgresPool.hpp"
#include "darl/RedisPool.hpp"

namespace darl::rest {

void registerActuatorController(web::HttpServer& server, RedisPool& redis, PostgresPool& pg,
                                 MetricsRegistry& metrics);

} // namespace darl::rest

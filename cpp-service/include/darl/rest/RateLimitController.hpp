#pragma once
// REST API for rate limit checks -- direct port of RateLimitController.java.
//   POST /api/v1/ratelimit/check?clientId=xxx  -> 200 OK | 429 Too Many Requests
//   GET  /api/v1/ratelimit/check?clientId=xxx  -> browser-friendly alias
// Response headers: X-RateLimit-Limit / -Remaining / -Reset / -Algorithm

#include "darl/HttpServer.hpp"
#include "darl/RateLimitService.hpp"

namespace darl::rest {

void registerRateLimitController(web::HttpServer& server, RateLimitService& service);

} // namespace darl::rest

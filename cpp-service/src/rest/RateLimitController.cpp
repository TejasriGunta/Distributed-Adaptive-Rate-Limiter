#include "darl/rest/RateLimitController.hpp"

#include <nlohmann/json.hpp>

namespace darl::rest {

namespace {

web::Response handleCheck(RateLimitService& service, const web::Request& req) {
    auto it = req.query.find("clientId");
    if (it == req.query.end() || it->second.empty()) {
        return web::Response::json(400, R"({"error":"clientId query parameter is required"})");
    }
    const std::string& clientId = it->second;

    RateLimitResult result = service.checkLimit(clientId);

    web::Response resp;
    resp.headers["X-RateLimit-Limit"] = std::to_string(result.limit);
    resp.headers["X-RateLimit-Remaining"] = std::to_string(result.remaining);
    resp.headers["X-RateLimit-Reset"] = std::to_string(result.resetAtEpochSecond);
    resp.headers["X-RateLimit-Algorithm"] = result.algorithm;

    nlohmann::json body;
    if (result.allowed) {
        body = {{"allowed", true},
                {"clientId", clientId},
                {"remaining", result.remaining},
                {"resetAt", result.resetAtEpochSecond},
                {"algorithm", result.algorithm}};
        resp.status = 200;
    } else {
        body = {{"allowed", false},
                {"clientId", clientId},
                {"remaining", 0},
                {"resetAt", result.resetAtEpochSecond},
                {"algorithm", result.algorithm},
                {"message", "Rate limit exceeded"}};
        resp.status = 429;
    }
    resp.body = body.dump();
    return resp;
}

} // namespace

void registerRateLimitController(web::HttpServer& server, RateLimitService& service) {
    server.route("POST", "/api/v1/ratelimit/check",
                 [&service](const web::Request& req) { return handleCheck(service, req); });
    server.route("GET", "/api/v1/ratelimit/check",
                 [&service](const web::Request& req) { return handleCheck(service, req); });
}

} // namespace darl::rest

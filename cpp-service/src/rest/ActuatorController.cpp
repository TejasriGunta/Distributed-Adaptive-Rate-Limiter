#include "darl/rest/ActuatorController.hpp"

#include <nlohmann/json.hpp>

namespace darl::rest {

void registerActuatorController(web::HttpServer& server, RedisPool& redis, PostgresPool& pg,
                                 MetricsRegistry& metrics) {
    server.route("GET", "/actuator/health", [&redis, &pg](const web::Request&) {
        nlohmann::json details;
        std::string overall = "UP";

        try {
            redis.ping();
            details["redis"] = {{"status", "UP"}};
        } catch (const std::exception& e) {
            details["redis"] = {{"status", "DOWN"}, {"error", e.what()}};
            overall = "DOWN";
        }

        try {
            pg.countClientConfigs();
            details["db"] = {{"status", "UP"}};
        } catch (const std::exception& e) {
            details["db"] = {{"status", "DOWN"}, {"error", e.what()}};
            overall = "DOWN";
        }

        nlohmann::json body = {{"status", overall}, {"components", details}};
        return web::Response::json(overall == "UP" ? 200 : 503, body.dump());
    });

    server.route("GET", "/actuator/prometheus", [&metrics](const web::Request&) {
        web::Response resp;
        resp.status = 200;
        resp.contentType = "text/plain; version=0.0.4";
        resp.body = metrics.render();
        return resp;
    });
}

} // namespace darl::rest

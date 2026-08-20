#include "darl/rest/CacheAdminController.hpp"

#include <nlohmann/json.hpp>

namespace darl::rest {

void registerCacheAdminController(web::HttpServer& server, ClientConfigCache& cache) {
    server.route("GET", "/api/v1/admin/cache/status", [&cache](const web::Request&) {
        nlohmann::json body = {{"cachedConfigs", cache.size()},
                                {"message", "Cache refreshes every 60 seconds automatically"}};
        return web::Response::json(200, body.dump());
    });

    server.route("POST", "/api/v1/admin/cache/refresh", [&cache](const web::Request&) {
        size_t before = cache.size();
        cache.warmUp();
        nlohmann::json body = {
            {"before", before}, {"after", cache.size()}, {"message", "Cache refreshed from PostgreSQL"}};
        return web::Response::json(200, body.dump());
    });

    server.route("POST", "/api/v1/admin/cache/evict/:clientId", [&cache](const web::Request& req) {
        std::string clientId = req.pathParams.at("clientId");
        cache.evict(clientId);
        nlohmann::json body = {{"clientId", clientId},
                                {"message", "Evicted -- next request will reload from PostgreSQL"}};
        return web::Response::json(200, body.dump());
    });
}

} // namespace darl::rest

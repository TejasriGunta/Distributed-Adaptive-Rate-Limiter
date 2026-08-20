#pragma once
// Direct port of CacheAdminController.java.
//   GET  /api/v1/admin/cache/status
//   POST /api/v1/admin/cache/refresh
//   POST /api/v1/admin/cache/evict/:clientId

#include "darl/ClientConfigCache.hpp"
#include "darl/HttpServer.hpp"

namespace darl::rest {

void registerCacheAdminController(web::HttpServer& server, ClientConfigCache& cache);

} // namespace darl::rest

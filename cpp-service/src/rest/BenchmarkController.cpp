#include "darl/rest/BenchmarkController.hpp"

#include <nlohmann/json.hpp>

#include <cstdio>

namespace darl::rest {

namespace {

int queryInt(const web::Request& req, const std::string& key, int fallback) {
    auto it = req.query.find(key);
    if (it == req.query.end()) return fallback;
    try {
        return std::stoi(it->second);
    } catch (...) {
        return fallback;
    }
}

nlohmann::json toSummary(const BenchmarkResult& r) {
    char rps[32];
    std::snprintf(rps, sizeof(rps), "%.0f", r.throughputRps);

    nlohmann::json m;
    m["algorithm"] = r.algorithm;
    m["totalRequests"] = r.totalRequests;
    m["allowed"] = r.allowedCount;
    m["rejected"] = r.rejectedCount;
    m["throughputRps"] = std::string(rps);
    m["latency"] = {{"p50_micros", r.p50Micros}, {"p95_micros", r.p95Micros},
                     {"p99_micros", r.p99Micros}, {"max_micros", r.maxMicros},
                     {"min_micros", r.minMicros}, {"avg_micros", r.avgMicros}};
    m["durationMs"] = r.durationMs;
    return m;
}

} // namespace

void registerBenchmarkController(web::HttpServer& server, BenchmarkService& service) {
    server.route("GET", "/api/v1/benchmark/run", [&service](const web::Request& req) {
        int requests = queryInt(req, "requests", 1000);
        int limit = queryInt(req, "limit", 500);
        int window = queryInt(req, "window", 60);
        int burst = queryInt(req, "burst", 500);

        auto results = service.runAll(requests, limit, window, burst);

        nlohmann::json resultsJson = nlohmann::json::array();
        for (const auto& r : results) resultsJson.push_back(toSummary(r));

        nlohmann::json body = {
            {"parameters",
             {{"requests", requests}, {"limit", limit}, {"window", window}, {"burst", burst}}},
            {"results", resultsJson}};
        return web::Response::json(200, body.dump());
    });

    server.route("GET", "/api/v1/benchmark/run/:algorithm", [&service](const web::Request& req) {
        std::string algoStr = req.pathParams.at("algorithm");
        for (auto& c : algoStr) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));

        Algorithm algo;
        try {
            algo = algorithmFromString(algoStr);
        } catch (const std::exception&) {
            return web::Response::json(400, R"({"error":"unknown algorithm"})");
        }

        int requests = queryInt(req, "requests", 1000);
        int limit = queryInt(req, "limit", 500);
        int window = queryInt(req, "window", 60);
        int burst = queryInt(req, "burst", 500);

        BenchmarkResult result = service.run(algo, requests, limit, window, burst);
        return web::Response::json(200, toSummary(result).dump());
    });
}

} // namespace darl::rest

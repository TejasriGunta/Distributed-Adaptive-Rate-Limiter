#include "darl/rest/ExperimentController.hpp"

#include <nlohmann/json.hpp>

#include <cmath>

namespace darl::rest {

namespace {

double round1(double v) { return std::round(v * 10.0) / 10.0; }

} // namespace

void registerExperimentController(web::HttpServer& server,
                                   storage::AbExperimentResultRepository& repo) {
    server.route("GET", "/api/v1/experiment/results", [&repo](const web::Request& req) {
        auto it = req.query.find("experimentId");
        if (it == req.query.end()) {
            return web::Response::json(400, R"({"error":"experimentId query parameter is required"})");
        }
        std::string experimentId = it->second;
        int page = 0, size = 50;
        if (auto p = req.query.find("page"); p != req.query.end()) page = std::stoi(p->second);
        if (auto s = req.query.find("size"); s != req.query.end()) size = std::stoi(s->second);

        auto rows = repo.findByExperimentIdPaged(experimentId, page, size);

        nlohmann::json content = nlohmann::json::array();
        for (const auto& r : rows) {
            content.push_back({{"id", r.id},
                                {"experimentId", r.experimentId},
                                {"clientId", r.clientId},
                                {"recordedAt", r.recordedAt},
                                {"staticLimit", r.staticLimit},
                                {"adaptiveLimit", r.adaptiveLimit},
                                {"divergencePct", r.divergencePct},
                                {"actualRps", r.actualRps},
                                {"decisionStatic", r.decisionStatic},
                                {"decisionAdaptive", r.decisionAdaptive}});
        }
        nlohmann::json body = {{"content", content}, {"page", page}, {"size", size}};
        return web::Response::json(200, body.dump());
    });

    server.route("GET", "/api/v1/experiment/results/summary", [&repo](const web::Request& req) {
        auto it = req.query.find("experimentId");
        if (it == req.query.end()) {
            return web::Response::json(400, R"({"error":"experimentId query parameter is required"})");
        }
        std::string experimentId = it->second;

        auto totals = repo.experimentSummary(experimentId);
        if (totals.total == 0) {
            nlohmann::json body = {{"experimentId", experimentId},
                                    {"totalRecords", 0},
                                    {"message", "No data recorded yet"}};
            return web::Response::json(200, body.dump());
        }

        nlohmann::json perClient = nlohmann::json::array();
        for (const auto& row : repo.summaryByClient(experimentId)) {
            perClient.push_back({{"clientId", row.clientId},
                                  {"total", row.total},
                                  {"avgDivergencePct", round1(row.avgDivergencePct)},
                                  {"divergences", row.divergences}});
        }

        double divergenceRatePct =
            totals.total > 0 ? std::round(totals.divergences * 1000.0 / totals.total) / 10.0 : 0.0;

        nlohmann::json body = {{"experimentId", experimentId},
                                {"totalRecords", totals.total},
                                {"avgDivergencePct", round1(totals.avgDivergencePct)},
                                {"decisionDivergences", totals.divergences},
                                {"divergenceRatePct", divergenceRatePct},
                                {"perClient", perClient}};
        return web::Response::json(200, body.dump());
    });
}

} // namespace darl::rest

#include "darl/AnomalyDetector.hpp"
#include "darl/Logger.hpp"

#include <chrono>
#include <cmath>
#include <sstream>

namespace darl {

namespace {
constexpr const char* kTag = "Anomaly";

std::string fmt1(double v) {
    std::ostringstream ss;
    ss.precision(1);
    ss << std::fixed << v;
    return ss.str();
}
std::string fmt2(double v) {
    std::ostringstream ss;
    ss.precision(2);
    ss << std::fixed << v;
    return ss.str();
}
} // namespace

AnomalyDetector::AnomalyDetector(storage::AuditLogRepository& auditRepo,
                                  storage::AnomalyEventRepository& anomalyRepo,
                                  MetricsService& metrics)
    : auditRepo_(auditRepo), anomalyRepo_(anomalyRepo), metrics_(metrics) {}

AnomalyDetector::~AnomalyDetector() {
    stopping_ = true;
    if (thread_.joinable()) thread_.join();
}

void AnomalyDetector::start() {
    thread_ = std::thread([this] { loop(); });
}

void AnomalyDetector::loop() {
    while (!stopping_) {
        std::this_thread::sleep_for(std::chrono::seconds(10));
        if (stopping_) break;
        try {
            detect();
        } catch (const std::exception& e) {
            DARL_LOG_WARN(kTag, std::string("detect() failed: ") + e.what());
        }
    }
}

void AnomalyDetector::detect() {
    auto counts = auditRepo_.countByClientSince(60);
    for (const auto& [clientId, count] : counts) {
        double currentRps = static_cast<double>(count) / 60.0;
        processClient(clientId, currentRps);
    }
}

void AnomalyDetector::processClient(const std::string& clientId, double currentRps) {
    std::deque<double> historySnapshot;
    {
        std::lock_guard<std::mutex> lock(historyMutex_);
        auto& history = rpsHistory_[clientId];
        history.push_back(currentRps);
        if (history.size() > kHistorySize) history.pop_front();
        historySnapshot = history;
    }

    if (historySnapshot.size() < kMinHistoryForDetection) return;

    double m = mean(historySnapshot);
    double sd = stddev(historySnapshot, m);
    if (sd < 0.5) return; // traffic too steady for meaningful Z-scores

    double zScore = (currentRps - m) / sd;
    if (zScore > kZScoreThreshold) {
        metrics_.recordAnomalyEvent(clientId);
        DARL_LOG_WARN(kTag, "clientId=" + clientId + " z=" + fmt2(zScore) +
                                 " rps=" + fmt1(currentRps) + " mean=" + fmt1(m) +
                                 " stddev=" + fmt1(sd));
        persistAnomaly(clientId, zScore, currentRps, m, sd);
    }
}

void AnomalyDetector::persistAnomaly(const std::string& clientId, double zScore,
                                      double rpsAtSpike, double rollingMean,
                                      double rollingStddev) {
    try {
        AnomalyEvent event;
        event.clientId = clientId;
        event.zScore = zScore;
        event.rpsAtSpike = rpsAtSpike;
        event.rollingMean = rollingMean;
        event.rollingStddev = rollingStddev;
        event.actionTaken = "ALERTED";
        anomalyRepo_.save(event);
    } catch (const std::exception& e) {
        DARL_LOG_WARN(kTag, "failed to persist event for " + clientId + ": " + e.what());
    }
}

double AnomalyDetector::mean(const std::deque<double>& values) {
    double sum = 0;
    for (double v : values) sum += v;
    return sum / static_cast<double>(values.size());
}

double AnomalyDetector::stddev(const std::deque<double>& values, double m) {
    double sumSq = 0;
    for (double v : values) sumSq += (v - m) * (v - m);
    return std::sqrt(sumSq / static_cast<double>(values.size()));
}

} // namespace darl

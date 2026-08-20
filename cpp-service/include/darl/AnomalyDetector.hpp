#pragma once
// Detects traffic spike anomalies using a Z-score test on rolling RPS --
// direct port of AnomalyDetector.java. Runs on its own background thread
// (fixedDelay 10s in the original @Scheduled method), never on the HTTP
// request path.

#include "darl/MetricsService.hpp"
#include "darl/storage/AnomalyEventRepository.hpp"
#include "darl/storage/AuditLogRepository.hpp"

#include <atomic>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>

namespace darl {

class AnomalyDetector {
public:
    AnomalyDetector(storage::AuditLogRepository& auditRepo,
                     storage::AnomalyEventRepository& anomalyRepo, MetricsService& metrics);
    ~AnomalyDetector();

    void start();

private:
    void loop();
    void detect();
    void processClient(const std::string& clientId, double currentRps);
    void persistAnomaly(const std::string& clientId, double zScore, double rpsAtSpike,
                         double rollingMean, double rollingStddev);

    static double mean(const std::deque<double>& values);
    static double stddev(const std::deque<double>& values, double mean);

    storage::AuditLogRepository& auditRepo_;
    storage::AnomalyEventRepository& anomalyRepo_;
    MetricsService& metrics_;

    std::mutex historyMutex_;
    std::unordered_map<std::string, std::deque<double>> rpsHistory_;

    std::thread thread_;
    std::atomic<bool> stopping_{false};

    static constexpr double kZScoreThreshold = 3.0;
    static constexpr size_t kHistorySize = 30;
    static constexpr size_t kMinHistoryForDetection = 5;
};

} // namespace darl

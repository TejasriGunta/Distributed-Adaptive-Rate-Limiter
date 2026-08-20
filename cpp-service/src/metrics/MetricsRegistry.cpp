#include "darl/MetricsRegistry.hpp"

#include <algorithm>
#include <sstream>

namespace darl {

namespace {
// Bucket boundaries in seconds -- covers microsecond rate-limit checks
// up to a generous multi-second tail.
const std::vector<double> kBucketBounds = {
    0.0001, 0.0005, 0.001, 0.005, 0.01, 0.025, 0.05, 0.1, 0.25, 0.5, 1.0, 5.0};

std::string formatDouble(double v) {
    std::ostringstream ss;
    ss << v;
    return ss.str();
}
} // namespace

std::string MetricsRegistry::labelKey(const Labels& labels) {
    std::string key;
    for (const auto& [k, v] : labels) {
        key += k;
        key += '=';
        key += v;
        key += '\x1f'; // unit separator, never appears in label values
    }
    return key;
}

std::string MetricsRegistry::renderLabels(const Labels& labels) {
    if (labels.empty()) return "";
    std::string out = "{";
    for (size_t i = 0; i < labels.size(); ++i) {
        if (i > 0) out += ",";
        out += labels[i].first + "=\"" + labels[i].second + "\"";
    }
    out += "}";
    return out;
}

void MetricsRegistry::incrementCounter(const std::string& name, const Labels& labels, double delta) {
    std::lock_guard<std::mutex> lock(mutex_);
    std::string key = labelKey(labels);
    auto& byLabel = counters_[name];
    if (byLabel.find(key) == byLabel.end()) {
        labelOrder_[name].push_back(labels);
    }
    byLabel[key] += delta;
}

void MetricsRegistry::setGauge(const std::string& name, const Labels& labels, double value) {
    std::lock_guard<std::mutex> lock(mutex_);
    std::string key = labelKey(labels);
    auto& byLabel = gauges_[name];
    if (byLabel.find(key) == byLabel.end()) {
        labelOrder_[name].push_back(labels);
    }
    byLabel[key] = value;
}

void MetricsRegistry::observeHistogram(const std::string& name, const Labels& labels,
                                        double valueSeconds) {
    std::lock_guard<std::mutex> lock(mutex_);
    std::string key = labelKey(labels);
    auto& byLabel = histograms_[name];
    auto it = byLabel.find(key);
    if (it == byLabel.end()) {
        labelOrder_[name].push_back(labels);
        Histogram h;
        h.bucketCounts.assign(kBucketBounds.size(), 0.0);
        it = byLabel.emplace(key, std::move(h)).first;
    }
    Histogram& h = it->second;
    for (size_t i = 0; i < kBucketBounds.size(); ++i) {
        if (valueSeconds <= kBucketBounds[i]) h.bucketCounts[i] += 1;
    }
    h.sum += valueSeconds;
    h.count += 1;
}

std::string MetricsRegistry::render() const {
    std::lock_guard<std::mutex> lock(mutex_);
    std::ostringstream out;

    for (const auto& [name, byLabel] : counters_) {
        out << "# TYPE " << name << " counter\n";
        for (const auto& labels : labelOrder_.at(name)) {
            std::string key = labelKey(labels);
            out << name << renderLabels(labels) << " " << formatDouble(byLabel.at(key)) << "\n";
        }
    }

    for (const auto& [name, byLabel] : gauges_) {
        out << "# TYPE " << name << " gauge\n";
        for (const auto& labels : labelOrder_.at(name)) {
            std::string key = labelKey(labels);
            out << name << renderLabels(labels) << " " << formatDouble(byLabel.at(key)) << "\n";
        }
    }

    for (const auto& [name, byLabel] : histograms_) {
        out << "# TYPE " << name << " histogram\n";
        for (const auto& labels : labelOrder_.at(name)) {
            std::string key = labelKey(labels);
            const Histogram& h = byLabel.at(key);

            for (size_t i = 0; i < kBucketBounds.size(); ++i) {
                Labels bucketLabels = labels;
                bucketLabels.emplace_back("le", formatDouble(kBucketBounds[i]));
                out << name << "_bucket" << renderLabels(bucketLabels) << " "
                    << formatDouble(h.bucketCounts[i]) << "\n";
            }
            Labels infLabels = labels;
            infLabels.emplace_back("le", "+Inf");
            out << name << "_bucket" << renderLabels(infLabels) << " "
                << formatDouble(static_cast<double>(h.count)) << "\n";
            out << name << "_sum" << renderLabels(labels) << " " << formatDouble(h.sum) << "\n";
            out << name << "_count" << renderLabels(labels) << " " << h.count << "\n";
        }
    }

    return out.str();
}

} // namespace darl

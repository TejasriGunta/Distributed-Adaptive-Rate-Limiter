#pragma once
// Minimal leveled console logger.
// Mirrors the original logback console pattern:
//   %d{HH:mm:ss.SSS} [%thread] %-5level %logger{36} - %msg%n
// and is swapped for JSON output when DARL_LOG_JSON=1 is set, matching the
// prod-profile logstash encoder in the original logback-spring.xml.

#include <chrono>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>

namespace darl {

enum class LogLevel { DEBUG, INFO, WARN, ERROR };

class Logger {
public:
    static Logger& instance() {
        static Logger logger;
        return logger;
    }

    void log(LogLevel level, const std::string& tag, const std::string& msg) const {
        if (level == LogLevel::DEBUG && !debugEnabled_) return;

        auto now = std::chrono::system_clock::now();
        auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                      now.time_since_epoch()) % 1000;
        std::time_t t = std::chrono::system_clock::to_time_t(now);
        std::tm tmBuf{};
#if defined(_WIN32)
        localtime_s(&tmBuf, &t);
#else
        localtime_r(&t, &tmBuf);
#endif
        std::ostringstream out;

        if (jsonMode_) {
            out << "{\"timestamp\":\"" << std::put_time(&tmBuf, "%Y-%m-%dT%H:%M:%S")
                << '.' << std::setfill('0') << std::setw(3) << ms.count()
                << "\",\"level\":\"" << levelName(level)
                << "\",\"logger\":\"" << tag
                << "\",\"thread\":\"" << std::this_thread::get_id()
                << "\",\"message\":\"" << escapeJson(msg) << "\"}";
        } else {
            out << std::put_time(&tmBuf, "%H:%M:%S") << '.'
                << std::setfill('0') << std::setw(3) << ms.count()
                << " [" << std::this_thread::get_id() << "] "
                << std::left << std::setfill(' ') << std::setw(5) << levelName(level)
                << " " << tag << " - " << msg;
        }

        std::lock_guard<std::mutex> lock(mutex_);
        if (level == LogLevel::ERROR || level == LogLevel::WARN) {
            std::cerr << out.str() << std::endl;
        } else {
            std::cout << out.str() << std::endl;
        }
    }

private:
    Logger() {
        const char* debugEnv = std::getenv("DARL_LOG_DEBUG");
        debugEnabled_ = debugEnv != nullptr && std::string(debugEnv) == "1";
        const char* jsonEnv = std::getenv("DARL_LOG_JSON");
        jsonMode_ = jsonEnv != nullptr && std::string(jsonEnv) == "1";
    }

    static const char* levelName(LogLevel level) {
        switch (level) {
            case LogLevel::DEBUG: return "DEBUG";
            case LogLevel::INFO:  return "INFO";
            case LogLevel::WARN:  return "WARN";
            case LogLevel::ERROR: return "ERROR";
        }
        return "?";
    }

    static std::string escapeJson(const std::string& in) {
        std::string out;
        out.reserve(in.size());
        for (char c : in) {
            if (c == '"' || c == '\\') out += '\\';
            out += c;
        }
        return out;
    }

    mutable std::mutex mutex_;
    bool debugEnabled_ = false;
    bool jsonMode_ = false;
};

} // namespace darl

#define DARL_LOG_DEBUG(tag, msg) ::darl::Logger::instance().log(::darl::LogLevel::DEBUG, tag, msg)
#define DARL_LOG_INFO(tag, msg)  ::darl::Logger::instance().log(::darl::LogLevel::INFO,  tag, msg)
#define DARL_LOG_WARN(tag, msg)  ::darl::Logger::instance().log(::darl::LogLevel::WARN,  tag, msg)
#define DARL_LOG_ERROR(tag, msg) ::darl::Logger::instance().log(::darl::LogLevel::ERROR, tag, msg)

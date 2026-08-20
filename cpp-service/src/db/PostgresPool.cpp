#include "darl/PostgresPool.hpp"
#include "darl/Logger.hpp"

#include <pqxx/pqxx>

namespace darl {

namespace {
constexpr const char* kTag = "PostgresPool";

std::string buildConnString(const std::string& host, int port, const std::string& database,
                             const std::string& user, const std::string& password) {
    return "host=" + host + " port=" + std::to_string(port) + " dbname=" + database +
           " user=" + user + " password=" + password + " connect_timeout=5";
}
} // namespace

PostgresPool::PostgresPool(const std::string& host, int port, const std::string& database,
                            const std::string& user, const std::string& password, size_t poolSize)
    : connString_(buildConnString(host, port, database, user, password)), poolSize_(poolSize) {
    for (size_t i = 0; i < poolSize_; ++i) {
        idle_.push(connect());
    }
    DARL_LOG_INFO(kTag, "connected pool of " + std::to_string(poolSize_) +
                             " connections to " + host + ":" + std::to_string(port) + "/" + database);
}

PostgresPool::~PostgresPool() {
    std::lock_guard<std::mutex> lock(mutex_);
    while (!idle_.empty()) {
        delete idle_.front();
        idle_.pop();
    }
}

pqxx::connection* PostgresPool::connect() const {
    return new pqxx::connection(connString_);
}

pqxx::connection* PostgresPool::acquireRaw() {
    std::unique_lock<std::mutex> lock(mutex_);
    cv_.wait(lock, [this] { return !idle_.empty(); });
    pqxx::connection* c = idle_.front();
    idle_.pop();
    return c;
}

void PostgresPool::release(pqxx::connection* c) {
    std::lock_guard<std::mutex> lock(mutex_);
    idle_.push(c);
    cv_.notify_one();
}

PostgresPool::Lease::Lease(PostgresPool& pool) : pool_(pool), conn_(pool.acquireRaw()) {}
PostgresPool::Lease::~Lease() { pool_.release(conn_); }

long PostgresPool::countClientConfigs() {
    auto lease = acquire();
    pqxx::work tx(lease.conn());
    auto row = tx.exec1("SELECT COUNT(*) FROM client_configs");
    tx.commit();
    return row[0].as<long>();
}

} // namespace darl

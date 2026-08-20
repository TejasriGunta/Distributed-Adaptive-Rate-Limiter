#pragma once
// libpqxx connection pool -- the C++ equivalent of the HikariCP pool
// configured in application.yml (darl-pg-pool, 25 max / 5 min idle).
// Repositories (storage/, audit/, anomaly/, shadow/) borrow a connection
// via acquire(), run their SQL, and let the Lease return it on scope exit.

#include <condition_variable>
#include <memory>
#include <mutex>
#include <queue>
#include <string>

// pqxx::connection is a type alias (using connection = basic_connection_base<...>),
// not a class -- it cannot be usefully forward-declared, so every translation
// unit that touches PostgresPool needs the real header.
#include <pqxx/pqxx>

namespace darl {

class PostgresPool {
public:
    PostgresPool(const std::string& host, int port, const std::string& database,
                 const std::string& user, const std::string& password, size_t poolSize = 10);
    ~PostgresPool();

    PostgresPool(const PostgresPool&) = delete;
    PostgresPool& operator=(const PostgresPool&) = delete;

    class Lease {
    public:
        explicit Lease(PostgresPool& pool);
        ~Lease();
        Lease(const Lease&) = delete;
        pqxx::connection& conn() { return *conn_; }

    private:
        PostgresPool& pool_;
        pqxx::connection* conn_;
    };

    Lease acquire() { return Lease(*this); }

    // Used by StartupValidator: SELECT COUNT(*) FROM client_configs
    long countClientConfigs();

private:
    pqxx::connection* acquireRaw();
    void release(pqxx::connection* c);
    pqxx::connection* connect() const;

    std::string connString_;
    size_t poolSize_;
    std::queue<pqxx::connection*> idle_;
    std::mutex mutex_;
    std::condition_variable cv_;
};

} // namespace darl

#include "darl/MigrationRunner.hpp"
#include "darl/Logger.hpp"

// Standard headers first: Debian's libpqxx 6.4 pulls in libpq C headers
// that, included ahead of <fstream>/<filesystem>, corrupt libstdc++'s
// internal macros (observed as bogus "basic_ifstream is not a class
// template" errors deep in <bits/fstream.tcc>). Including them first
// means their header guards are already closed by the time pqxx/pqxx is
// processed, so the later (re-)includes inside pqxx are no-ops.
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <vector>

#include <pqxx/pqxx>

namespace darl {

namespace {
constexpr const char* kTag = "MigrationRunner";
namespace fs = std::filesystem;

std::string readFile(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}
} // namespace

void MigrationRunner::run(PostgresPool& pool, const std::string& migrationsDir) {
    auto lease = pool.acquire();
    pqxx::connection& conn = lease.conn();

    {
        pqxx::work tx(conn);
        tx.exec0(
            "CREATE TABLE IF NOT EXISTS schema_migrations ("
            "  version TEXT PRIMARY KEY,"
            "  applied_at TIMESTAMPTZ NOT NULL DEFAULT NOW()"
            ")");
        tx.commit();
    }

    std::vector<fs::path> files;
    if (fs::exists(migrationsDir)) {
        for (const auto& entry : fs::directory_iterator(migrationsDir)) {
            if (entry.is_regular_file() && entry.path().extension() == ".sql") {
                files.push_back(entry.path());
            }
        }
    }
    std::sort(files.begin(), files.end());

    if (files.empty()) {
        DARL_LOG_WARN(kTag, "no .sql files found in " + migrationsDir);
        return;
    }

    for (const auto& file : files) {
        std::string version = file.filename().string();

        pqxx::work checkTx(conn);
        auto already = checkTx.exec("SELECT 1 FROM schema_migrations WHERE version = " +
                                     checkTx.quote(version));
        checkTx.commit();
        if (!already.empty()) {
            continue;
        }

        std::string sql = readFile(file);
        DARL_LOG_INFO(kTag, "applying migration " + version);

        pqxx::work tx(conn);
        tx.exec0(sql);
        tx.exec0("INSERT INTO schema_migrations (version) VALUES (" + tx.quote(version) + ")");
        tx.commit();
    }

    DARL_LOG_INFO(kTag, "migrations up to date (" + std::to_string(files.size()) + " files checked)");
}

} // namespace darl

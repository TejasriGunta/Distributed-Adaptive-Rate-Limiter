#pragma once
// Dependency-free stand-in for Flyway: applies every V*__*.sql file found
// in migrationsDir, in filename order, that isn't already recorded in
// schema_migrations. Mirrors the original project's
// classpath:db/migration convention (see README "Project Structure").

#include "darl/PostgresPool.hpp"
#include <string>

namespace darl {

class MigrationRunner {
public:
    static void run(PostgresPool& pool, const std::string& migrationsDir);
};

} // namespace darl

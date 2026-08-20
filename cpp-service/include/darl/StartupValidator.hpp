#pragma once
// Direct port of StartupValidator.java -- pings Redis and Postgres on
// boot and logs the same "=== All storage backends healthy. Ready. ==="
// banner the original README's Quick Start expects to see.

#include "darl/PostgresPool.hpp"
#include "darl/RedisPool.hpp"
#include "darl/storage/ClientConfigRepository.hpp"

namespace darl {

class StartupValidator {
public:
    static void run(RedisPool& redis, PostgresPool& pg, storage::ClientConfigRepository& repo);
};

} // namespace darl

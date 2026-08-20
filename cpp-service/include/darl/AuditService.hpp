#pragma once
// Writes rate limit decisions to PostgreSQL asynchronously -- equivalent
// to AuditService.java. record() returns immediately; the actual INSERT
// runs on the shared audit ThreadPool.

#include "darl/Models.hpp"
#include "darl/ThreadPool.hpp"
#include "darl/storage/AuditLogRepository.hpp"

#include <string>

namespace darl {

class AuditService {
public:
    AuditService(storage::AuditLogRepository& repo, ThreadPool& executor)
        : repo_(repo), executor_(executor) {}

    void record(const std::string& clientId, const RateLimitResult& result);

private:
    storage::AuditLogRepository& repo_;
    ThreadPool& executor_;
};

} // namespace darl

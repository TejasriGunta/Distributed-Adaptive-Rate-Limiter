#pragma once
// Maps client_configs rows to/from ClientConfig. Equivalent to
// ClientConfigRepository.java (Spring Data JPA interface).

#include "darl/Models.hpp"
#include "darl/PostgresPool.hpp"

#include <optional>
#include <vector>

namespace darl::storage {

class ClientConfigRepository {
public:
    explicit ClientConfigRepository(PostgresPool& pg) : pg_(pg) {}

    std::optional<ClientConfig> findByClientId(const std::string& clientId);

    // Used on startup to pre-warm the in-memory cache.
    std::vector<ClientConfig> findAllByActiveTrue();

private:
    PostgresPool& pg_;
};

} // namespace darl::storage

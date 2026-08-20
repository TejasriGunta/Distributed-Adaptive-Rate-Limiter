#pragma once
// gRPC endpoint for rate limit checks -- direct port of
// GrpcRateLimitService.java. Runs on the port configured by
// server.grpc_port (default 9091); the REST API continues to run
// alongside on http_port -- both share the same RateLimitService and
// therefore the same Redis counters.
//
// Compiled only when DARL_WITH_GRPC is enabled (see CMakeLists.txt);
// generated from proto/ratelimit.proto, identical wire contract to the
// original Java service, so any existing grpcurl invocation still works:
//   grpcurl -plaintext -d '{"client_id":"client-1"}' \
//       localhost:9091 darl.ratelimit.RateLimitService/CheckLimit

#include "darl/RateLimitService.hpp"

#include <memory>
#include <string>

namespace darl::grpcsvc {

// Blocks the calling thread running the gRPC server until shut down
// externally (call from its own std::thread in main.cpp).
void runGrpcServer(const std::string& bindAddress, RateLimitService& service);

} // namespace darl::grpcsvc

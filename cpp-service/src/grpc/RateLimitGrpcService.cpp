#include "darl/grpc/RateLimitGrpcService.hpp"
#include "darl/Logger.hpp"

#include "ratelimit.grpc.pb.h"

#include <grpcpp/grpcpp.h>

namespace darl::grpcsvc {

namespace {
constexpr const char* kTag = "gRPC";

class RateLimitServiceImpl final : public darl::ratelimit::RateLimitService::Service {
public:
    explicit RateLimitServiceImpl(RateLimitService& service) : service_(service) {}

    grpc::Status CheckLimit(grpc::ServerContext* /*context*/,
                             const darl::ratelimit::CheckLimitRequest* request,
                             darl::ratelimit::CheckLimitResponse* response) override {
        const std::string& clientId = request->client_id();
        if (clientId.empty()) {
            return grpc::Status(grpc::StatusCode::INVALID_ARGUMENT, "client_id must not be blank");
        }

        try {
            RateLimitResult result = service_.checkLimit(clientId);

            response->set_allowed(result.allowed);
            response->set_client_id(clientId);
            response->set_limit(result.limit);
            response->set_remaining(result.remaining);
            response->set_reset_at_epoch_second(result.resetAtEpochSecond);
            response->set_algorithm(result.algorithm);
            response->set_message(result.allowed ? "OK" : "Rate limit exceeded");

            DARL_LOG_DEBUG(kTag, "checkLimit clientId=" + clientId +
                                      " allowed=" + (result.allowed ? "true" : "false"));
            return grpc::Status::OK;
        } catch (const std::exception& e) {
            DARL_LOG_ERROR(kTag, "unexpected error for clientId=" + clientId + ": " + e.what());
            return grpc::Status(grpc::StatusCode::INTERNAL, "Internal server error");
        }
    }

private:
    RateLimitService& service_;
};

} // namespace

void runGrpcServer(const std::string& bindAddress, RateLimitService& service) {
    RateLimitServiceImpl impl(service);

    grpc::ServerBuilder builder;
    builder.AddListeningPort(bindAddress, grpc::InsecureServerCredentials());
    builder.RegisterService(&impl);

    std::unique_ptr<grpc::Server> server(builder.BuildAndStart());
    DARL_LOG_INFO(kTag, "listening on " + bindAddress);
    server->Wait();
}

} // namespace darl::grpcsvc

#pragma once
// Minimal multi-threaded HTTP/1.1 server -- replaces Spring MVC's
// embedded Tomcat for the REST layer (RateLimitController,
// BenchmarkController, CacheAdminController, and actuator endpoints).
//
// Deliberately simple: one worker-pool thread per connection, no
// keep-alive (every response closes the connection, like the original
// project's stateless per-request checks), route templates support a
// single ":param" style path segment (e.g. "/api/v1/admin/cache/evict/:id").

#include "darl/ThreadPool.hpp"

#ifdef _WIN32
#include <winsock2.h>
#ifdef ERROR
#undef ERROR
#endif
#endif

#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace darl::web {

#ifdef _WIN32
using SocketHandle = SOCKET;
#else
using SocketHandle = int;
#endif

struct Request {
    std::string method;
    std::string path;
    std::map<std::string, std::string> query;
    std::map<std::string, std::string> pathParams;
    std::string body;
};

struct Response {
    int status = 200;
    std::string contentType = "application/json";
    std::string body;
    std::map<std::string, std::string> headers;

    static Response json(int status, std::string body) {
        Response r;
        r.status = status;
        r.body = std::move(body);
        return r;
    }
};

using Handler = std::function<Response(const Request&)>;

class HttpServer {
public:
    explicit HttpServer(size_t workerThreads = 32);
    ~HttpServer();

    void route(const std::string& method, const std::string& pathTemplate, Handler handler);

    // Blocks the calling thread accepting connections until stop() is called
    // from another thread.
    void listen(int port);
    void stop();

private:
    struct Route {
        std::string method;
        std::vector<std::string> segments; // path template split on '/'
        Handler handler;
    };

    void handleConnection(SocketHandle clientFd);
    Response dispatch(Request& req);
    static bool matchRoute(const Route& route, const std::string& method,
                            const std::vector<std::string>& pathSegments,
                            std::map<std::string, std::string>& outParams);

    std::vector<Route> routes_;
    std::unique_ptr<ThreadPool> pool_;
        SocketHandle listenFd_ =
    #ifdef _WIN32
        INVALID_SOCKET;
    #else
        -1;
    #endif
    bool stopping_ = false;
};

} // namespace darl::web

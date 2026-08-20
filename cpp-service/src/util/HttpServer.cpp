#include "darl/HttpServer.hpp"
#include "darl/Logger.hpp"

#ifdef _WIN32
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

#include <cstring>
#include <sstream>

namespace darl::web {

namespace {
constexpr const char* kTag = "HttpServer";

void closeSocket(SocketHandle socket) {
#ifdef _WIN32
    closesocket(socket);
#else
    close(socket);
#endif
}

std::vector<std::string> splitPath(const std::string& path) {
    std::vector<std::string> segments;
    std::string current;
    for (char c : path) {
        if (c == '/') {
            if (!current.empty()) segments.push_back(current);
            current.clear();
        } else {
            current += c;
        }
    }
    if (!current.empty()) segments.push_back(current);
    return segments;
}

std::string urlDecode(const std::string& in) {
    std::string out;
    out.reserve(in.size());
    for (size_t i = 0; i < in.size(); ++i) {
        if (in[i] == '%' && i + 2 < in.size()) {
            std::string hex = in.substr(i + 1, 2);
            out += static_cast<char>(std::strtol(hex.c_str(), nullptr, 16));
            i += 2;
        } else if (in[i] == '+') {
            out += ' ';
        } else {
            out += in[i];
        }
    }
    return out;
}

std::map<std::string, std::string> parseQuery(const std::string& query) {
    std::map<std::string, std::string> result;
    std::istringstream ss(query);
    std::string pair;
    while (std::getline(ss, pair, '&')) {
        auto eq = pair.find('=');
        if (eq == std::string::npos) {
            result[urlDecode(pair)] = "";
        } else {
            result[urlDecode(pair.substr(0, eq))] = urlDecode(pair.substr(eq + 1));
        }
    }
    return result;
}

std::string statusText(int status) {
    switch (status) {
        case 200: return "OK";
        case 400: return "Bad Request";
        case 404: return "Not Found";
        case 429: return "Too Many Requests";
        case 500: return "Internal Server Error";
        case 503: return "Service Unavailable";
        default: return "Unknown";
    }
}
} // namespace

HttpServer::HttpServer(size_t workerThreads)
    : pool_(std::make_unique<ThreadPool>(workerThreads, "http-worker")) {}

HttpServer::~HttpServer() { stop(); }

void HttpServer::route(const std::string& method, const std::string& pathTemplate, Handler handler) {
    Route r;
    r.method = method;
    r.segments = splitPath(pathTemplate);
    r.handler = std::move(handler);
    routes_.push_back(std::move(r));
}

bool HttpServer::matchRoute(const Route& route, const std::string& method,
                             const std::vector<std::string>& pathSegments,
                             std::map<std::string, std::string>& outParams) {
    if (route.method != method) return false;
    if (route.segments.size() != pathSegments.size()) return false;
    for (size_t i = 0; i < route.segments.size(); ++i) {
        const std::string& seg = route.segments[i];
        if (!seg.empty() && seg[0] == ':') {
            outParams[seg.substr(1)] = pathSegments[i];
        } else if (seg != pathSegments[i]) {
            return false;
        }
    }
    return true;
}

Response HttpServer::dispatch(Request& req) {
    auto pathSegments = splitPath(req.path);
    for (const auto& route : routes_) {
        std::map<std::string, std::string> params;
        if (matchRoute(route, req.method, pathSegments, params)) {
            req.pathParams = params;
            try {
                return route.handler(req);
            } catch (const std::exception& e) {
                DARL_LOG_ERROR(kTag, std::string("handler error: ") + e.what());
                return Response::json(500, std::string("{\"error\":\"") + e.what() + "\"}");
            }
        }
    }
    return Response::json(404, "{\"error\":\"not found\"}");
}

void HttpServer::listen(int port) {
#ifdef _WIN32
    WSADATA wsaData{};
    if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0) {
        throw std::runtime_error("WSAStartup() failed");
    }
#endif
    listenFd_ = ::socket(AF_INET, SOCK_STREAM, 0);
#ifdef _WIN32
    if (listenFd_ == INVALID_SOCKET) throw std::runtime_error("socket() failed");
#else
    if (listenFd_ < 0) throw std::runtime_error("socket() failed");
#endif

    int opt = 1;
#ifdef _WIN32
    setsockopt(listenFd_, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&opt), sizeof(opt));
#else
    setsockopt(listenFd_, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));
#endif

    struct sockaddr_in addr {};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = INADDR_ANY;
    addr.sin_port = htons(static_cast<uint16_t>(port));

    if (bind(listenFd_, reinterpret_cast<struct sockaddr*>(&addr), sizeof(addr)) < 0) {
        throw std::runtime_error("bind() failed on port " + std::to_string(port));
    }
    if (::listen(listenFd_, 128) < 0) {
        throw std::runtime_error("listen() failed on port " + std::to_string(port));
    }

    DARL_LOG_INFO(kTag, "listening on :" + std::to_string(port));

    while (!stopping_) {
        struct sockaddr_in clientAddr {};
        socklen_t clientLen = sizeof(clientAddr);
    #ifdef _WIN32
        SocketHandle clientFd = accept(listenFd_, reinterpret_cast<struct sockaddr*>(&clientAddr), &clientLen);
        if (clientFd == INVALID_SOCKET) {
    #else
        SocketHandle clientFd = accept(listenFd_, reinterpret_cast<struct sockaddr*>(&clientAddr), &clientLen);
        if (clientFd < 0) {
    #endif
            if (stopping_) break;
            continue;
        }
        pool_->submit([this, clientFd] { handleConnection(clientFd); });
    }
}

void HttpServer::stop() {
    if (stopping_) return;
    stopping_ = true;
#ifdef _WIN32
    if (listenFd_ != INVALID_SOCKET) {
        ::shutdown(listenFd_, SD_BOTH);
        closeSocket(listenFd_);
        listenFd_ = INVALID_SOCKET;
    }
#else
    if (listenFd_ >= 0) {
        ::shutdown(listenFd_, SHUT_RDWR);
        closeSocket(listenFd_);
        listenFd_ = -1;
    }
#endif
}

void HttpServer::handleConnection(SocketHandle clientFd) {
    std::string buffer;
    char chunk[4096];

    // Read until we have the full header block.
    size_t headerEnd = std::string::npos;
    while (headerEnd == std::string::npos) {
        int n = recv(clientFd, chunk, sizeof(chunk), 0);
        if (n <= 0) {
            closeSocket(clientFd);
            return;
        }
        buffer.append(chunk, static_cast<size_t>(n));
        headerEnd = buffer.find("\r\n\r\n");
        if (buffer.size() > 1 << 20) { // 1MB header guard
            closeSocket(clientFd);
            return;
        }
    }

    std::string headerBlock = buffer.substr(0, headerEnd);
    std::string bodySoFar = buffer.substr(headerEnd + 4);

    std::istringstream headerStream(headerBlock);
    std::string requestLine;
    std::getline(headerStream, requestLine);
    if (!requestLine.empty() && requestLine.back() == '\r') requestLine.pop_back();

    std::istringstream lineStream(requestLine);
    std::string method, target, version;
    lineStream >> method >> target >> version;

    long contentLength = 0;
    std::string headerLine;
    while (std::getline(headerStream, headerLine)) {
        if (!headerLine.empty() && headerLine.back() == '\r') headerLine.pop_back();
        auto colon = headerLine.find(':');
        if (colon == std::string::npos) continue;
        std::string key = headerLine.substr(0, colon);
        std::string value = headerLine.substr(colon + 1);
        while (!value.empty() && value.front() == ' ') value.erase(value.begin());
        if (key == "Content-Length" || key == "content-length") {
            contentLength = std::atol(value.c_str());
        }
    }

    while (static_cast<long>(bodySoFar.size()) < contentLength) {
        int n = recv(clientFd, chunk, sizeof(chunk), 0);
        if (n <= 0) break;
        bodySoFar.append(chunk, static_cast<size_t>(n));
    }

    Request req;
    req.method = method;
    auto qPos = target.find('?');
    if (qPos == std::string::npos) {
        req.path = target;
    } else {
        req.path = target.substr(0, qPos);
        req.query = parseQuery(target.substr(qPos + 1));
    }
    req.body = bodySoFar.substr(0, static_cast<size_t>(contentLength));

    Response resp = dispatch(req);

    std::ostringstream out;
    out << "HTTP/1.1 " << resp.status << " " << statusText(resp.status) << "\r\n";
    out << "Content-Type: " << resp.contentType << "\r\n";
    out << "Content-Length: " << resp.body.size() << "\r\n";
    for (const auto& [k, v] : resp.headers) {
        out << k << ": " << v << "\r\n";
    }
    out << "Connection: close\r\n\r\n";
    out << resp.body;

    std::string outStr = out.str();
    size_t sent = 0;
    while (sent < outStr.size()) {
        int n = send(clientFd, outStr.data() + sent, static_cast<int>(outStr.size() - sent), 0);
        if (n <= 0) break;
        sent += static_cast<size_t>(n);
    }
    closeSocket(clientFd);
}

} // namespace darl::web

#include "darl/HttpClient.hpp"

#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <netdb.h>
#include <sys/socket.h>
#include <unistd.h>

#include <sstream>

namespace darl {

namespace {

struct ParsedUrl {
    std::string host;
    std::string port;
    std::string path;
};

ParsedUrl parseUrl(const std::string& url) {
    ParsedUrl result;
    std::string rest = url;
    const std::string prefix = "http://";
    if (rest.rfind(prefix, 0) == 0) {
        rest = rest.substr(prefix.size());
    }
    auto slashPos = rest.find('/');
    std::string hostPort = slashPos == std::string::npos ? rest : rest.substr(0, slashPos);
    result.path = slashPos == std::string::npos ? "/" : rest.substr(slashPos);

    auto colonPos = hostPort.find(':');
    if (colonPos == std::string::npos) {
        result.host = hostPort;
        result.port = "80";
    } else {
        result.host = hostPort.substr(0, colonPos);
        result.port = hostPort.substr(colonPos + 1);
    }
    return result;
}

int connectWithTimeout(const std::string& host, const std::string& port, int timeoutMs) {
    struct addrinfo hints {};
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;

    struct addrinfo* addrList = nullptr;
    if (getaddrinfo(host.c_str(), port.c_str(), &hints, &addrList) != 0 || addrList == nullptr) {
        throw HttpError("DNS resolution failed for " + host);
    }

    int sock = -1;
    for (auto* p = addrList; p != nullptr; p = p->ai_next) {
        sock = ::socket(p->ai_family, p->ai_socktype, p->ai_protocol);
        if (sock < 0) continue;

        int flags = fcntl(sock, F_GETFL, 0);
        fcntl(sock, F_SETFL, flags | O_NONBLOCK);

        int rc = ::connect(sock, p->ai_addr, p->ai_addrlen);
        if (rc == 0) {
            fcntl(sock, F_SETFL, flags);
            break;
        }
        if (errno == EINPROGRESS) {
            fd_set writeSet;
            FD_ZERO(&writeSet);
            FD_SET(sock, &writeSet);
            struct timeval tv { timeoutMs / 1000, (timeoutMs % 1000) * 1000 };
            rc = ::select(sock + 1, nullptr, &writeSet, nullptr, &tv);
            if (rc > 0) {
                int err = 0;
                socklen_t len = sizeof(err);
                getsockopt(sock, SOL_SOCKET, SO_ERROR, &err, &len);
                if (err == 0) {
                    fcntl(sock, F_SETFL, flags);
                    break;
                }
            }
        }
        ::close(sock);
        sock = -1;
    }

    freeaddrinfo(addrList);
    if (sock < 0) {
        throw HttpError("Connection failed to " + host + ":" + port);
    }
    return sock;
}

} // namespace

HttpResponse HttpClient::postJson(const std::string& url, const std::string& jsonBody,
                                   int connectTimeoutMs, int readTimeoutMs) {
    ParsedUrl parsed = parseUrl(url);
    int sock = connectWithTimeout(parsed.host, parsed.port, connectTimeoutMs);

    struct timeval rcvTimeout { readTimeoutMs / 1000, (readTimeoutMs % 1000) * 1000 };
    setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &rcvTimeout, sizeof(rcvTimeout));

    std::ostringstream request;
    request << "POST " << parsed.path << " HTTP/1.1\r\n"
            << "Host: " << parsed.host << "\r\n"
            << "Content-Type: application/json\r\n"
            << "Content-Length: " << jsonBody.size() << "\r\n"
            << "Connection: close\r\n\r\n"
            << jsonBody;
    std::string requestStr = request.str();

    size_t sent = 0;
    while (sent < requestStr.size()) {
        ssize_t n = ::send(sock, requestStr.data() + sent, requestStr.size() - sent, 0);
        if (n <= 0) {
            ::close(sock);
            throw HttpError("Failed to send request to " + parsed.host);
        }
        sent += static_cast<size_t>(n);
    }

    std::string response;
    char buf[4096];
    for (;;) {
        ssize_t n = ::recv(sock, buf, sizeof(buf), 0);
        if (n < 0) {
            ::close(sock);
            throw HttpError("Read timeout/error from " + parsed.host);
        }
        if (n == 0) break; // peer closed (Connection: close)
        response.append(buf, static_cast<size_t>(n));
    }
    ::close(sock);

    auto headerEnd = response.find("\r\n\r\n");
    if (headerEnd == std::string::npos) {
        throw HttpError("Malformed HTTP response from " + parsed.host);
    }
    std::string statusLine = response.substr(0, response.find("\r\n"));
    std::string body = response.substr(headerEnd + 4);

    // "HTTP/1.1 200 OK" -> 200
    int status = 0;
    auto firstSpace = statusLine.find(' ');
    if (firstSpace != std::string::npos) {
        status = std::atoi(statusLine.c_str() + firstSpace + 1);
    }

    return HttpResponse{status, body};
}

} // namespace darl

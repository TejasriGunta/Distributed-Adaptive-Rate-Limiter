#pragma once
// Minimal blocking HTTP/1.1 client (POST only, plain text body in/out) --
// used solely to call the FastAPI ML service's /predict endpoint from
// AdaptiveRateLimitService. Deliberately tiny: one request per call, no
// keep-alive, no chunked transfer encoding, no TLS (the ML service is an
// internal docker-compose peer over plaintext HTTP, same as the original
// RestTemplate call to http://ml-service:8000).

#include <cstdint>
#include <stdexcept>
#include <string>

namespace darl {

struct HttpResponse {
    int status = 0;
    std::string body;
};

class HttpError : public std::runtime_error {
public:
    explicit HttpError(const std::string& what) : std::runtime_error(what) {}
};

class HttpClient {
public:
    // url must be a plain "http://host:port/path" URL (no query string needed here).
    // connectTimeoutMs/readTimeoutMs mirror the original RestTemplateBuilder
    // configuration (500ms connect / 800ms read).
    static HttpResponse postJson(const std::string& url, const std::string& jsonBody,
                                  int connectTimeoutMs = 500, int readTimeoutMs = 800);
};

} // namespace darl

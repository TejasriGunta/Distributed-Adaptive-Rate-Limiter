# Distributed Rate Limiter

A focused C++17 rate-limiting service. It stores counters in Redis, so multiple
instances can share the same limits. PostgreSQL stores per-client configuration
and asynchronous audit records.

## Request flow

```text
REST or gRPC request
        |
        v
Load client configuration from the in-memory cache
        |
        v
Choose GCRA, Token Bucket, Sliding Window, or Fixed Window
        |
        v
Run one atomic Lua script in Redis
        |
        v
Return 200 (allowed) or 429 (rejected)
        |
        +--> record metrics and write an audit row asynchronously
```

There is no ML service, adaptive prediction, shadow mode, Docker setup, or
dashboard bundled with this version. The decision path is deterministic:
the configured client limit is the limit used by Redis.

## Requirements

- C++17 compiler
- CMake 3.16 or newer
- Redis 7 or newer
- PostgreSQL 16 or newer
- hiredis, libpqxx, yaml-cpp, nlohmann-json
- Optional: protobuf/gRPC development packages

On Debian or Ubuntu, install the native dependencies with:

```bash
sudo apt-get install build-essential cmake pkg-config \
    redis-server postgresql \
    libhiredis-dev libpqxx-dev nlohmann-json3-dev libyaml-cpp-dev \
    protobuf-compiler libprotobuf-dev protobuf-compiler-grpc libgrpc++-dev
```

Create a PostgreSQL database and user matching `cpp-service/config/config.yaml`,
or change that file before starting the service. Redis uses the default local
address `localhost:6379`.

## Build

```bash
cd cpp-service
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j"$(nproc)"
```

If gRPC development packages are unavailable, CMake automatically builds the
REST-only service. To force that behavior:

```bash
cmake -B build -DDARL_WITH_GRPC=OFF
```

## Start

From the repository root, run:

```bash
cd cpp-service
./build/darl_service config/config.yaml
```

The REST API listens on `http://localhost:8080`. The optional gRPC API listens
on port `9091`.

## Try the limiter

```bash
curl -i -X POST \
  "http://localhost:8080/api/v1/ratelimit/check?clientId=demo-client"
```

An allowed request returns HTTP `200`; a rejected request returns HTTP `429`.
Both responses include:

```text
X-RateLimit-Limit
X-RateLimit-Remaining
X-RateLimit-Reset
X-RateLimit-Algorithm
```

Send repeated requests with the same `clientId` to see the shared Redis counter
consume the configured allowance. Use a different `clientId` to get a separate
limit.

## Configuration

The defaults are in `cpp-service/config/config.yaml`:

```yaml
rate_limiter:
  default_algorithm: GCRA
  default_rate_per_second: 100
  default_burst_size: 200
  default_window_seconds: 60
```

Clients found in PostgreSQL use their own algorithm and limits. Unknown clients
use the defaults above. The supported environment overrides are:

```text
SPRING_DATASOURCE_URL
SPRING_DATASOURCE_USERNAME
SPRING_DATASOURCE_PASSWORD
SPRING_DATA_REDIS_HOST
SPRING_DATA_REDIS_PORT
DARL_HTTP_PORT
DARL_GRPC_PORT
```

## Algorithms

| Algorithm | Redis state | Main behavior |
|---|---|---|
| GCRA | String | Smooth traffic with burst tolerance |
| Token Bucket | Hash | Refillable tokens and configurable bursts |
| Sliding Window | Sorted set | Accurate request timestamps |
| Fixed Window | String | Simple counter per time window |

Each check-and-consume operation runs as one atomic Redis Lua script. This is
what makes the decision safe when several service instances receive requests
for the same client.

## Tests

The current tests do not need Redis or PostgreSQL:

```bash
cd cpp-service
cmake --build build --target darl_tests
ctest --test-dir build --output-on-failure
```

They cover model conversions and benchmark percentile calculations. A useful
next test would exercise each algorithm against a real Redis instance and send
concurrent requests for one client.

## Project structure

```text
cpp-service/
├── include/darl/          public headers
├── src/                   service implementations
├── config/config.yaml     local configuration
├── tests/                 pure-logic tests
└── CMakeLists.txt         native build configuration

migrations/                PostgreSQL schema and seed data
proto/                     optional gRPC definition
loadtest/                  native k6 request-load scripts
```

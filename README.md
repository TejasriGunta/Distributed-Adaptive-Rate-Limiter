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
Choose GCRA or Token Bucket
        |
        v
Run one atomic Lua script in Redis
        |
        v
Return 200 (allowed) or 429 (rejected)
        |
        +--> record metrics and write an audit row asynchronously
```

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

For a beginner-friendly local run, build with gRPC disabled:

```bash
cmake -B build -DDARL_WITH_GRPC=OFF
cmake --build build
```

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
use the defaults above. Supported algorithms are `GCRA` and `TOKEN_BUCKET`.
The supported server-port environment overrides are:

```text
DARL_HTTP_PORT
DARL_GRPC_PORT
```

## Why this technology stack

- **Redis** is used for live rate-limit state because every request needs a
        small, fast, shared read-and-update operation. Redis Lua scripts make the
        check-and-consume operation atomic, so two service instances cannot both
        observe the same available token incorrectly. Redis also gives counters and
        timestamps a natural TTL, preventing old client state from growing forever.
- **PostgreSQL** is used for durable data that Redis should not own: client
        policies and audit history. Redis is fast and shared, but it is an operational
        cache/state store, not the best source of truth for configuration or records
        that need SQL queries and long-term retention. PostgreSQL is not required for
        every individual Redis decision after the configuration cache is warmed.
- **C++17** keeps the request path small and gives direct control over threads,
        sockets, Redis calls, and memory. That is useful for a latency-sensitive
        systems project, while the tradeoff is more manual code than a web framework
        would require.
- **Lua inside Redis** avoids a race between separate GET, decision, and SET
        commands. The algorithm state is changed inside Redis in one operation.
- **CMake** keeps the native build reproducible and makes gRPC optional. REST
        is enough for the demo, while gRPC can be enabled later for typed internal
        service-to-service calls.
- **YAML** is used for readable local defaults. PostgreSQL holds per-client
        overrides, so operators can use one service-wide default and different
        policies for different clients.

## Algorithms and application

| Algorithm | Redis state | Main behavior |
|---|---|---|
| GCRA | String | Smooth traffic with burst tolerance |
| Token Bucket | Hash | Refillable tokens and configurable bursts |

Each check-and-consume operation runs as one atomic Redis Lua script. This is
what makes the decision safe when several service instances receive requests
for the same client.

A practical application is an API gateway for a public web API:

- Use GCRA for normal user requests such as search, profile, or read endpoints.
  It spaces traffic smoothly and avoids sudden bursts overwhelming the service.
- Use Token Bucket for upload, batch, or administrative endpoints. These clients
  may send a short burst, but the bucket refills at a controlled rate afterward.

This gives the gateway two clear policies without making every client choose
from a large list of algorithms.

## Numeric design choices

The configuration values have direct mathematical meaning. For example:

```text
limit = 100 requests
window = 60 seconds
burst = 200 requests
```

The sustained rate is:

```text
100 / 60 = 1.67 requests per second
```

For Token Bucket:

- The bucket capacity is `200` tokens.
- One accepted request consumes one token.
- Tokens refill at `100 / 60 = 1.67` tokens per second.
- A full bucket can therefore accept a short burst of about `200` requests,
  followed by the slower refill rate.

For GCRA:

- The emission interval is `60 / 100 = 0.6` seconds per request.
- Requests are scheduled around that interval to smooth traffic.
- The burst setting controls how far ahead of the schedule a request may be.
- A burst of `200` can admit roughly `200` immediate requests for a fresh key,
  after which requests are paced by the emission interval.

Practical tuning examples:

| Endpoint type | Limit | Window | Burst | Reason |
|---|---:|---:|---:|---|
| Search/read API | 100 | 60 s | 100 | Smooth ordinary user traffic |
| File upload API | 20 | 60 s | 50 | Allow short upload bursts |
| Internal batch API | 300 | 60 s | 600 | Permit scheduled batch starts |

Increasing `limit` increases sustained throughput. Increasing `burst` changes
short-term tolerance, not the long-term refill rate. Increasing `window` makes
the same limit more restrictive because requests are spread over a longer
period. These values should be chosen per client and endpoint, not copied
blindly from the demo defaults.

## Benchmarking

The built-in benchmark compares both algorithms directly against Redis:

```bash
curl "http://localhost:8080/api/v1/benchmark/run?requests=1000&limit=100&window=60&burst=200"
```

The response reports allowed/rejected requests, p50/p95/p99 latency, maximum
latency, and throughput. Each algorithm run uses a fresh random Redis client
key (`bench-<algorithm>-<random>`) so old benchmark state is not reused. Do
not use `FLUSHALL` just to run this benchmark.

The benchmark is sequential and measures:

```text
C++ benchmark loop -> one atomic Redis Lua operation
```

It does not measure REST network latency, PostgreSQL audit writes, or concurrent
client traffic. Use the native k6 scripts in `loadtest/` for a broader load test.

With `limit=100` and `burst=200`, the expected behavior is:

- GCRA and Token Bucket can initially allow roughly 200 requests because they
        support bursts.
- The sustained refill/rate remains 100 requests per 60 seconds.

## Tests

The current tests do not need Redis or PostgreSQL:

```bash
cd cpp-service
cmake --build build --target darl_tests
ctest --test-dir build --output-on-failure
```

They cover model conversions and benchmark percentile calculations. A useful
next test would exercise GCRA and Token Bucket against a real Redis instance
with concurrent requests for one client.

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

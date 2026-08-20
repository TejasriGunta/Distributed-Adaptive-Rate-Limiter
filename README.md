# Distributed Adaptive Rate Limiter (DARL)

A production-grade, AI-driven distributed rate limiter.

**Stack:** C++17 · Redis 7 · PostgreSQL 16 · gRPC · Prometheus · Grafana · Python 3.11 / FastAPI (ML inference)

---

## Architecture

```
                         ┌─────────────────────────────────────────────────────┐
                         │                   darl_service (C++)                │
                         │                                                     │
  REST clients ─── HTTP ─►  RateLimitController (REST, port 8080)             │
  gRPC clients ─── gRPC ─►  RateLimitGrpcService (gRPC, port 9091)            │
                         │          │                                          │
                         │          ▼                                          │
                         │   RateLimitService  ◄── ClientConfigCache           │
                         │          │               (60 s TTL, PostgreSQL)     │
                         │          │                                          │
                         │    ┌─────┴──────────────────────────┐              │
                         │    │      AdaptiveRateLimitService   │              │
                         │    │  Redis cache → ML /predict      │              │
                         │    │  Circuit breaker (5 failures)   │              │
                         │    └─────────────────────────────────┘              │
                         │          │                                          │
                         │          ▼                                          │
                         │   RateLimiterFactory ──► RateLimiter (Lua/Redis)   │
                         │                                                     │
                         │   Background threads / thread pools:                │
                         │     AuditService     → PostgreSQL (rate_limit_audit_log)
                         │     ShadowModeService → PostgreSQL (ab_experiment_results)
                         │     AnomalyDetector  → PostgreSQL (anomaly_events)  │
                         │                                                     │
                         │   Metrics: built-in registry → /actuator/prometheus │
                         └─────────────────────────────────────────────────────┘
                                      │                        │            │
                                   Redis 7                PostgreSQL 16     │
                                 (rate counters,          (configs, audit,  │
                                  adaptive cache)          experiments)     │
                                                                            ▼
                                                              ml-service (FastAPI, port 8000)
                                                              XGBoost model exported to ONNX,
                                                              served via onnxruntime
```

The rate-limit engine, storage layer, gRPC/REST endpoints, and metrics are all C++. The adaptive-limit predictor is a separate Python/FastAPI microservice that the C++ service calls over plain HTTP — kept in Python specifically because that's where the ML tooling (XGBoost, ONNX export, pandas) lives.

---

## Quick Start

### 1. Build and start everything

```bash
cd docker
docker compose up -d --build
```

Services started:

| Service     | URL / Port             | Credentials             |
|-------------|-------------------------|--------------------------|
| darl app    | http://localhost:8080 (REST), localhost:9091 (gRPC) | — |
| ml-service  | http://localhost:8000  | —                        |
| PostgreSQL  | `localhost:5432`       | darl / darl_secret       |
| Redis       | `localhost:6379`       | —                        |
| pgAdmin     | http://localhost:5050  | admin@darl.dev / admin   |
| Prometheus  | http://localhost:9090  | —                        |
| Grafana     | http://localhost:3000  | admin / admin            |

The C++ service applies its own database migrations and validates Redis/Postgres connectivity on boot; watch the container logs for:

```
[Startup] === distributed_adaptive_rate_limiter (C++) starting up ===
[Startup] [Redis] ping=PONG
[Startup] [Postgres] connected — client_configs rows: 4
[Startup] === All storage backends healthy. Ready. ===
```

### 2. Train the ML model (first run only)

The ML service needs a trained ONNX model before it can serve predictions:

```bash
cd ml-service
pip install -r requirements.txt
python generate_data.py
python train_model.py
```

Then rebuild/restart the `ml-service` container so it picks up `ml-service/model/rate_limiter.onnx`.

### 3. Verify

```bash
curl -X POST "http://localhost:8080/api/v1/ratelimit/check?clientId=dev-client-1"
```

---

## Building locally (without Docker)

```bash
sudo apt-get install build-essential cmake pkg-config \
    libhiredis-dev libpqxx-dev nlohmann-json3-dev libyaml-cpp-dev \
    protobuf-compiler libprotobuf-dev protobuf-compiler-grpc libgrpc++-dev

cd cpp-service
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j"$(nproc)"
./build/darl_service config/config.yaml
```

If the gRPC/protobuf dev packages aren't available, CMake automatically falls back to a REST-only build (`-DDARL_WITH_GRPC=OFF` to force it) — the rate-limit engine, REST API, and everything else still works.

Run the unit tests with:

```bash
cmake --build build --target darl_tests
ctest --test-dir build
```

---

## API Endpoints

### Rate limit check (REST)

```
POST /api/v1/ratelimit/check?clientId={id}
GET  /api/v1/ratelimit/check?clientId={id}     ← browser-friendly alias
```

**200 Allowed:**
```json
{ "allowed": true, "clientId": "dev-client-1", "remaining": 99, "resetAt": 1719000060, "algorithm": "GCRA" }
```

**429 Rejected:**
```json
{ "allowed": false, "clientId": "dev-client-1", "remaining": 0, "resetAt": 1719000060, "algorithm": "GCRA", "message": "Rate limit exceeded" }
```

Response headers on every response:
```
X-RateLimit-Limit: 100
X-RateLimit-Remaining: 99
X-RateLimit-Reset: 1719000060
X-RateLimit-Algorithm: GCRA
```

### Rate limit check (gRPC)

```bash
grpcurl -plaintext -d '{"client_id":"dev-client-1"}' \
    localhost:9091 darl.ratelimit.RateLimitService/CheckLimit
```

### Shadow / A-B experiment results

```
GET /api/v1/experiment/results?experimentId=exp-001&page=0&size=50
GET /api/v1/experiment/results/summary?experimentId=exp-001
```

### Benchmark

```
GET /api/v1/benchmark/run?requests=1000&limit=500&window=60&burst=500
GET /api/v1/benchmark/run/{algorithm}?requests=1000&limit=500&window=60&burst=500
```

### Admin

```
GET  /api/v1/admin/cache/status
POST /api/v1/admin/cache/refresh
POST /api/v1/admin/cache/evict/{clientId}
GET  /actuator/health
GET  /actuator/prometheus
```

---

## Algorithm Comparison

| Algorithm      | Redis Key Type | Burst Handling | Memory / Client | Best For |
|----------------|---------------|----------------|-----------------|----------|
| **GCRA**       | String (TAT)  | Smooth         | ~50 B           | Low-latency APIs, smoothest traffic |
| **Token Bucket** | Hash        | Configurable   | ~100 B          | APIs that need burst + sustained rate |
| **Sliding Window** | Sorted Set | None          | ~8 KB (100 req) | Accurate counting, audit trails |
| **Fixed Window** | String (counter) | None       | ~50 B           | Simple counters, high throughput |

Each algorithm executes as a single atomic Lua script on Redis (`EVAL`), so a check-and-consume is always one round trip regardless of algorithm.

### Benchmark results (1,000 requests, limit=100/60s, burst=200, containerized Redis)

Measured via `GET /api/v1/benchmark/run?requests=1000&limit=100&window=60&burst=200` against the `docker compose` stack (app and Redis as separate containers on the same bridge network):

| Algorithm      | p50 (µs) | p95 (µs) | p99 (µs) | Max (µs) | Throughput (rps) | Allowed | Rejected |
|----------------|----------|----------|----------|----------|-------------------|---------|----------|
| GCRA           | 156      | 272      | 338      | 517      | 5,780             | 200     | 800      |
| Token Bucket   | 173      | 274      | 343      | 1,307    | 5,263             | 201     | 799      |
| Sliding Window | 208      | 301      | 386      | 1,528    | 4,608             | 100     | 900      |
| Fixed Window   | 154      | 235      | 307      | 599      | 6,024             | 100     | 900      |

GCRA and Token Bucket allow more requests than the nominal limit here because `burst=200` lets both algorithms admit a full burst window up front — that's expected, not a bug (see "Burst Handling" above). Sliding Window and Fixed Window have no burst allowance, so they cap exactly at the 100/60s limit.

These numbers are end-to-end per-call latency inside the benchmark loop (Redis `EVAL` round trip + result handling), not wall-clock across an HTTP request — the loop calls the rate limiter directly, the same way the REST/gRPC hot path does. Run it yourself with `GET /api/v1/benchmark/run?requests=1000&limit=100&window=60&burst=200` — numbers will shift with your hardware, Docker networking setup, and Redis placement (colocated vs. containerized).

---

## Adaptive ML Layer

```
Request ──► RateLimitService::resolveLimit()
               │
               ├── Redis cache hit?  ──YES──► use ML-predicted limit
               │                              (cached for 300 s)
               │
               └── Cache miss ──────────────► use static PostgreSQL limit
                                              + trigger async refresh on the
                                                adaptive thread pool:
                                                  │
                                                  ├── build features from audit log
                                                  │   (rolling_mean_rps_1m, rps_5m,
                                                  │    hour_of_day, day_of_week, ...)
                                                  │
                                                  └── POST /predict → FastAPI (port 8000)
                                                        → predicted_limit
                                                        → write to Redis (TTL 300 s)
```

**Circuit breaker:** after 5 consecutive inference failures the breaker opens for 30 s. During open state all requests fall back to the static limit. The `darl_circuit_breaker_open` gauge turns 1 in Grafana.

**A/B shadow mode:** when `shadow_mode.enabled` is true, every live request is replayed against the adaptive limit in an isolated Redis key namespace (`shadow:<clientId>`). Results are stored in `ab_experiment_results`, and divergences (static ALLOW vs. adaptive REJECT) are logged and counted in the `darl_shadow_divergences_total` metric.

---

## Configuration Reference

Configuration lives in `cpp-service/config/config.yaml`, mounted into the container at `/app/config/config.yaml`:

| Key | Default | Description |
|-----|---------|--------------|
| `rate_limiter.default_algorithm` | `GCRA` | Algorithm for clients without a DB config |
| `rate_limiter.default_rate_per_second` | `100` | Fallback sustained RPS |
| `rate_limiter.default_burst_size` | `200` | Fallback burst capacity |
| `rate_limiter.default_window_seconds` | `60` | Fallback window length |
| `adaptive.enabled` | `true` | Enable ML adaptive limits |
| `adaptive.inference_url` | `http://localhost:8000` | FastAPI `/predict` endpoint |
| `adaptive.cache_ttl_seconds` | `300` | How long to cache ML predictions in Redis |
| `adaptive.circuit_breaker_threshold` | `5` | Consecutive failures before circuit opens |
| `shadow_mode.enabled` | `true` | Enable A/B shadow testing |
| `shadow_mode.experiment_id` | `exp-001` | Label for experiment records |
| `server.http_port` | `8080` | REST port |
| `server.grpc_port` | `9091` | gRPC port |

Every key above can also be set via environment variable at container start, which takes priority over `config.yaml`:

```bash
SPRING_DATASOURCE_URL=jdbc:postgresql://db:5432/rate_limiter
SPRING_DATASOURCE_USERNAME=darl
SPRING_DATASOURCE_PASSWORD=darl_secret
SPRING_DATA_REDIS_HOST=redis
SPRING_DATA_REDIS_PORT=6379
DARL_ADAPTIVE_INFERENCE_URL=http://ml-service:8000
DARL_ADAPTIVE_ENABLED=true
DARL_SHADOW_MODE_ENABLED=true
DARL_HTTP_PORT=8080
DARL_GRPC_PORT=9091
```

---

## Project Structure

```
cpp-service/
├── CMakeLists.txt
├── Dockerfile
├── config/
│   └── config.yaml
├── include/darl/                    # public headers
│   ├── AppConfig.hpp                # typed config, loaded from config.yaml + env overrides
│   ├── Logger.hpp                   # leveled console / JSON logger
│   ├── ThreadPool.hpp               # fixed-size worker pool (audit / adaptive / shadow)
│   ├── Models.hpp                   # ClientConfig, RateLimitResult, AuditLog, AnomalyEvent, ...
│   ├── RedisPool.hpp                # hiredis connection pool, EVAL/GET/SETEX
│   ├── PostgresPool.hpp             # libpqxx connection pool
│   ├── MigrationRunner.hpp          # applies migrations/*.sql, tracked in schema_migrations
│   ├── RateLimiter.hpp              # algorithm interface
│   ├── impl/                        # GCRA, Token Bucket, Sliding Window, Fixed Window
│   ├── RateLimiterFactory.hpp
│   ├── RateLimitService.hpp         # orchestrates a single check
│   ├── ClientConfigCache.hpp        # in-memory config cache, 60 s background refresh
│   ├── AdaptiveRateLimitService.hpp # ML prediction cache + circuit breaker
│   ├── AuditService.hpp             # async audit writer
│   ├── AnomalyDetector.hpp          # Z-score spike detection (background thread)
│   ├── ShadowModeService.hpp        # A/B shadow replay
│   ├── MetricsRegistry.hpp / MetricsService.hpp  # Prometheus text-exposition metrics
│   ├── HttpServer.hpp / HttpClient.hpp           # minimal HTTP/1.1 server + client
│   ├── storage/                     # ClientConfigRepository, AuditLogRepository, ...
│   ├── grpc/RateLimitGrpcService.hpp
│   ├── rest/                        # RateLimitController, BenchmarkController,
│   │                                 # ExperimentController, CacheAdminController, ActuatorController
│   └── StartupValidator.hpp
├── src/                             # implementations, mirrors include/darl/
├── tests/                           # pure-logic unit tests (no Redis/Postgres required)
└── main.cpp

ml-service/
├── serve.py                         # FastAPI /predict + /health
├── train_model.py                   # trains XGBoost, exports to ONNX
├── generate_data.py                 # synthetic training data generator
├── requirements.txt
└── Dockerfile

proto/
└── ratelimit.proto                  # gRPC service definition

migrations/
├── V1__initial_schema.sql
└── V2__seed_dev_data.sql

docker/
├── docker-compose.yml               # postgres, redis, pgadmin, prometheus, grafana, app, ml-service
├── prometheus.yml
└── grafana/provisioning/            # auto-loaded datasource + dashboard

loadtest/
├── ramp-test.js
├── spike-test.js
└── sustained-load.js
```

---

## Observability

Metrics are exposed at `GET /actuator/prometheus` in standard Prometheus text-exposition format and scraped every 15 s.

| Metric | Type | Tags | Description |
|--------|------|------|-------------|
| `rate_limit_decisions_total` | Counter | clientId, algorithm, decision | Every check decision |
| `rate_limit_latency_seconds` | Histogram | algorithm | Check latency (buckets + `_sum`/`_count`) |
| `adaptive_limit_value` | Gauge | clientId | Current ML-predicted limit |
| `anomaly_detected_total` | Counter | clientId | Z-score spike events |
| `darl_circuit_breaker_open` | Gauge | — | 1 = open, 0 = closed |
| `darl_adaptive_cache_hits_total` | Counter | — | ML cache hits |
| `darl_adaptive_cache_misses_total` | Counter | — | ML cache misses |
| `darl_shadow_divergences_total` | Counter | — | A/B static vs. adaptive divergences |

Open Grafana at http://localhost:3000 — the **DARL** dashboard auto-loads and queries these metric names directly.

---

## Design notes

- **Redis access** goes through `hiredis` with a small hand-rolled connection pool; every algorithm's check-and-consume runs as a single `EVAL` of a Lua script, so it's atomic and requires exactly one round trip.
- **PostgreSQL access** goes through `libpqxx`; there's no ORM — each repository class hand-writes its SQL and maps rows to plain structs.
- **HTTP** (both the REST server and the client that calls the ML service) is a small custom HTTP/1.1 implementation over POSIX sockets — no keep-alive, one connection per request. This keeps the dependency footprint to apt-installable libraries only, at the cost of not being a high-concurrency production HTTP stack; a real deployment would swap this for an epoll/io_uring-based reactor or a library like Boost.Beast.
- **Metrics** are collected in a small in-process registry and rendered directly to Prometheus text-exposition format, avoiding a dependency on any particular metrics client library.
- **gRPC is optional at build time.** `CMakeLists.txt` detects `protobuf`/`grpc++`/`protoc`/`grpc_cpp_plugin` and silently builds a REST-only binary if they're missing, so the core engine is never blocked on gRPC tooling being present.
- **Migrations** are plain `.sql` files applied in filename order, tracked in a `schema_migrations` table — no external migration tool required.

## Running Tests

```bash
cd cpp-service
cmake --build build --target darl_tests
ctest --test-dir build --output-on-failure
```

These are pure-logic unit tests (algorithm string conversions, percentile math) that don't require Redis or PostgreSQL. Exercising the full stack (rate-limit correctness under real Redis, audit writes under real Postgres) is done via `docker compose up` plus the k6 scripts in `loadtest/`.

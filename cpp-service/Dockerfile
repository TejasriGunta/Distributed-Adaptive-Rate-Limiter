# Multi-stage build. All dependencies come from Debian's own apt repos --
# no vcpkg/Conan -- to keep the build reproducible and fast in CI.
#
# gRPC/protobuf dev packages are best-effort: if they're missing or broken
# in a given base image, CMakeLists.txt detects that at configure time and
# builds the REST-only variant instead of failing the whole build.

FROM debian:bookworm-slim AS build

RUN apt-get update && apt-get install -y --no-install-recommends \
        build-essential cmake pkg-config git ca-certificates \
        libhiredis-dev libpqxx-dev nlohmann-json3-dev libyaml-cpp-dev \
        protobuf-compiler libprotobuf-dev \
        protobuf-compiler-grpc libgrpc++-dev \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /src
COPY proto ../proto
COPY cpp-service .

RUN cmake -B build -DCMAKE_BUILD_TYPE=Release \
    && cmake --build build --target darl_service -j"$(nproc)"

FROM debian:bookworm-slim AS runtime

# Using the -dev metapackages here (instead of guessing exact versioned
# runtime .so package names, which drift across Debian point releases)
# pulls in the correct runtime libraries transitively and keeps this
# Dockerfile stable across bookworm updates, at the cost of a larger image.
RUN apt-get update && apt-get install -y --no-install-recommends \
        libhiredis-dev libpqxx-dev libyaml-cpp-dev \
        libprotobuf-dev libgrpc++-dev \
        ca-certificates \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /app
COPY --from=build /src/build/darl_service /app/darl_service
COPY cpp-service/config /app/config
COPY migrations /app/migrations

EXPOSE 8080 9090
ENTRYPOINT ["/app/darl_service", "config/config.yaml"]

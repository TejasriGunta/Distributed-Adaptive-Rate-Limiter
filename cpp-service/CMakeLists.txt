cmake_minimum_required(VERSION 3.16)
project(darl_cpp_service CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

# gRPC + protobuf are the only genuinely heavy/fragile dependency in this
# project. Everything else (hiredis, libpqxx, nlohmann-json, yaml-cpp) is a
# small, reliable Debian/Ubuntu package. Keep gRPC optional so the REST API
# + core rate-limit engine still builds even where grpc dev packages are
# unavailable -- see README "Building without gRPC".
option(DARL_WITH_GRPC "Build the gRPC endpoint (requires protobuf + grpc++ dev packages)" ON)

find_package(PkgConfig REQUIRED)
find_package(Threads REQUIRED)

pkg_check_modules(HIREDIS REQUIRED hiredis)
pkg_check_modules(LIBPQXX REQUIRED libpqxx)
find_package(nlohmann_json CONFIG REQUIRED)

# yaml-cpp via pkg-config rather than its CMake package config: Debian's
# bundled yaml-cpp (0.7.x) exports a plain "yaml-cpp" target, not the
# namespaced "yaml-cpp::yaml-cpp" that newer upstream releases use, so
# find_package(yaml-cpp CONFIG) is not portable across distro versions here.
pkg_check_modules(YAMLCPP REQUIRED yaml-cpp)

file(GLOB_RECURSE DARL_SOURCES CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/src/*.cpp")
list(REMOVE_ITEM DARL_SOURCES "${CMAKE_SOURCE_DIR}/src/main.cpp")
list(REMOVE_ITEM DARL_SOURCES "${CMAKE_SOURCE_DIR}/src/grpc/RateLimitGrpcService.cpp")

add_library(darl_core ${DARL_SOURCES})
target_include_directories(darl_core PUBLIC
    "${CMAKE_SOURCE_DIR}/include"
    ${HIREDIS_INCLUDE_DIRS}
    ${LIBPQXX_INCLUDE_DIRS}
    ${YAMLCPP_INCLUDE_DIRS}
)
target_link_directories(darl_core PUBLIC
    ${HIREDIS_LIBRARY_DIRS}
    ${LIBPQXX_LIBRARY_DIRS}
    ${YAMLCPP_LIBRARY_DIRS}
)
target_link_libraries(darl_core PUBLIC
    ${HIREDIS_LIBRARIES}
    ${LIBPQXX_LIBRARIES}
    ${YAMLCPP_LIBRARIES}
    nlohmann_json::nlohmann_json
    Threads::Threads
)
if(WIN32)
    target_link_libraries(darl_core PUBLIC ws2_32)
endif()
target_compile_options(darl_core PRIVATE -Wall -Wextra)

set(DARL_APP_SOURCES "${CMAKE_SOURCE_DIR}/src/main.cpp")

if(DARL_WITH_GRPC)
    pkg_check_modules(GRPCPP grpc++)
    pkg_check_modules(PROTOBUF protobuf)
    find_program(PROTOC_EXECUTABLE protoc)
    find_program(GRPC_CPP_PLUGIN grpc_cpp_plugin)

    if(GRPCPP_FOUND AND PROTOBUF_FOUND AND PROTOC_EXECUTABLE AND GRPC_CPP_PLUGIN)
        set(PROTO_FILE "${CMAKE_SOURCE_DIR}/../proto/ratelimit.proto")
        set(PROTO_GEN_DIR "${CMAKE_BINARY_DIR}/generated")
        file(MAKE_DIRECTORY ${PROTO_GEN_DIR})

        set(PROTO_SRCS "${PROTO_GEN_DIR}/ratelimit.pb.cc")
        set(PROTO_HDRS "${PROTO_GEN_DIR}/ratelimit.pb.h")
        set(GRPC_SRCS "${PROTO_GEN_DIR}/ratelimit.grpc.pb.cc")
        set(GRPC_HDRS "${PROTO_GEN_DIR}/ratelimit.grpc.pb.h")

        add_custom_command(
            OUTPUT ${PROTO_SRCS} ${PROTO_HDRS} ${GRPC_SRCS} ${GRPC_HDRS}
            COMMAND ${PROTOC_EXECUTABLE}
                --cpp_out=${PROTO_GEN_DIR}
                --grpc_out=${PROTO_GEN_DIR}
                --plugin=protoc-gen-grpc=${GRPC_CPP_PLUGIN}
                -I "${CMAKE_SOURCE_DIR}/../proto"
                "${PROTO_FILE}"
            DEPENDS ${PROTO_FILE}
            COMMENT "Generating gRPC/protobuf sources from ratelimit.proto"
        )

        add_library(darl_grpc_gen ${PROTO_SRCS} ${GRPC_SRCS})
        target_include_directories(darl_grpc_gen PUBLIC ${PROTO_GEN_DIR} ${GRPCPP_INCLUDE_DIRS} ${PROTOBUF_INCLUDE_DIRS})
        target_link_directories(darl_grpc_gen PUBLIC ${GRPCPP_LIBRARY_DIRS} ${PROTOBUF_LIBRARY_DIRS})
        target_link_libraries(darl_grpc_gen PUBLIC ${GRPCPP_LIBRARIES} ${PROTOBUF_LIBRARIES})

        add_library(darl_grpc_service "${CMAKE_SOURCE_DIR}/src/grpc/RateLimitGrpcService.cpp")
        target_include_directories(darl_grpc_service PUBLIC "${CMAKE_SOURCE_DIR}/include")
        target_link_libraries(darl_grpc_service PUBLIC darl_core darl_grpc_gen)

        list(APPEND DARL_APP_LIBS darl_grpc_service darl_grpc_gen)
        add_compile_definitions(DARL_WITH_GRPC)
        message(STATUS "gRPC support: ENABLED")
    else()
        message(WARNING "gRPC/protobuf dev packages or protoc/grpc_cpp_plugin not found -- "
                         "building without the gRPC endpoint (REST API still fully functional)")
        set(DARL_WITH_GRPC OFF)
    endif()
endif()

add_executable(darl_service ${DARL_APP_SOURCES})
target_link_libraries(darl_service PRIVATE darl_core ${DARL_APP_LIBS})

install(TARGETS darl_service RUNTIME DESTINATION bin)

enable_testing()
add_subdirectory(tests)

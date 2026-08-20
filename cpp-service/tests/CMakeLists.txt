# Pure-logic unit tests only (no Redis/Postgres required). Each test file
# owns its own main(), so each gets its own executable/ctest entry rather
# than being linked together into one binary.

add_executable(darl_test_models test_models.cpp)
target_link_libraries(darl_test_models PRIVATE darl_core)
add_test(NAME darl_test_models COMMAND darl_test_models)

add_executable(darl_test_benchmark test_benchmark.cpp)
target_link_libraries(darl_test_benchmark PRIVATE darl_core)
add_test(NAME darl_test_benchmark COMMAND darl_test_benchmark)

add_custom_target(darl_tests DEPENDS darl_test_models darl_test_benchmark)

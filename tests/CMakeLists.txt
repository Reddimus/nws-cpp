add_executable(nws_tests
    test_error.cpp
    test_units.cpp
    test_rate_limit.cpp
    test_retry.cpp
    test_models.cpp
    test_product.cpp
    test_pagination.cpp
    test_cache.cpp
    test_api.cpp
    test_audit_regressions.cpp
    test_openapi_coverage.cpp
    test_fuzz_corpus.cpp
    test_properties.cpp
)
target_link_libraries(nws_tests PRIVATE
    nws_core nws_http nws_models nws_api
    GTest::gtest_main
)
target_compile_definitions(nws_tests PRIVATE
    NWS_FIXTURES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures"
    NWS_FUZZ_CORPUS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fuzz/corpus"
)
nws_apply_warnings(nws_tests)
if(WIN32)
    target_compile_definitions(nws_tests PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
    target_link_libraries(nws_tests PRIVATE ws2_32)
endif()
include(GoogleTest)
gtest_discover_tests(nws_tests)

# Exercise real clients on loopback without requiring TLS tools to build the SDK.
find_package(Python3 3.8 QUIET COMPONENTS Interpreter)
if(Python3_Interpreter_FOUND)
    set(loopback_test "${CMAKE_CURRENT_SOURCE_DIR}/test_loopback.py")
    if(NWS_BUILD_CLI)
        add_test(NAME nws_cli_arguments COMMAND Python3::Interpreter
            "${loopback_test}" Loopback.test_cli $<TARGET_FILE:nws_cli>)
        set_tests_properties(nws_cli_arguments PROPERTIES TIMEOUT 30)
    endif()
    find_program(NWS_OPENSSL_EXECUTABLE openssl)
    if(NWS_OPENSSL_EXECUTABLE)
        add_executable(nws_https_redirect test_https_redirect.cpp)
        target_link_libraries(nws_https_redirect PRIVATE nws_http)
        nws_apply_warnings(nws_https_redirect)
        add_test(NAME nws_https_redirect COMMAND Python3::Interpreter
            "${loopback_test}" Loopback.test_https_redirect
            $<TARGET_FILE:nws_https_redirect> "${NWS_OPENSSL_EXECUTABLE}")
        set_tests_properties(nws_https_redirect PROPERTIES TIMEOUT 45)
    else()
        message(STATUS "openssl command unavailable, skipping the HTTPS redirect test")
    endif()
else()
    message(STATUS "Python 3.8+ unavailable, skipping the CLI and HTTPS loopback tests")
endif()

# Glaze deserializer tests — verifies the migration's parse output matches
# the documented NWS response shape and the pre-migration null-safety
# behaviour on the GeoJSON variant geometry, QuantitativeValue null-value,
# and dynamic alert-count maps.
add_executable(nws_glaze_test glaze_test.cpp)
target_link_libraries(nws_glaze_test PRIVATE
    GTest::gtest_main nws_models
)
nws_apply_warnings(nws_glaze_test)
add_test(NAME nws_glaze_test COMMAND nws_glaze_test)

# Release throughput guard; instrumentation still verifies parsing and checksums.
add_executable(nws_parse_benchmark parse_benchmark.cpp)
target_link_libraries(nws_parse_benchmark PRIVATE nws_models)
nws_apply_warnings(nws_parse_benchmark)
# Keep hardware-dependent limits opt-in for local CTest runs. Release CI
# enables them explicitly. The standalone benchmark always times by default.
option(NWS_CHECK_PARSE_TIMING "Enforce the parser time limit in Release tests" OFF)
if(NOT NWS_CHECK_PARSE_TIMING OR NWS_ENABLE_SANITIZERS OR NWS_ENABLE_THREAD_SANITIZER
   OR NWS_BUILD_FUZZERS OR NWS_ENABLE_COVERAGE)
    add_test(NAME nws_parse_benchmark COMMAND nws_parse_benchmark --no-timing)
else()
    add_test(NAME nws_parse_benchmark COMMAND nws_parse_benchmark $<$<CONFIG:Debug>:--no-timing>)
    set_tests_properties(nws_parse_benchmark PROPERTIES RUN_SERIAL TRUE)
endif()
set_tests_properties(nws_parse_benchmark PROPERTIES TIMEOUT 30)

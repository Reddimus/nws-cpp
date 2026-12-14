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
    GTest::gtest_main GTest::gmock
)
target_compile_definitions(nws_tests PRIVATE
    NWS_FUZZ_CORPUS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fuzz/corpus"
)
nws_apply_warnings(nws_tests)
if(WIN32)
    target_compile_definitions(nws_tests PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
    target_link_libraries(nws_tests PRIVATE ws2_32)
endif()
include(GoogleTest)
gtest_discover_tests(nws_tests)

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
if(NWS_ENABLE_SANITIZERS OR NWS_ENABLE_THREAD_SANITIZER OR NWS_BUILD_FUZZERS OR NWS_ENABLE_COVERAGE)
    add_test(NAME nws_parse_benchmark COMMAND nws_parse_benchmark --no-timing)
else()
    add_test(NAME nws_parse_benchmark COMMAND nws_parse_benchmark $<$<CONFIG:Debug>:--no-timing>)
endif()
set_tests_properties(nws_parse_benchmark PROPERTIES TIMEOUT 30)

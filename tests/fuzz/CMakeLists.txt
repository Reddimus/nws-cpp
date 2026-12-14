function(nws_add_fuzzer target source)
    add_executable(${target} ${source})
    target_link_libraries(${target} PRIVATE nws_core nws_models)
    target_compile_options(${target} PRIVATE -fsanitize=fuzzer)
    target_link_options(${target} PRIVATE -fsanitize=fuzzer,address,undefined)
    nws_apply_warnings(${target})
    if(NWS_BUILD_TESTS)
        add_test(NAME ${target}_corpus_replay
            COMMAND ${target} -runs=0 "${CMAKE_CURRENT_SOURCE_DIR}/corpus/${target}"
        )
    endif()
endfunction()

nws_add_fuzzer(fuzz_models fuzz_models.cpp)
nws_add_fuzzer(fuzz_error fuzz_error.cpp)
nws_add_fuzzer(fuzz_url_pagination fuzz_url_pagination.cpp)
nws_add_fuzzer(fuzz_text_products fuzz_text_products.cpp)

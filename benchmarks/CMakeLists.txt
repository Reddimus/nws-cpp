add_executable(nws_benchmarks alloc_counter.cpp bench_nws.cpp)
target_link_libraries(nws_benchmarks PRIVATE
    nws_core nws_models
    benchmark::benchmark benchmark::benchmark_main
)
nws_apply_warnings(nws_benchmarks)

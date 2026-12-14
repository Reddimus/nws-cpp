cmake_minimum_required(VERSION 3.31)
project(nws-cpp VERSION 0.5.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

# Options
option(NWS_BUILD_TESTS "Build tests" ${PROJECT_IS_TOP_LEVEL})
option(NWS_BUILD_EXAMPLES "Build examples" ${PROJECT_IS_TOP_LEVEL})
option(NWS_BUILD_BENCHMARKS "Build Google Benchmark suites" OFF)
option(NWS_BUILD_FUZZERS "Build Clang libFuzzer targets" OFF)
option(NWS_BUILD_CLI "Build the optional nws_cli tool" OFF)
option(NWS_ENABLE_LTO "Enable Link Time Optimization" ${PROJECT_IS_TOP_LEVEL})
option(NWS_NATIVE_ARCH "Use -march=native for CPU-specific tuning" OFF)
option(NWS_ENABLE_SANITIZERS "Enable AddressSanitizer and UndefinedBehaviorSanitizer" OFF)
option(NWS_ENABLE_THREAD_SANITIZER "Enable ThreadSanitizer" OFF)
option(NWS_ENABLE_COVERAGE "Enable code coverage instrumentation (gcov)" OFF)
option(NWS_WARNINGS_AS_ERRORS "Treat warnings as errors on project targets" OFF)

# Validate mutually exclusive sanitizer, benchmark, and fuzzer combinations
if(NWS_ENABLE_SANITIZERS AND NWS_ENABLE_THREAD_SANITIZER)
    message(FATAL_ERROR "NWS_ENABLE_SANITIZERS and NWS_ENABLE_THREAD_SANITIZER cannot be enabled together.")
endif()

if(NWS_BUILD_BENCHMARKS AND (NWS_ENABLE_SANITIZERS OR NWS_ENABLE_THREAD_SANITIZER))
    message(FATAL_ERROR "NWS_BUILD_BENCHMARKS cannot be combined with sanitizers.")
endif()

if(NWS_BUILD_FUZZERS)
    if(MSVC)
        message(FATAL_ERROR "NWS_BUILD_FUZZERS requires LLVM Clang; MSVC is not supported.")
    endif()
    if(NOT CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
        message(FATAL_ERROR "NWS_BUILD_FUZZERS requires LLVM Clang (found ${CMAKE_CXX_COMPILER_ID}).")
    endif()
    if(NWS_ENABLE_THREAD_SANITIZER)
        message(FATAL_ERROR "NWS_BUILD_FUZZERS cannot be combined with NWS_ENABLE_THREAD_SANITIZER.")
    endif()
    if(NWS_BUILD_BENCHMARKS)
        message(FATAL_ERROR "NWS_BUILD_FUZZERS cannot be combined with NWS_BUILD_BENCHMARKS.")
    endif()

    include(CMakePushCheckState)
    include(CheckCXXSourceCompiles)
    cmake_push_check_state(RESET)
    set(CMAKE_REQUIRED_FLAGS "-fsanitize=fuzzer,address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=all")
    set(CMAKE_REQUIRED_LINK_OPTIONS "-fsanitize=fuzzer,address,undefined")
    check_cxx_source_compiles("
#include <cstddef>
#include <cstdint>
extern \"C\" int LLVMFuzzerTestOneInput(const std::uint8_t*, std::size_t) { return 0; }
" NWS_HAS_LIBFUZZER)
    cmake_pop_check_state()
    if(NOT NWS_HAS_LIBFUZZER)
        message(FATAL_ERROR "Selected Clang toolchain cannot link -fsanitize=fuzzer,address,undefined.")
    endif()
endif()

# Project warning policy applied only to nws-cpp targets (never third-party deps)
function(nws_apply_warnings target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4)
        if(NWS_WARNINGS_AS_ERRORS)
            target_compile_options(${target} PRIVATE /WX)
        endif()
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic -Wno-missing-field-initializers)
        if(NWS_WARNINGS_AS_ERRORS)
            target_compile_options(${target} PRIVATE -Werror)
        endif()
    endif()
endfunction()

# Enable LTO if requested and supported (disabled under fuzzing instrumentation)
if(NWS_ENABLE_LTO AND NOT NWS_BUILD_FUZZERS)
    include(CheckIPOSupported)
    check_ipo_supported(RESULT LTO_SUPPORTED OUTPUT LTO_ERROR)
    if(LTO_SUPPORTED)
        set(CMAKE_INTERPROCEDURAL_OPTIMIZATION_RELEASE ON)
        message(STATUS "LTO enabled for Release builds")
    else()
        message(WARNING "LTO not supported: ${LTO_ERROR}")
    endif()
endif()

# Native tuning is opt-in; distributed binaries keep the compiler's baseline.
if(NWS_NATIVE_ARCH AND NOT MSVC)
    add_compile_options(-march=native)
endif()

# Sanitizer and fuzzer instrumentation
if(NWS_ENABLE_SANITIZERS)
    if(MSVC)
        message(FATAL_ERROR "NWS_ENABLE_SANITIZERS is only supported on GCC and Clang.")
    endif()
    add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=all)
    add_link_options(-fsanitize=address,undefined)
    message(STATUS "Sanitizers enabled (ASan + UBSan, non-recoverable)")
endif()

if(NWS_ENABLE_THREAD_SANITIZER)
    if(MSVC)
        message(FATAL_ERROR "NWS_ENABLE_THREAD_SANITIZER is only supported on GCC and Clang.")
    endif()
    add_compile_options(-fsanitize=thread -fno-omit-frame-pointer -fno-sanitize-recover=all)
    add_link_options(-fsanitize=thread)
    message(STATUS "ThreadSanitizer enabled (non-recoverable)")
endif()

if(NWS_BUILD_FUZZERS)
    if(NWS_ENABLE_SANITIZERS)
        add_compile_options(-fsanitize=fuzzer-no-link)
    else()
        add_compile_options(-fsanitize=fuzzer-no-link,address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=all)
        add_link_options(-fsanitize=address,undefined)
    endif()
    message(STATUS "Clang libFuzzer instrumentation enabled")
endif()

# Code coverage support
if(NWS_ENABLE_COVERAGE)
    add_compile_options(--coverage -fprofile-arcs -ftest-coverage)
    add_link_options(--coverage)
    message(STATUS "Code coverage enabled")
endif()

# Find dependencies
find_package(CURL 7.85 REQUIRED)

include(FetchContent)

# Glaze is an implementation-only JSON dependency (MIT).
FetchContent_Declare(
    glaze
    EXCLUDE_FROM_ALL
    SYSTEM
    URL https://github.com/stephenberry/glaze/archive/refs/tags/v9.1.0.tar.gz
    URL_HASH SHA256=55f8a675397c505f9bee6c160e1c26b0085868f185d04d7a7727531fdbff4bd4
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
FetchContent_MakeAvailable(glaze)

# Include directories
include_directories(${PROJECT_SOURCE_DIR}/include)

# Add subdirectories
add_subdirectory(src)

if(NWS_BUILD_TESTS)
    FetchContent_Declare(
        googletest
        EXCLUDE_FROM_ALL
        SYSTEM
        URL https://github.com/google/googletest/archive/refs/tags/v1.18.0.tar.gz
        URL_HASH SHA256=6e3191c1455468b3fc35a417fb565c1c5071aee1b7e7f85e30cf48a98d37d8b5
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    )
    set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
    FetchContent_MakeAvailable(googletest)
    enable_testing()
    add_subdirectory(tests)
endif()

if(NWS_BUILD_FUZZERS)
    add_subdirectory(tests/fuzz)
endif()

if(NWS_BUILD_EXAMPLES)
    add_subdirectory(examples)
endif()

if(NWS_BUILD_CLI)
    add_subdirectory(apps)
endif()

if(NWS_BUILD_BENCHMARKS)
    set(BENCHMARK_ENABLE_TESTING OFF CACHE BOOL "" FORCE)
    set(BENCHMARK_ENABLE_INSTALL OFF CACHE BOOL "" FORCE)
    set(BENCHMARK_ENABLE_GTEST_TESTS OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(
        benchmark
        EXCLUDE_FROM_ALL
        SYSTEM
        URL https://github.com/google/benchmark/archive/refs/tags/v1.10.0.tar.gz
        URL_HASH SHA256=acc5c7c0fbed855c4aaa2d7c3c36fb82b0c15c28f4e151e3f679c2fc0aa404af
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    )
    FetchContent_MakeAvailable(benchmark)
    add_subdirectory(benchmarks)
endif()

# Install targets (guarded against instrumented sanitizer/fuzzer/coverage builds)
if(NWS_BUILD_FUZZERS OR NWS_ENABLE_SANITIZERS OR NWS_ENABLE_THREAD_SANITIZER OR NWS_ENABLE_COVERAGE)
    install(CODE "message(FATAL_ERROR \"Installing an instrumented build is not supported.\")")
else()
    set(NWS_INSTALL_CMAKEDIR "${CMAKE_INSTALL_LIBDIR}/cmake/nws")

    install(TARGETS nws_core nws_http nws_models nws_api nws
        EXPORT nwsTargets
        ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
        LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
        RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
        INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
    )
    install(DIRECTORY include/nws DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})

    configure_package_config_file(
        ${CMAKE_CURRENT_SOURCE_DIR}/cmake/nwsConfig.cmake.in
        ${CMAKE_CURRENT_BINARY_DIR}/nwsConfig.cmake
        INSTALL_DESTINATION ${NWS_INSTALL_CMAKEDIR}
    )
    write_basic_package_version_file(
        ${CMAKE_CURRENT_BINARY_DIR}/nwsConfigVersion.cmake
        VERSION ${PROJECT_VERSION}
        COMPATIBILITY SameMajorVersion
    )
    export(EXPORT nwsTargets
        FILE ${CMAKE_CURRENT_BINARY_DIR}/nwsTargets.cmake
        NAMESPACE nws::
    )
    install(EXPORT nwsTargets
        FILE nwsTargets.cmake
        NAMESPACE nws::
        DESTINATION ${NWS_INSTALL_CMAKEDIR}
    )
    install(FILES
        ${CMAKE_CURRENT_BINARY_DIR}/nwsConfig.cmake
        ${CMAKE_CURRENT_BINARY_DIR}/nwsConfigVersion.cmake
        DESTINATION ${NWS_INSTALL_CMAKEDIR}
    )
endif()

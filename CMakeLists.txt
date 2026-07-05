# ---------------------------------------------------------------------------
# myjq — a hand-written JSON parser and jq-style query tool (C++17)
#
# This CMakeLists produces:
#   * libmyjq        — the parsing/query engine as a static library
#   * myjq           — the command-line executable
#   * myjq_tests     — the Catch2 test suite (fetched via FetchContent)
#   * myjq_bench     — an optional throughput benchmark harness
#
# We keep the engine in a library so that both the CLI and the tests can link
# against exactly the same code — the tests never re-compile the sources with
# different flags, which keeps behaviour identical between `myjq` and the suite.
# ---------------------------------------------------------------------------
cmake_minimum_required(VERSION 3.14)   # 3.14 is the first version with a
                                       # stable FetchContent_MakeAvailable.

project(myjq
    VERSION 1.0.0
    DESCRIPTION "Hand-written JSON parser and jq-style query CLI"
    LANGUAGES CXX)

# --- Global language settings ----------------------------------------------
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)   # hard-fail rather than silently drop to C++14
set(CMAKE_CXX_EXTENSIONS OFF)         # use -std=c++17, not -std=gnu++17

# Default to a Release build if the user did not pick one, so the benchmark
# numbers are meaningful out of the box.
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

# Warnings-as-signal. We keep them loud because this is meant to read like a
# code-review-ready project; they are not turned into errors so the build never
# breaks on a pedantic compiler difference.
if(MSVC)
    add_compile_options(/W4 /permissive-)
else()
    add_compile_options(-Wall -Wextra -Wpedantic)
endif()

# On MinGW, statically link the GCC/C++/pthread runtimes so the produced
# executables carry no dependency on libstdc++-6.dll / libgcc_s_*.dll. Besides
# making the binaries trivially distributable, this is a correctness safeguard:
# a dynamically-linked exe will happily load a *different, ABI-incompatible*
# libstdc++ that happens to sit earlier on the system PATH (e.g. a stray older
# MinGW install), which silently corrupts the heap at runtime. Static linking
# removes that class of failure entirely. Applied via add_link_options so it
# affects the executables defined below (it is a no-op for static libraries).
if(MINGW)
    add_link_options(-static -static-libgcc -static-libstdc++)
endif()

# --- The engine library ----------------------------------------------------
add_library(myjq_lib
    src/json_value.cpp
    src/lexer.cpp
    src/parser.cpp
    src/printer.cpp
    src/query.cpp
    src/cli.cpp)

target_include_directories(myjq_lib PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)

# --- The CLI executable ----------------------------------------------------
add_executable(myjq src/main.cpp)
target_link_libraries(myjq PRIVATE myjq_lib)

# --- Tests (Catch2 via FetchContent) ---------------------------------------
# Catch2 is the ONLY permitted third-party dependency. It is a test framework,
# not a parsing library, so it does not violate the "no external parser" rule.
option(MYJQ_BUILD_TESTS "Build the Catch2 test suite" ON)
if(MYJQ_BUILD_TESTS)
    include(FetchContent)
    FetchContent_Declare(
        Catch2
        GIT_REPOSITORY https://github.com/catchorg/Catch2.git
        GIT_TAG        v3.5.2)   # pinned so builds are reproducible
    FetchContent_MakeAvailable(Catch2)

    add_executable(myjq_tests
        tests/test_lexer.cpp
        tests/test_parser.cpp
        tests/test_printer.cpp
        tests/test_query.cpp
        tests/test_roundtrip.cpp)
    target_link_libraries(myjq_tests PRIVATE myjq_lib Catch2::Catch2WithMain)

    enable_testing()
    # Catch2's CMake integration registers each TEST_CASE with CTest.
    list(APPEND CMAKE_MODULE_PATH ${catch2_SOURCE_DIR}/extras)
    include(Catch)
    catch_discover_tests(myjq_tests)
endif()

# --- Benchmark (optional) --------------------------------------------------
option(MYJQ_BUILD_BENCH "Build the throughput benchmark harness" ON)
if(MYJQ_BUILD_BENCH)
    add_executable(myjq_bench bench/bench.cpp)
    target_link_libraries(myjq_bench PRIVATE myjq_lib)
endif()

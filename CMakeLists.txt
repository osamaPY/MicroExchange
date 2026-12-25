cmake_minimum_required(VERSION 3.20)
project(MicroExchange VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

enable_testing()

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    set(MICROEXCHANGE_WARNINGS -Wall -Wextra -Wpedantic -Werror)
elseif(MSVC)
    set(MICROEXCHANGE_WARNINGS /W4 /WX)
else()
    set(MICROEXCHANGE_WARNINGS "")
endif()

add_library(microexchange src/order_book.cpp src/replay.cpp)
target_include_directories(microexchange PUBLIC include)
target_compile_options(microexchange PRIVATE ${MICROEXCHANGE_WARNINGS})

add_executable(microexchange_demo examples/demo.cpp)
target_link_libraries(microexchange_demo PRIVATE microexchange)
target_compile_options(microexchange_demo PRIVATE ${MICROEXCHANGE_WARNINGS})

add_executable(microexchange_replay examples/replay.cpp)
target_link_libraries(microexchange_replay PRIVATE microexchange)
target_compile_options(microexchange_replay PRIVATE ${MICROEXCHANGE_WARNINGS})

option(MICROEXCHANGE_BUILD_TESTS "Build the test suite" ON)
if(MICROEXCHANGE_BUILD_TESTS)
    include(FetchContent)
    FetchContent_Declare(
        googletest
        URL https://github.com/google/googletest/archive/refs/tags/v1.14.0.tar.gz
    )
    set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
    FetchContent_MakeAvailable(googletest)

    add_executable(microexchange_tests tests/test_order_book.cpp tests/test_replay.cpp)
    target_link_libraries(microexchange_tests PRIVATE microexchange GTest::gtest_main)
    target_compile_options(microexchange_tests PRIVATE ${MICROEXCHANGE_WARNINGS})
    add_test(NAME microexchange_tests COMMAND microexchange_tests)
endif()

option(MICROEXCHANGE_BUILD_BENCHMARKS "Build the benchmark suite" ON)
if(MICROEXCHANGE_BUILD_BENCHMARKS)
    add_executable(microexchange_bench benchmarks/bench_order_book.cpp)
    target_link_libraries(microexchange_bench PRIVATE microexchange)
    target_compile_options(microexchange_bench PRIVATE ${MICROEXCHANGE_WARNINGS})
endif()

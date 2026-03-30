cmake_minimum_required(VERSION 3.14)
project(spsc_queue VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

add_library(spsc_queue INTERFACE)
target_include_directories(spsc_queue INTERFACE
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
)

option(SPSC_QUEUE_BUILD_TESTS "Build tests" ON)
option(SPSC_QUEUE_BUILD_BENCH "Build benchmarks" ON)
option(SPSC_QUEUE_CLANG_TIDY "Run clang-tidy during build" OFF)

if(SPSC_QUEUE_CLANG_TIDY)
    set(CMAKE_CXX_CLANG_TIDY clang-tidy)
endif()

if(SPSC_QUEUE_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

if(SPSC_QUEUE_BUILD_BENCH)
    add_subdirectory(bench)
endif()

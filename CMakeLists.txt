cmake_minimum_required(VERSION 3.14)
project(spsc_ring VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_library(spsc_ring INTERFACE)
target_include_directories(spsc_ring INTERFACE
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
)

option(SPSC_RING_BUILD_TESTS "Build tests" ON)
option(SPSC_RING_BUILD_BENCH "Build benchmarks" ON)

if(SPSC_RING_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

if(SPSC_RING_BUILD_BENCH)
    add_subdirectory(bench)
endif()

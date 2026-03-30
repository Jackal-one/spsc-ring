cmake_minimum_required(VERSION 3.14)
project(spsc_byte_queue VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 14)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

add_library(spsc_byte_queue INTERFACE)
target_include_directories(spsc_byte_queue INTERFACE
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
)

option(MGC_BUILD_TESTS "Build tests" ON)
option(MGC_BUILD_BENCH "Build benchmarks" ON)
option(MGC_CLANG_TIDY "Run clang-tidy during build" OFF)

if(MGC_CLANG_TIDY)
    set(CMAKE_CXX_CLANG_TIDY clang-tidy)
endif()

if(MGC_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

if(MGC_BUILD_BENCH)
    add_subdirectory(bench)
endif()

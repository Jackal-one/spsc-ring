add_executable(spsc_bench spsc_bench.cc)
target_link_libraries(spsc_bench PRIVATE spsc_byte_queue)
target_compile_options(spsc_bench PRIVATE -O3 -march=native -DNDEBUG)
target_include_directories(spsc_bench PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

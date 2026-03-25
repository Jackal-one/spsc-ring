include(FetchContent)

FetchContent_Declare(doctest
    GIT_REPOSITORY https://github.com/doctest/doctest.git
    GIT_TAG v2.4.11
)
FetchContent_MakeAvailable(doctest)

add_executable(spsc_ring_test spsc_ring_test.cpp)
target_link_libraries(spsc_ring_test PRIVATE spsc_ring doctest::doctest)

option(SPSC_RING_SANITIZER "Build with sanitizers (asan, tsan, ubsan)" "")
if(SPSC_RING_SANITIZER)
    target_compile_options(spsc_ring_test PRIVATE -fsanitize=${SPSC_RING_SANITIZER} -fno-omit-frame-pointer)
    target_link_options(spsc_ring_test PRIVATE -fsanitize=${SPSC_RING_SANITIZER})
endif()

enable_testing()
add_test(NAME spsc_ring_test COMMAND spsc_ring_test)

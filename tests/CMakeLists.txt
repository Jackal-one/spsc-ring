include(FetchContent)

FetchContent_Declare(doctest
    GIT_REPOSITORY https://github.com/doctest/doctest.git
    GIT_TAG v2.4.11
)
FetchContent_MakeAvailable(doctest)

add_executable(spsc_queue_test spsc_queue_test.cpp)
target_link_libraries(spsc_queue_test PRIVATE spsc_queue doctest::doctest)

option(SPSC_QUEUE_SANITIZER "Build with sanitizers (asan, tsan, ubsan)" "")
if(SPSC_QUEUE_SANITIZER)
    target_compile_options(spsc_queue_test PRIVATE -fsanitize=${SPSC_QUEUE_SANITIZER} -fno-omit-frame-pointer)
    target_link_options(spsc_queue_test PRIVATE -fsanitize=${SPSC_QUEUE_SANITIZER})
endif()

add_test(NAME spsc_queue_test COMMAND spsc_queue_test)

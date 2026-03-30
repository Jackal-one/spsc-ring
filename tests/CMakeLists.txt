include(FetchContent)

FetchContent_Declare(doctest
    GIT_REPOSITORY https://github.com/doctest/doctest.git
    GIT_TAG v2.4.11
)
FetchContent_MakeAvailable(doctest)

add_executable(spsc_byte_queue_test spsc_byte_queue_test.cpp)
target_link_libraries(spsc_byte_queue_test PRIVATE spsc_byte_queue doctest::doctest)

option(MGC_SANITIZER "Build with sanitizers (asan, tsan, ubsan)" "")
if(MGC_SANITIZER)
    target_compile_options(spsc_byte_queue_test PRIVATE -fsanitize=${MGC_SANITIZER} -fno-omit-frame-pointer)
    target_link_options(spsc_byte_queue_test PRIVATE -fsanitize=${MGC_SANITIZER})
endif()

add_test(NAME spsc_byte_queue_test COMMAND spsc_byte_queue_test)

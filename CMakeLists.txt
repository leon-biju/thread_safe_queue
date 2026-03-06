cmake_minimum_required(VERSION 4.1)
project(thread_safe_queue)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -fsanitize=thread")

include(FetchContent)

FetchContent_Declare(
        googletest
        URL https://github.com/google/googletest/archive/refs/tags/v1.17.0.zip
)
FetchContent_MakeAvailable(googletest)

enable_testing()

add_library( thread_safe_queue_lib INTERFACE )
target_include_directories(thread_safe_queue_lib
        INTERFACE ${CMAKE_CURRENT_SOURCE_DIR})

add_executable(thread_safe_queue main.cpp)
target_link_libraries(thread_safe_queue thread_safe_queue_lib)

add_executable(thread_safe_queue_tests tests/test_queue.cpp)
target_link_libraries(thread_safe_queue_tests
        thread_safe_queue_lib
        GTest::gtest_main
)

include(GoogleTest)
gtest_discover_tests(thread_safe_queue_tests)
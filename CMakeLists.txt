cmake_minimum_required(VERSION 3.20)
project(gecko VERSION 0.2.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(CURL QUIET)
if(NOT CURL_FOUND)
    include(FetchContent)
    set(BUILD_CURL_EXE OFF CACHE BOOL "" FORCE)
    set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
    set(BUILD_TESTING OFF CACHE BOOL "" FORCE)
    set(CURL_DISABLE_TESTS ON CACHE BOOL "" FORCE)
    set(HTTP_ONLY ON CACHE BOOL "" FORCE)
    set(CURL_USE_LIBPSL OFF CACHE BOOL "" FORCE)
    set(USE_LIBIDN2 OFF CACHE BOOL "" FORCE)
    set(CURL_USE_LIBSSH2 OFF CACHE BOOL "" FORCE)
    set(CURL_ZLIB OFF CACHE BOOL "" FORCE)
    set(CURL_BROTLI OFF CACHE BOOL "" FORCE)
    set(CURL_ZSTD OFF CACHE BOOL "" FORCE)
    set(BUILD_LIBCURL_DOCS OFF CACHE BOOL "" FORCE)
    set(ENABLE_CURL_MANUAL OFF CACHE BOOL "" FORCE)
    if(WIN32)
        set(CURL_USE_SCHANNEL ON CACHE BOOL "" FORCE)
    endif()
    FetchContent_Declare(
        curl
        URL https://github.com/curl/curl/releases/download/curl-8_11_1/curl-8.11.1.tar.gz
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    )
    FetchContent_MakeAvailable(curl)
endif()

find_package(Threads REQUIRED)

add_executable(gecko
    src/main.cpp
    src/cli.cpp
    src/http_client.cpp
    src/load_test.cpp
    src/metrics.cpp
    src/reporter.cpp
)

target_include_directories(gecko PRIVATE include)
target_link_libraries(gecko PRIVATE CURL::libcurl Threads::Threads)

install(TARGETS gecko RUNTIME DESTINATION bin)

enable_testing()
add_executable(metrics_tests
    tests/metrics_tests.cpp
    src/cli.cpp
    src/metrics.cpp
    src/reporter.cpp
)
target_include_directories(metrics_tests PRIVATE include)
add_test(NAME metrics_tests COMMAND metrics_tests)

add_executable(integration_tests
    tests/integration_tests.cpp
    src/cli.cpp
    src/http_client.cpp
    src/load_test.cpp
    src/metrics.cpp
    src/reporter.cpp
)
target_include_directories(integration_tests PRIVATE include)
target_link_libraries(integration_tests PRIVATE CURL::libcurl Threads::Threads)
if(WIN32)
    target_link_libraries(integration_tests PRIVATE ws2_32)
endif()
add_test(NAME integration_tests COMMAND integration_tests)

cmake_minimum_required(VERSION 3.24)
project(net_telemetry_collector LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
add_compile_options(-Wall -Wextra)

# Counts which lines the tests run. Off by default, so the normal build does
# not change. Without optimization, every line keeps its own count.
option(ENABLE_COVERAGE "Build with coverage flags for gcovr" OFF)
if(ENABLE_COVERAGE)
    add_compile_options(--coverage -O0)
    add_link_options(--coverage)
endif()

# Pure logic without file, network or clock access, so the tests can control
# every input.
add_library(net_dev_parser STATIC src/net_dev_parser.cpp)
target_include_directories(net_dev_parser PUBLIC src)

add_library(probe_logic STATIC
    src/histogram.cpp
    src/probe_tracker.cpp
    src/targets.cpp
)
target_include_directories(probe_logic PUBLIC src)

add_library(metrics STATIC src/metrics.cpp)
target_link_libraries(metrics PUBLIC net_dev_parser probe_logic)

find_package(Threads REQUIRED)
add_executable(collector
    src/main.cpp
    src/config.cpp
    src/file_reader.cpp
    src/http_server.cpp
    src/icmp_socket.cpp
    src/prober.cpp
)
target_link_libraries(collector PRIVATE metrics net_dev_parser probe_logic Threads::Threads)

enable_testing()
function(add_unit_test name library)
    add_executable(${name}_test tests/${name}_test.cpp)
    target_link_libraries(${name}_test PRIVATE ${library})
    add_test(NAME ${name} COMMAND ${name}_test)
endfunction()

add_unit_test(net_dev_parser net_dev_parser)
add_unit_test(histogram probe_logic)
add_unit_test(metrics metrics)
add_unit_test(probe_tracker probe_logic)
add_unit_test(targets probe_logic)

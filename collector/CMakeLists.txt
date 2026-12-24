cmake_minimum_required(VERSION 3.24)
project(net_telemetry_collector LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
add_compile_options(-Wall -Wextra)

# The parser is its own library, so the tests can link it without the file
# reading and HTTP code.
add_library(net_dev_parser STATIC src/net_dev_parser.cpp)
target_include_directories(net_dev_parser PUBLIC src)

add_executable(collector
    src/main.cpp
    src/file_reader.cpp
    src/http_server.cpp
    src/metrics.cpp
)
target_link_libraries(collector PRIVATE net_dev_parser)

enable_testing()
add_executable(net_dev_parser_test tests/net_dev_parser_test.cpp)
target_link_libraries(net_dev_parser_test PRIVATE net_dev_parser)
add_test(NAME net_dev_parser COMMAND net_dev_parser_test)

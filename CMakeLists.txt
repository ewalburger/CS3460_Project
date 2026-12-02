cmake_minimum_required(VERSION 3.22)
project(flow_monitor LANGUAGES CXX)

find_package(PkgConfig REQUIRED)
pkg_check_modules(PCAP REQUIRED IMPORTED_TARGET libpcap)


add_library(flow_monitor_lib STATIC
    src/network_interface_manager.cpp
    src/pcap_capture.cpp
    src/packet_parser.cpp
    src/report_formatter.cpp
    src/flow_aggregator.cpp
    src/report_configuration.cpp
    src/flow_monitor.cpp
    src/sort_strategy.cpp
)
target_include_directories(flow_monitor_lib PUBLIC src)
target_compile_features(flow_monitor_lib PUBLIC cxx_std_20)
target_link_libraries(flow_monitor_lib PUBLIC PkgConfig::PCAP)


add_executable(flow_monitor src/main.cpp)
target_link_libraries(flow_monitor PRIVATE flow_monitor_lib)


enable_testing()
include(GoogleTest)

set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
add_subdirectory(
    "${CMAKE_CURRENT_SOURCE_DIR}/../googletest"
    "${CMAKE_CURRENT_BINARY_DIR}/googletest-build"
)

add_executable(flow_monitor_tests
    tests/packet_parser_test.cpp
    tests/flow_aggregator_test.cpp
    tests/report_formatter_test.cpp
    tests/packet_queue_test.cpp
    tests/flow_monitor_test.cpp
)
target_link_libraries(flow_monitor_tests PRIVATE flow_monitor_lib GTest::gtest_main)
gtest_discover_tests(flow_monitor_tests)
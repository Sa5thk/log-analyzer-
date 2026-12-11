cmake_minimum_required(VERSION 3.10)
project(LogAnalyzer CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

add_library(loglib
  src/LogEntry.cpp src/LogParser.cpp src/LogDatabase.cpp src/Filter.cpp
  src/Analyzer.cpp src/Profiler.cpp src/Cli.cpp)
target_include_directories(loglib PUBLIC include)
if(MSVC)
  target_compile_options(loglib PRIVATE /W4)
else()
  target_compile_options(loglib PRIVATE -Wall -Wextra -Wpedantic)
endif()
if(WIN32)
  target_link_libraries(loglib PUBLIC psapi)
endif()

add_executable(loganalyzer src/main.cpp)
target_link_libraries(loganalyzer loglib)

add_executable(loggen tools/log_generator.cpp)
target_link_libraries(loggen loglib)

enable_testing()
add_executable(tests tests/test_basic.cpp)
target_link_libraries(tests loglib)
add_test(NAME basic COMMAND tests)

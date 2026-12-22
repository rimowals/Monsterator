cmake_minimum_required(VERSION 3.16)
project(Monsterator CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_library(mon_core STATIC core/src/arp.cpp)
target_include_directories(mon_core PUBLIC core/include)
if(MSVC)
  target_compile_options(mon_core PRIVATE /W4)
else()
  target_compile_options(mon_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

enable_testing()
add_executable(test_arp tests/test_arp.cpp)
target_link_libraries(test_arp PRIVATE mon_core)
add_test(NAME arp COMMAND test_arp)

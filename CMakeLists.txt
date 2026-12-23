cmake_minimum_required(VERSION 3.16)
project(Monsterator CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()

add_library(mon_core STATIC core/src/arp.cpp core/src/osc.cpp core/src/filter.cpp
            core/src/patch.cpp core/src/synth.cpp core/src/fx.cpp)
target_include_directories(mon_core PUBLIC core/include)
if(MSVC)
  add_compile_definitions(_USE_MATH_DEFINES)
  add_compile_options(/W4 /utf-8)
else()
  target_compile_options(mon_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

enable_testing()
foreach(t arp dsp fx)
  add_executable(test_${t} tests/test_${t}.cpp)
  target_link_libraries(test_${t} PRIVATE mon_core)
  add_test(NAME ${t} COMMAND test_${t})
endforeach()

add_executable(monrender host/monrender.cpp)
target_link_libraries(monrender PRIVATE mon_core)

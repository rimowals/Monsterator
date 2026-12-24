# Firmware STM32H7S78-DK (Appli, XIP z zewnetrznej flash). Boot: ten sam co w SeqH7.
#   cmake -S firmware -B build/fw -DCMAKE_TOOLCHAIN_FILE=arm-gcc.cmake && cmake --build build/fw
cmake_minimum_required(VERSION 3.16)
project(MonsteratorFw C CXX ASM)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()
set(CMAKE_C_FLAGS_RELEASE "-O2")
set(CMAKE_CXX_FLAGS_RELEASE "-O3")

file(GLOB HAL vendor/hal/Src/*.c)
file(GLOB CORE ../core/src/*.cpp)
file(GLOB PORT port/*.c port/wm8904/*.c)
file(GLOB FATFS vendor/fatfs/*.c)
file(GLOB APP src/*.c src/*.cpp src/*.s)
file(GLOB_RECURSE TUSB vendor/tinyusb/src/host/*.c vendor/tinyusb/src/common/*.c vendor/tinyusb/src/portable/*.c)
add_executable(monsterator.elf ${APP} ${PORT} ${CORE} ${HAL} ${FATFS} ${TUSB} vendor/tinyusb/src/tusb.c vendor/tinyusb/src/class/midi/midi_host.c)
target_include_directories(monsterator.elf PRIVATE src port ../core/include vendor/tinyusb/src)
target_include_directories(monsterator.elf SYSTEM PRIVATE vendor/fatfs vendor/hal/Inc vendor/cmsis/Include vendor/cmsis/Device/Include)
target_compile_definitions(monsterator.elf PRIVATE USE_HAL_DRIVER STM32H7S7xx)
target_compile_options(monsterator.elf PRIVATE -ffunction-sections -fdata-sections -g
  $<$<COMPILE_LANGUAGE:CXX>:-ffast-math -fno-exceptions -fno-rtti -fno-threadsafe-statics -Wall -Wextra -Wdouble-promotion>)
target_link_options(monsterator.elf PRIVATE -T${CMAKE_CURRENT_SOURCE_DIR}/monsterator.ld -Wl,--gc-sections -Wl,-Map=monsterator.map
  --specs=nano.specs -Wl,--print-memory-usage)
target_link_libraries(monsterator.elf PRIVATE m)
add_custom_command(TARGET monsterator.elf POST_BUILD COMMAND ${CMAKE_OBJCOPY} -O binary $<TARGET_FILE:monsterator.elf> monsterator.bin)

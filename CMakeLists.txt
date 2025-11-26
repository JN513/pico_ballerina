cmake_minimum_required(VERSION 3.13)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

include("$ENV{PICO_SDK_PATH}/external/pico_sdk_import.cmake")
include("$ENV{PICO_EXTRAS_PATH}/external/pico_extras_import.cmake")

project(pico_ballerina)

set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)

SET(FREERTOS_KERNEL_PATH ${CMAKE_CURRENT_SOURCE_DIR}/lib/FreeRTOS-Kernel)
include(${FREERTOS_KERNEL_PATH}/portable/ThirdParty/GCC/RP2040/FreeRTOS_Kernel_import.cmake)

pico_sdk_init()

add_subdirectory(lib/pico_audio_i2s_32b/src/pico_audio_32b pico_audio_32b)
add_subdirectory(lib/pico_audio_i2s_32b pico_audio_i2s_32b)
add_executable(pico_ballerina
    src/main.c
    src/encoder.c
    )

# pull in common dependencies
target_link_libraries(pico_ballerina PUBLIC
    pico_stdlib
    pico_multicore
    pico_audio_32b
    pico_audio_i2s_32b
    FreeRTOS-Kernel
    FreeRTOS-Kernel-Heap4
)

target_include_directories(pico_audio_i2s_32b INTERFACE
    ${CMAKE_CURRENT_LIST_DIR}/src/include
    src/
    lib/FreeRTOS-Kernel/include
    lib/FreeRTOS-Kernel/portable/ThirdParty/GCC/RP2040/include
)

pico_enable_stdio_usb(pico_ballerina 1)

# create map/bin/hex file etc.
pico_add_extra_outputs(pico_ballerina)
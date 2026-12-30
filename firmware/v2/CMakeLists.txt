# SPDX-License-Identifier: AGPL-3.0-only
cmake_minimum_required(VERSION 3.20)
include("${PICO_SDK_PATH}/pico_sdk_init.cmake")
project(picokeys2 C CXX ASM)
set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
pico_sdk_init()

file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/crypto_sources.txt" crypto_src)
list(TRANSFORM crypto_src PREPEND "${PK_MBEDTLS_PATH}/library/")
add_library(pkcrypto STATIC ${crypto_src})
target_include_directories(pkcrypto PUBLIC "${PK_MBEDTLS_PATH}/include" "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_definitions(pkcrypto PUBLIC MBEDTLS_CONFIG_FILE="pk_mbedtls.h")
set(core cbor.c crypto.c vault.c pin.c ctap.c hid.c)
set(board platform.c device.c usb_descriptors.c)
add_executable(picokeys2 ${core} ${board})
target_link_libraries(picokeys2 PRIVATE pkcrypto pico_stdlib pico_unique_id hardware_flash
                      hardware_sync hardware_timer tinyusb_device)
set_source_files_properties(${core} ${board} PROPERTIES COMPILE_OPTIONS "-Wall;-Wextra;-Werror;-fstack-usage")
# A single 32 KiB main stack, separated from newlib's heap. No core 1.
target_compile_definitions(picokeys2 PRIVATE PICO_STACK_SIZE=32768 PICO_USE_STACK_GUARDS=1)
target_link_options(picokeys2 PRIVATE
    "-Wl,--defsym=RAM_LENGTH=0x78000"
    "-Wl,--defsym=SCRATCH_Y_ORIGIN=0x20078000"
    "-Wl,--defsym=SCRATCH_Y_LENGTH=0x8000")
foreach(target pkcrypto picokeys2)
    target_compile_options(${target} PRIVATE "-ffile-prefix-map=${PK_PREFIX}=/picokeys"
        "-ffile-prefix-map=${CMAKE_CURRENT_SOURCE_DIR}=/picokeys/src")
endforeach()
pico_enable_stdio_uart(picokeys2 0)
pico_enable_stdio_usb(picokeys2 0)
pico_set_program_name(picokeys2 "PicoKeys 2")
pico_set_program_version(picokeys2 "2.0.0-dev.1")
pico_add_extra_outputs(picokeys2)

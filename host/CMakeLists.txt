# PC build of core/ with the same CMSIS-DSP sources as the firmware.
#   cmake -S host -B host/build -G Ninja -DCMAKE_C_COMPILER=gcc
#   cmake --build host/build && ctest --test-dir host/build --output-on-failure
cmake_minimum_required(VERSION 3.22)
project(rt60_host C)

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

set(ROOT ${CMAKE_CURRENT_SOURCE_DIR}/..)
set(CMSIS_DSP_DIR ${ROOT}/firmware/third_party/CMSIS-DSP)

# CMSIS-DSP, generic C paths (__GNUC_PYTHON__ = host build without CMSIS-Core).
# Only the single source files we use: the bundle files (TransformFunctions.c
# etc.) also hold MFCC and others whose dependencies MinGW's linker wants.
set(D ${CMSIS_DSP_DIR}/Source)
add_library(cmsis_dsp_host STATIC
    ${D}/TransformFunctions/arm_rfft_fast_f32.c
    ${D}/TransformFunctions/arm_rfft_fast_init_f32.c
    ${D}/TransformFunctions/arm_cfft_f32.c
    ${D}/TransformFunctions/arm_cfft_init_f32.c
    ${D}/TransformFunctions/arm_cfft_radix8_f32.c
    ${D}/TransformFunctions/arm_bitreversal2.c
    ${D}/CommonTables/arm_common_tables.c
    ${D}/CommonTables/arm_const_structs.c
    ${D}/ComplexMathFunctions/arm_cmplx_mag_squared_f32.c
    ${D}/BasicMathFunctions/arm_mult_f32.c
)
target_include_directories(cmsis_dsp_host
    PUBLIC ${CMSIS_DSP_DIR}/Include
    PRIVATE ${CMSIS_DSP_DIR}/PrivateInclude)
target_compile_definitions(cmsis_dsp_host PUBLIC __GNUC_PYTHON__)
target_compile_options(cmsis_dsp_host PRIVATE -w)

# the core library, exactly the files the firmware uses
file(GLOB CORE_SOURCES ${ROOT}/core/src/*.c)
add_library(rt60core STATIC ${CORE_SOURCES})
target_include_directories(rt60core PUBLIC ${ROOT}/core/inc)
target_compile_options(rt60core PRIVATE -Wall -Wextra -Wpedantic)
target_link_libraries(rt60core PUBLIC cmsis_dsp_host m)

add_executable(rt60_cli rt60_cli.c wav.c)
target_link_libraries(rt60_cli rt60core)

add_executable(test_ilog2 tests/test_ilog2.c)
target_link_libraries(test_ilog2 rt60core)

add_executable(test_rating tests/test_rating.c)
target_link_libraries(test_rating rt60core)

add_executable(test_reference tests/test_reference.c wav.c)
target_include_directories(test_reference PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(test_reference rt60core)

enable_testing()
add_test(NAME ilog2 COMMAND test_ilog2)
add_test(NAME rating COMMAND test_rating)
add_test(NAME reference COMMAND test_reference ${ROOT})

cmake_minimum_required(VERSION 3.22)

#
# This file is generated only once,
# and is not re-generated if converter is called multiple times.
#
# User is free to modify the file as much as necessary
#

# Setup compiler settings
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS ON)


# Define the build type
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE "Debug")
endif()

# Set the project name
set(CMAKE_PROJECT_NAME RoomAcoustics)


# Enable compile command to ease indexing with e.g. clangd
set(CMAKE_EXPORT_COMPILE_COMMANDS TRUE)

# Core project settings
project(${CMAKE_PROJECT_NAME})
message("Build type: " ${CMAKE_BUILD_TYPE})

# Enable CMake support for ASM and C languages
enable_language(C ASM)

# Create an executable object type
add_executable(${CMAKE_PROJECT_NAME})

# Add STM32CubeMX generated sources
add_subdirectory(cmake/stm32cubemx)

# Link directories setup
target_link_directories(${CMAKE_PROJECT_NAME} PRIVATE
    # Add user defined library search paths
)

# Add sources to executable
target_sources(${CMAKE_PROJECT_NAME} PRIVATE
    # Add user sources here
    App/src/app.c
    App/src/mic.c
    App/src/display.c
    App/src/power.c
    # portable RT60 core (also built on the PC in host/)
    ../core/src/ilog2_db.c
    ../core/src/rt60_simple.c
    ../core/src/stft_bands.c
    ../core/src/schroeder.c
    ../core/src/linfit.c
    ../core/src/rating.c

)

# Enable additional warnings:
target_compile_options(${PROJECT_NAME} PRIVATE -Wall -Wextra -Wpedantic)

# Profile with -O2 in Release (overrides the toolchain file's -Os, which
# CubeMX may regenerate). State this optimisation level in the report.
target_compile_options(${PROJECT_NAME} PRIVATE $<$<CONFIG:Release>:-O2>)

# Add include paths
target_include_directories(${CMAKE_PROJECT_NAME} PRIVATE
    # Add user defined include paths
    App/inc
    ../core/inc
)

# Add project symbols (macros)
target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE
    # Add user defined symbols
)

# ---- CMSIS-DSP (git submodule) -------------------------------------------
# Only the function groups we use: rfft (TransformFunctions + CommonTables),
# magnitude (ComplexMath), window multiply (BasicMath).
set(CMSIS_DSP_DIR ${CMAKE_SOURCE_DIR}/third_party/CMSIS-DSP)
add_library(cmsis_dsp STATIC
    ${CMSIS_DSP_DIR}/Source/TransformFunctions/TransformFunctions.c
    ${CMSIS_DSP_DIR}/Source/CommonTables/CommonTables.c
    ${CMSIS_DSP_DIR}/Source/ComplexMathFunctions/ComplexMathFunctions.c
    ${CMSIS_DSP_DIR}/Source/BasicMathFunctions/BasicMathFunctions.c
)
target_include_directories(cmsis_dsp PUBLIC
    ${CMSIS_DSP_DIR}/Include
    ${CMAKE_SOURCE_DIR}/Drivers/CMSIS/Include
    PRIVATE ${CMSIS_DSP_DIR}/PrivateInclude
)
target_compile_definitions(cmsis_dsp PUBLIC ARM_MATH_CM4 __FPU_PRESENT=1U)
target_compile_options(cmsis_dsp PRIVATE -w $<$<CONFIG:Release>:-O2>)

# Add linked libraries
target_link_libraries(${CMAKE_PROJECT_NAME}
    stm32cubemx

    # Add user defined libraries
    cmsis_dsp
)

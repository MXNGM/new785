cmake_minimum_required(VERSION 3.25)

project(new785
    VERSION 0.1.0
    DESCRIPTION "785 - narrow gauge railway simulator on TEngine"
    LANGUAGES C CXX)

if(NOT MSVC)
    message(FATAL_ERROR "For now only MSVC (Visual Studio 2022) is supported.")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set_property(GLOBAL PROPERTY USE_FOLDERS ON)

# All executables and DLLs land next to each other: build/<preset>/bin/<Config>/
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

option(TE_ENABLE_TRACY  "Enable Tracy profiler instrumentation" OFF)
option(TE_ENABLE_ASAN   "Build with AddressSanitizer (/fsanitize=address)" OFF)
option(TE_FORCE_ASSERTS "Keep TE_ASSERT active in optimized builds" OFF)
option(TE_BUILD_TESTS   "Build unit tests" ON)

list(APPEND CMAKE_MODULE_PATH ${CMAKE_CURRENT_SOURCE_DIR}/../cmake)
include(CompilerOptions)
include(Dependencies)

add_subdirectory(engine)
add_subdirectory(game)

if(TE_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

set_property(DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR} PROPERTY VS_STARTUP_PROJECT game785)

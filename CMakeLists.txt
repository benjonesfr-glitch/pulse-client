cmake_minimum_required(VERSION 3.25)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_CXX_VISIBILITY_PRESET hidden)
set(CMAKE_VISIBILITY_INLINES_HIDDEN ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

project(PULSE VERSION 0.1.0 LANGUAGES C CXX)

option(PULSE_CORE_ONLY "Build only the platform-independent PULSE core and tests (no Geode SDK required)" OFF)

# Platform-independent engine: configuration, replay, physics, analytics, editor and plugin logic.
# Everything in pulse_core is standard C++23 with no Geode or Geometry Dash dependency.
file(GLOB_RECURSE PULSE_CORE_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/src/core/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/replay/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/physics/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/analytics/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/editor/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/plugins/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/systems/*.cpp"
)

add_library(pulse_core STATIC ${PULSE_CORE_SOURCES})
target_include_directories(pulse_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_compile_features(pulse_core PUBLIC cxx_std_23)

if (MSVC)
    target_compile_options(pulse_core PRIVATE /W4 /permissive- /utf-8)
else()
    target_compile_options(pulse_core PRIVATE -Wall -Wextra -Wpedantic -Wno-unused-parameter)
endif()

if (PULSE_CORE_ONLY)
    enable_testing()
    add_subdirectory(tests/core)
    return()
endif()

if (NOT DEFINED ENV{GEODE_SDK})
    message(FATAL_ERROR "GEODE_SDK is not defined. Set it to a Geode SDK 6.2.0 checkout, or configure with -DPULSE_CORE_ONLY=ON for the standalone core build.")
endif()

# Geode runtime layer: hooks, UI, overlays and module wiring.
file(GLOB_RECURSE PULSE_GEODE_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/src/main.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/app/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/hooks/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/runtime/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/ui/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/ui/panels/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/modules/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/modules/catalog/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/systems/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/geode/*.cpp"
)

add_library(PULSE SHARED ${PULSE_GEODE_SOURCES})
target_include_directories(PULSE PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
# Geode's setup_geode_mod links with the plain (keyword-less) signature, so this
# call must stay plain too; mixing keyword and plain signatures is a CMake error.
target_link_libraries(PULSE pulse_core)

if (MSVC)
    target_compile_options(PULSE PRIVATE /W4 /permissive- /utf-8 /bigobj)
else()
    target_compile_options(PULSE PRIVATE -Wall -Wextra -Wno-unused-parameter)
endif()

add_subdirectory("$ENV{GEODE_SDK}" "${CMAKE_CURRENT_BINARY_DIR}/geode")

# Resources are embedded in the .geode by the Geode CLI package step.
setup_geode_mod(PULSE)

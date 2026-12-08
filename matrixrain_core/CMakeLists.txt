# Copyright (c) 2026 madalone. matrixrain_core static lib build.
# Pure C++17. No Qt, no Kodi, no GL deps. Both UCR3 (Qt 5) and the Kodi addon
# link this lib via INCLUDEPATH+LIBS (qmake) or target_link_libraries (CMake).
# SPDX-License-Identifier: GPL-3.0-or-later

cmake_minimum_required(VERSION 3.16)
project(matrixrain_core LANGUAGES CXX VERSION 0.1.0)

# Optimised by default, as Kodi's own binary add-ons are built (an unset build type compiles without -O).
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)  # so UCR3 / Kodi addon (.so) can link this

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    add_compile_options(
        -Wall -Wextra -Wpedantic
        -Wshadow -Wold-style-cast
        -fno-exceptions -fno-rtti
    )
    # -Wconversion / -Wsign-conversion fire on every `vec[int_idx]` because
    # std::vector::operator[] takes size_t. Bounds are checked explicitly in
    # this codebase — these warnings produce noise without flagging real bugs.
endif()

# Phase 2: FreeType for the GlyphAtlas raster path. PRIVATE link — GlyphAtlas.h
# is a PIMPL, so consumers do NOT pull <ft2build.h>. Static-library transitive
# linking ensures the addon binary still resolves FT_* symbols.
find_package(Freetype REQUIRED)

add_library(matrixrain_core STATIC
    src/AtlasBuilder.cpp
    src/BurstDirector.cpp
    src/Charsets.cpp
    src/Countdown.cpp
    src/GlitchEngine.cpp
    src/GlyphAtlas.cpp
    src/GravityDirection.cpp
    src/LayerOcclusion.cpp
    src/LayerPipeline.cpp
    src/MessageEngine.cpp
    src/Palette.cpp
    src/RainSimulation.cpp
    src/SingleLayerRenderer.cpp
    src/Theme.cpp
    src/Vertex.cpp
)

target_include_directories(matrixrain_core
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
)

target_link_libraries(matrixrain_core PRIVATE Freetype::Freetype)

# Tests are off by default — flip on with -Dmatrixrain_core_BUILD_TESTS=ON.
option(matrixrain_core_BUILD_TESTS "Build the matrixrain_core tests (CTest)" OFF)

if(matrixrain_core_BUILD_TESTS)
    enable_testing()
    add_subdirectory(test)
endif()

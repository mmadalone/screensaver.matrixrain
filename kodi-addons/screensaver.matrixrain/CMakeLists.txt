# Kodi binary screensaver: Matrix Rain.
# Single self-contained CMakeLists. matrixrain_core is brought in via
# add_subdirectory; FreeType is dynamic-linked from system; GLES2 is the
# render API on RPi5 (Kodi 21 uses VideoCore VII / GLES 3.0 host context).
# SPDX-License-Identifier: GPL-2.0-or-later

cmake_minimum_required(VERSION 3.16)
project(screensaver.matrixrain VERSION 1.1.1 LANGUAGES CXX)

# Optimised by default, as Kodi's own binary add-ons are built (an unset build type compiles without -O).
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

# Kodi ABI version for kodi.binary.instance.screensaver (Omega = 2.2.0,
# verified against ~/xbmc/xbmc/addons/kodi-dev-kit/include/kodi/versions.h:159).
set(SCREENSAVER_INSTANCE_VERSION "2.2.0")

# Dev-kit headers. Kodi-addon-dev is not packaged for trixie; we pull from
# the local xbmc clone (kernel 6.12 RPi5 / aarch64 / Debian trixie).
set(KODI_INCLUDE_DIR "/home/madalone/xbmc/xbmc/addons/kodi-dev-kit/include"
    CACHE PATH "Path to kodi/ headers from a Kodi 21.3 source clone")

# Engine core. Builds matrixrain_core as a static lib and links it in.
add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../../matrixrain_core
                 ${CMAKE_CURRENT_BINARY_DIR}/matrixrain_core_build)

find_package(Freetype REQUIRED)

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    add_compile_options(-Wall -Wextra -Wpedantic -Wshadow)
endif()

add_library(${PROJECT_NAME} MODULE
    src/main.cpp
    src/KodiConfigSource.cpp
)

# Kodi's dev-kit headers are third-party: SYSTEM keeps their warnings out of ours.
target_include_directories(${PROJECT_NAME} SYSTEM PRIVATE ${KODI_INCLUDE_DIR})
target_include_directories(${PROJECT_NAME} PRIVATE src)

target_compile_definitions(${PROJECT_NAME}
    PRIVATE
        BUILD_KODI_ADDON
        TARGET_LINUX
        TARGET_POSIX
        HAS_GLES=2
        ADDON_INSTANCE_VERSION_SCREENSAVER_USED
)

target_link_libraries(${PROJECT_NAME}
    PRIVATE
        matrixrain_core
        Freetype::Freetype
        GLESv2
)

set_target_properties(${PROJECT_NAME} PROPERTIES
    PREFIX ""
    OUTPUT_NAME ${PROJECT_NAME}
    SUFFIX ".so.${PROJECT_VERSION}"
)

# Stamp addon.xml from template (substitutes @PROJECT_VERSION@ and
# @SCREENSAVER_INSTANCE_VERSION@).
configure_file(${CMAKE_CURRENT_SOURCE_DIR}/addon.xml.in
               ${CMAKE_CURRENT_BINARY_DIR}/addon.xml
               @ONLY)

# settings.xml and the code's settings table must agree (ids, types, defaults, ranges, labels): ctest in build/
find_package(Python3 COMPONENTS Interpreter)
if(Python3_Interpreter_FOUND)
    enable_testing()
    add_test(NAME settings_check
             COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_CURRENT_SOURCE_DIR}/tools/settings_check.py ${CMAKE_CURRENT_SOURCE_DIR})
endif()


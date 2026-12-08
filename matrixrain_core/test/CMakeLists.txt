# Copyright (c) 2026 madalone. matrixrain_core tests: the smoke runner, one CTest executable per area, and the
# atlas pixel dump (manual visual check, not a CTest target).
# SPDX-License-Identifier: GPL-3.0-or-later

add_executable(matrixrain_core_smoke smoke_main.cpp)
target_link_libraries(matrixrain_core_smoke PRIVATE matrixrain_core)
add_test(NAME matrixrain_core_smoke COMMAND matrixrain_core_smoke)

# matrixrain_add_test(<area> <sources...>): an executable test_<area> from the sources plus the shared runner.
function(matrixrain_add_test area)
    add_executable(test_${area} TestMain.cpp ${ARGN})
    target_link_libraries(test_${area} PRIVATE matrixrain_core)
    target_include_directories(test_${area} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    add_test(NAME ${area} COMMAND test_${area})
endfunction()

matrixrain_add_test(streams test_streams.cpp)
matrixrain_add_test(timing  test_timing.cpp)
matrixrain_add_test(lanes   test_lanes.cpp)
matrixrain_add_test(tapstreams test_tapstreams.cpp)
matrixrain_add_test(gravity test_gravity.cpp)
matrixrain_add_test(wipe    test_wipe.cpp)
matrixrain_add_test(atlas   test_atlas.cpp)
matrixrain_add_test(occlusion test_occlusion.cpp)
matrixrain_add_test(bursts  test_bursts.cpp)
matrixrain_add_test(countdown test_countdown.cpp)
matrixrain_add_test(themes  test_themes.cpp)
# The bundled font (the cache bug needs a real line height) and a scratch directory for cache files
foreach(t test_atlas test_occlusion)
target_compile_definitions(${t} PRIVATE
    MATRIXRAIN_TEST_FONT="${CMAKE_CURRENT_SOURCE_DIR}/../../kodi-addons/screensaver.matrixrain/resources/fonts/NotoSansMonoCJKjp.otf"
    MATRIXRAIN_TEST_SYMBOLS_FONT="${CMAKE_CURRENT_SOURCE_DIR}/../../kodi-addons/screensaver.matrixrain/resources/fonts/NotoSansSymbols2-snow.ttf"
    MATRIXRAIN_TEST_TMPDIR="${CMAKE_CURRENT_BINARY_DIR}/tmp")
endforeach()

# Phase 2 visual gate: build a real atlas with FreeType + Noto CJK font, dump
# pixels as PPM. Manual eyeball check, not a CTest target.
add_executable(atlas_dump atlas_dump.cpp)
target_link_libraries(atlas_dump PRIVATE matrixrain_core)

# Frame-cost benchmark at given settings (manual tool, not a CTest target): bench_frame <font> [layers] [font] ...
add_executable(bench_frame bench_frame.cpp)
target_link_libraries(bench_frame PRIVATE matrixrain_core)

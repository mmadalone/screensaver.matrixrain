# Copyright (c) 2026 madalone. matrixrain_core test suite — standalone smoke runner
# and Phase 2 visual gate harness.
# SPDX-License-Identifier: GPL-3.0-or-later

add_executable(matrixrain_core_smoke smoke_main.cpp)
target_link_libraries(matrixrain_core_smoke PRIVATE matrixrain_core)
add_test(NAME matrixrain_core_smoke COMMAND matrixrain_core_smoke)

# Phase 2 visual gate: build a real atlas with FreeType + Noto CJK font, dump
# pixels as PPM. Manual eyeball check, not a CTest target.
add_executable(atlas_dump atlas_dump.cpp)
target_link_libraries(atlas_dump PRIVATE matrixrain_core)

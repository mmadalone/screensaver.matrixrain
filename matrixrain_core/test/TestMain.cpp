// Copyright (c) 2026 madalone. Runner for the TEST_CASE()s linked into one test executable.
// SPDX-License-Identifier: GPL-3.0-or-later

#include "TestHarness.h"

#include <cstring>

int main(int argc, char** argv) {
    const char* filter = argc > 1 ? argv[1] : nullptr;
    int run = 0;
    int failed = 0;
    for (const auto& t : mrtest::registry()) {
        if (filter && std::strstr(t.name, filter) == nullptr) continue;
        mrtest::currentFailed() = false;
        t.fn();
        ++run;
        if (mrtest::currentFailed()) {
            ++failed;
            std::fprintf(stderr, "FAIL %s\n", t.name);
        } else {
            std::printf("ok   %s\n", t.name);
        }
    }
    std::printf("%d run, %d failed\n", run, failed);
    return (failed == 0 && run > 0) ? 0 : 1;
}

// Copyright (c) 2026 madalone. Minimal test harness for matrixrain_core (no third-party dependency).
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The library builds with -fno-exceptions -fno-rtti, so the harness uses neither: a failed check prints its
// location, marks the current test failed and returns from the test function. Tests register themselves with
// TEST_CASE(name); TestMain.cpp runs them all (or the ones whose name contains argv[1]) and returns non-zero
// when any failed, which is what CTest looks at.
//
//   TEST_CASE(laneWalkCoversEveryColumn) {
//       CHECK(sim.gridCols() > 0);
//       CHECK_EQ(sim.streams().size(), 42u);
//   }

#pragma once

#include <cstdio>
#include <functional>
#include <string>
#include <type_traits>
#include <vector>

namespace mrtest {

struct TestCase {
    const char*           name;
    std::function<void()> fn;
};

inline std::vector<TestCase>& registry() {
    static std::vector<TestCase> r;
    return r;
}

inline bool& currentFailed() {
    static bool f = false;
    return f;
}

struct Registrar {
    Registrar(const char* name, std::function<void()> fn) { registry().push_back({name, std::move(fn)}); }
};

inline void reportFailure(const char* file, int line, const char* expr, const std::string& detail) {
    std::fprintf(stderr, "  [FAIL] %s:%d  %s%s%s\n", file, line, expr, detail.empty() ? "" : "  -- ",
                 detail.c_str());
    currentFailed() = true;
}

template <typename T>
std::string show(const T& v) {
    if constexpr (std::is_arithmetic_v<T>) {
        return std::to_string(v);
    } else if constexpr (std::is_convertible_v<T, std::string>) {
        return std::string(v);
    } else {
        return "?";
    }
}

}  // namespace mrtest

#define MR_CONCAT_INNER(a, b) a##b
#define MR_CONCAT(a, b) MR_CONCAT_INNER(a, b)

#define TEST_CASE(name)                                                         \
    static void name();                                                         \
    static const ::mrtest::Registrar MR_CONCAT(mr_reg_, name)(#name, &name);    \
    static void name()

// Fails the test and returns from it.
#define CHECK(cond)                                                             \
    do {                                                                        \
        if (!(cond)) {                                                          \
            ::mrtest::reportFailure(__FILE__, __LINE__, #cond, std::string());  \
            return;                                                             \
        }                                                                       \
    } while (0)

#define CHECK_MSG(cond, msg)                                                    \
    do {                                                                        \
        if (!(cond)) {                                                          \
            ::mrtest::reportFailure(__FILE__, __LINE__, #cond, (msg));          \
            return;                                                             \
        }                                                                       \
    } while (0)

#define CHECK_EQ(a, b)                                                          \
    do {                                                                        \
        const auto& mr_a_ = (a);                                                \
        const auto& mr_b_ = (b);                                                \
        if (!(mr_a_ == mr_b_)) {                                                \
            ::mrtest::reportFailure(__FILE__, __LINE__, #a " == " #b,           \
                                    ::mrtest::show(mr_a_) + " vs " + ::mrtest::show(mr_b_)); \
            return;                                                             \
        }                                                                       \
    } while (0)

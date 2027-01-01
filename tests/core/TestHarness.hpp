#pragma once

#include <cmath>
#include <cstdio>
#include <functional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace pulse::test {

struct Failure : std::runtime_error {
    using std::runtime_error::runtime_error;
};

struct TestCase {
    std::string name;
    void (*fn)();
};

inline std::vector<TestCase>& registry() {
    static std::vector<TestCase> tests;
    return tests;
}

struct Registrar {
    Registrar(const char* name, void (*fn)());
};

inline Registrar::Registrar(const char* name, void (*fn)()) {
    registry().push_back(TestCase{name, fn});
}

inline int runAll() {
    int failed = 0;
    int passed = 0;
    for (const auto& test : registry()) {
        try {
            test.fn();
            ++passed;
            std::printf("[PASS] %s\n", test.name.c_str());
        } catch (const std::exception& ex) {
            ++failed;
            std::printf("[FAIL] %s: %s\n", test.name.c_str(), ex.what());
        } catch (...) {
            ++failed;
            std::printf("[FAIL] %s: unknown exception\n", test.name.c_str());
        }
    }
    std::printf("\n%d passed, %d failed, %zu total\n", passed, failed, registry().size());
    return failed == 0 ? 0 : 1;
}

inline void check(bool condition, const char* expression, const char* file, int line) {
    if (!condition) {
        std::ostringstream message;
        message << "check failed: " << expression << " at " << file << ":" << line;
        throw Failure(message.str());
    }
}

template <typename A, typename B>
inline void expectEq(const A& actual, const B& expected, const char* actualExpr, const char* expectedExpr, const char* file, int line) {
    if (!(actual == expected)) {
        std::ostringstream message;
        message << "equality failed: " << actualExpr << " == " << expectedExpr
                << " (actual=" << actual << ", expected=" << expected << ") at " << file << ":" << line;
        throw Failure(message.str());
    }
}

inline void expectNear(double actual, double expected, double epsilon, const char* actualExpr, const char* expectedExpr, const char* file, int line) {
    if (std::fabs(actual - expected) > epsilon) {
        std::ostringstream message;
        message << "near failed: " << actualExpr << " ~= " << expectedExpr
                << " (actual=" << actual << ", expected=" << expected << ", epsilon=" << epsilon << ") at " << file << ":" << line;
        throw Failure(message.str());
    }
}

} // namespace pulse::test

#define PULSE_TEST(name) \
    static void pulse_test_##name(); \
    static ::pulse::test::Registrar pulse_registrar_##name(#name, &pulse_test_##name); \
    static void pulse_test_##name()

#define PULSE_CHECK(expr) ::pulse::test::check(static_cast<bool>(expr), #expr, __FILE__, __LINE__)
#define PULSE_EQ(actual, expected) ::pulse::test::expectEq((actual), (expected), #actual, #expected, __FILE__, __LINE__)
#define PULSE_NEAR(actual, expected, eps) ::pulse::test::expectNear((actual), (expected), (eps), #actual, #expected, __FILE__, __LINE__)

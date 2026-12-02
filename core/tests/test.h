// Minimal test harness: no external framework.
#pragma once

#include <cstdio>

namespace grwave_test {

using TestFn = void (*)();

struct Registrar {
    Registrar(const char* name, TestFn fn);
};

void report_failure(const char* file, int line, const char* expr);
int failures();

// Allocation counter (global operator new is replaced in test_main.cpp).
long long allocation_count();

}  // namespace grwave_test

#define GW_TEST(name)                                                        \
    static void name();                                                      \
    static ::grwave_test::Registrar name##_registrar(#name, &name);          \
    static void name()

#define GW_CHECK(expr)                                                        \
    do {                                                                      \
        if (!(expr)) ::grwave_test::report_failure(__FILE__, __LINE__, #expr); \
    } while (0)

#define GW_CHECK_MSG(expr, ...)                                               \
    do {                                                                      \
        if (!(expr)) {                                                        \
            std::printf("    detail: ");                                      \
            std::printf(__VA_ARGS__);                                         \
            std::printf("\n");                                                \
            ::grwave_test::report_failure(__FILE__, __LINE__, #expr);         \
        }                                                                     \
    } while (0)

// Test runner. Usage: grwave_tests [name]   (no name = run all)
#include <cstdlib>
#include <cstring>
#include <exception>
#include <new>
#ifdef _MSC_VER
#include <crtdbg.h>
#endif

#include "test.h"

namespace grwave_test {

namespace {
struct Entry {
    const char* name;
    TestFn fn;
};
constexpr int kMaxTests = 256;
Entry g_tests[kMaxTests];
int g_count = 0;
int g_failures = 0;
long long g_allocs = 0;
}  // namespace

Registrar::Registrar(const char* name, TestFn fn) {
    if (g_count < kMaxTests) g_tests[g_count++] = Entry{name, fn};
}

void report_failure(const char* file, int line, const char* expr) {
    ++g_failures;
    std::printf("    FAIL %s:%d: %s\n", file, line, expr);
}

int failures() { return g_failures; }
long long allocation_count() { return g_allocs; }

}  // namespace grwave_test

// Count every heap allocation so tests can assert the frame loop allocates nothing.
void* operator new(std::size_t n) {
    ++grwave_test::g_allocs;
    void* p = std::malloc(n ? n : 1);
    if (!p) { std::printf("operator new failed: %zu bytes\n", n); std::abort(); }
    return p;
}
void* operator new[](std::size_t n) { return operator new(n); }
void* operator new(std::size_t n, const std::nothrow_t&) noexcept {
    ++grwave_test::g_allocs;
    return std::malloc(n ? n : 1);
}
void* operator new[](std::size_t n, const std::nothrow_t& t) noexcept { return operator new(n, t); }
void operator delete(void* p) noexcept { std::free(p); }
void operator delete[](void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }
void operator delete[](void* p, std::size_t) noexcept { std::free(p); }

int main(int argc, char** argv) {
    using namespace grwave_test;
    const char* only = argc > 1 ? argv[1] : nullptr;
    std::setvbuf(stdout, nullptr, _IONBF, 0);   // keep progress visible when a test aborts or hangs
#ifdef _MSC_VER
    const int kReports[] = {_CRT_WARN, _CRT_ERROR, _CRT_ASSERT};
    for (int t : kReports) {   // Debug CRT / run-time-check failures: print instead of a dialog
        _CrtSetReportMode(t, _CRTDBG_MODE_FILE);
        _CrtSetReportFile(t, _CRTDBG_FILE_STDERR);
    }
#endif
    int ran = 0;
    for (int i = 0; i < g_count; ++i) {
        if (only && std::strcmp(only, g_tests[i].name) != 0) continue;
        const int before = g_failures;
        std::printf("[ RUN  ] %s\n", g_tests[i].name);
        try {
            g_tests[i].fn();
        } catch (const std::exception& e) {
            std::printf("    EXCEPTION: %s\n", e.what());
            ++g_failures;
        }
        std::printf("[ %s ] %s\n", g_failures == before ? " OK " : "FAIL", g_tests[i].name);
        ++ran;
    }
    if (ran == 0) {
        std::printf("no test matched '%s'\n", only ? only : "");
        return 2;
    }
    std::printf("%d test(s), %d failure(s)\n", ran, g_failures);
    return g_failures == 0 ? 0 : 1;
}

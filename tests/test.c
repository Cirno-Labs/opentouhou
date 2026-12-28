// getrusage is POSIX, which strict C23 hides.
#define _POSIX_C_SOURCE 200809L

// The case registry, the failure counter, the running-case name, the skip
// and main(), which times each case, for the harness tests/test.h
// declares. One instance per executable, true globals so a fixture in its
// own translation unit shares them.

#include "tests/test.h"

#include <setjmp.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
    #include <windows.h>
#else
    #include <sys/resource.h>
    #include <unistd.h>
#endif
#if __has_include(<execinfo.h>)
    #include <execinfo.h>
    #define M_TEST_HAS_BACKTRACE 1
#endif

TEST_CASE g_TestCases[TEST_MAX_CASES];
int g_TestCaseCount;
int g_TestFailures;
const char *volatile g_TestRunning;

// Where Test_Skip returns to: the start of the running case in main.
static jmp_buf m_Skip;

void Test_Register(const char *const name, void (*const func)(void))
{
    if (g_TestCaseCount >= TEST_MAX_CASES) {
        fprintf(stderr, "%s does not fit, raise TEST_MAX_CASES\n", name);
        abort();
    }
    g_TestCases[g_TestCaseCount++] = (TEST_CASE) { name, func };
}

void Test_Skip(void)
{
    longjmp(m_Skip, 1);
}

// Runs the case and tells whether it ran to its end, not into a skip. Holds
// no locals across the setjmp, so a skip clobbers nothing.
static bool M_Run(void (*const func)(void))
{
    if (setjmp(m_Skip) != 0) {
        return false;
    }
    func();
    return true;
}

#ifndef _WIN32

// Names the case that runs when meson stops a test that ran out of time,
// with a backtrace where the C library has one, and then ends as the
// signal would have. Calls only functions that are safe in a handler.
static void M_OnTerm(const int signal_number)
{
    const char *const name = g_TestRunning;
    static const char before[] = "  KILLED  ";
    write(STDOUT_FILENO, before, sizeof(before) - 1);
    if (name != nullptr) {
        write(STDOUT_FILENO, name, strlen(name));
    }
    write(STDOUT_FILENO, "\n", 1);
    #ifdef M_TEST_HAS_BACKTRACE
    void *frames[64];
    backtrace_symbols_fd(frames, backtrace(frames, 64), STDOUT_FILENO);
    #endif
    signal(signal_number, SIG_DFL);
    raise(signal_number);
}
#endif

#ifdef __linux__
// Stand in for the C library's, for SDL_FlushIO and every other caller in
// the process. A test throws its files away, so waiting for them to reach
// the disk only slows it down, by tens of milliseconds a file when other
// tests write at the same time.
int fdatasync(int)
{
    return 0;
}

int fsync(int)
{
    return 0;
}
#endif

// Returns the CPU seconds of this process and, outside Windows, of the
// children it has waited for. A busy machine stretches a case's time on
// the clock, not these.
static double M_CpuSeconds(void)
{
#ifdef _WIN32
    FILETIME creation;
    FILETIME exited;
    FILETIME kernel;
    FILETIME user;
    GetProcessTimes(GetCurrentProcess(), &creation, &exited, &kernel, &user);
    // A FILETIME counts 100 ns units in two halves.
    const uint64_t units =
        ((uint64_t)kernel.dwHighDateTime << 32 | kernel.dwLowDateTime)
        + ((uint64_t)user.dwHighDateTime << 32 | user.dwLowDateTime);
    return (double)units / 1e7;
#else
    double seconds = 0.0;
    const int whos[] = { RUSAGE_SELF, RUSAGE_CHILDREN };
    for (size_t i = 0; i < sizeof(whos) / sizeof(whos[0]); i++) {
        struct rusage usage = {};
        getrusage(whos[i], &usage);
        seconds += (double)usage.ru_utime.tv_sec + (double)usage.ru_stime.tv_sec
            + (double)(usage.ru_utime.tv_usec + usage.ru_stime.tv_usec) / 1e6;
    }
    return seconds;
#endif
}

int main(void)
{
    setvbuf(stdout, nullptr, _IONBF, 0);
#ifndef _WIN32
    signal(SIGTERM, M_OnTerm);
#endif
    int failed = 0;
    int skipped = 0;
    for (int i = 0; i < g_TestCaseCount; i++) {
        const int failures_before = g_TestFailures;
        g_TestRunning = g_TestCases[i].name;
        const double start = M_CpuSeconds();
        const bool was_skipped = !M_Run(g_TestCases[i].func);
        const double seconds = M_CpuSeconds() - start;
        const char *status = "PASS";
        if (g_TestFailures != failures_before) {
            status = "FAIL";
            failed++;
        } else if (was_skipped) {
            status = "SKIP";
            skipped++;
        }
        printf("  %s  %s  %.3f s\n", status, g_TestCases[i].name, seconds);
    }
    const int passed = g_TestCaseCount - failed - skipped;
    printf("%d passed, %d failed, %d skipped\n", passed, failed, skipped);
    if (failed > 0) {
        return EXIT_FAILURE;
    }
    return skipped > 0 ? 77 : EXIT_SUCCESS;
}

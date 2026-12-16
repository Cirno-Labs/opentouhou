// clock_gettime is POSIX, which strict C23 hides.
#define _POSIX_C_SOURCE 200809L

// The case registry, the failure counter, the running-case name, the skip
// and main(), which times each case, for the harness tests/test.h
// declares. One instance per executable, true globals so a fixture in its
// own translation unit shares them.

#include "tests/test.h"

#include <setjmp.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef _WIN32
    #include <windows.h>
#else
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

// Returns the seconds of a monotonic clock: core's clocks are the host's.
static double M_Seconds(void)
{
#ifdef _WIN32
    LARGE_INTEGER count;
    LARGE_INTEGER frequency;
    QueryPerformanceCounter(&count);
    QueryPerformanceFrequency(&frequency);
    return (double)count.QuadPart / (double)frequency.QuadPart;
#else
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (double)now.tv_sec + (double)now.tv_nsec / 1e9;
#endif
}

// Reads the part argument "K/N" into its part K, from 1, and its count N.
static bool M_ParsePart(
    const char *const arg, int *const part, int *const count)
{
    char end;
    return sscanf(arg, "%d/%d%c", part, count, &end) == 2 && *count >= 1
        && *part >= 1 && *part <= *count;
}

int main(const int argc, char **const argv)
{
    setvbuf(stdout, nullptr, _IONBF, 0);
#ifndef _WIN32
    signal(SIGTERM, M_OnTerm);
#endif
    int part = 1;
    int count = 1;
    if (argc > 2 || (argc == 2 && !M_ParsePart(argv[1], &part, &count))) {
        fprintf(stderr, "usage: %s [K/N]\n", argv[0]);
        return EXIT_FAILURE;
    }
    int ran = 0;
    int failed = 0;
    int skipped = 0;
    for (int i = part - 1; i < g_TestCaseCount; i += count) {
        ran++;
        const int failures_before = g_TestFailures;
        g_TestRunning = g_TestCases[i].name;
        const double start = M_Seconds();
        const bool was_skipped = !M_Run(g_TestCases[i].func);
        const double seconds = M_Seconds() - start;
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
    const int passed = ran - failed - skipped;
    printf("%d passed, %d failed, %d skipped\n", passed, failed, skipped);
    if (failed > 0) {
        return EXIT_FAILURE;
    }
    return skipped > 0 ? 77 : EXIT_SUCCESS;
}

#include "replay/retail/clock.h"

#include "replay/harness/game.h"
#include "replay/retail/iat.h"

#include <math.h>
#include <mmsystem.h>

#define M_COUNTS_PER_MS 1000

// Gives the time of the first frame, in milliseconds: an hour after boot,
// as on a machine just started. The games treat a time of 0 as unset:
// th06's title fades in for 120 frames instead of 200. Direct3D leaves
// the FPU in single precision, in which th06's frame pacing stops
// counting off frames once the time passes 2^29 ms, six days after boot,
// and its first frame never ends.
#define M_START_MS (60 * 60 * 1000)

// Gives 1970-01-01 00:00:00 UTC as a FILETIME, in units of 100 nanoseconds
// since 1601-01-01 UTC.
#define M_FILETIME_1970 INT64_C(116444736000000000)

// Holds the clocks; the hooked imports take no context.
static struct {
    double frame_rate;
    const CLOCK_RANGE *pacing;
    size_t pacing_count;
    bool real_time;
    // Gives the real performance counter and the frame clock at the first
    // frame, and the counter's rate.
    LARGE_INTEGER real_start;
    LONG real_start_time;
    LARGE_INTEGER real_frequency;
    uint64_t frames;
    // Gives one frame in milliseconds, rounded up.
    LONG frame_ms;
    volatile LONG time;
    volatile LONG pacing_time;
    // Gives 1 more than the frame whose message queue ran empty, 0 before.
    uint64_t emptied;
    BOOL(WINAPI *peek)(LPMSG, HWND, UINT, UINT, UINT);
} m_Clock;

// Returns the time at the start of frame, in milliseconds.
static LONG M_Time(const uint64_t frame)
{
    return (LONG)(M_START_MS
                  + (DWORD)ceil((double)frame * 1000.0 / m_Clock.frame_rate));
}

static DWORD M_Now(const uintptr_t caller)
{
    for (size_t i = 0; i < m_Clock.pacing_count; i++) {
        const CLOCK_RANGE *const range = &m_Clock.pacing[i];
        if (caller >= range->start && caller - range->start < range->size) {
            return (DWORD)InterlockedExchangeAdd(
                &m_Clock.pacing_time, m_Clock.frame_ms);
        }
    }
    return (DWORD)InterlockedCompareExchange(&m_Clock.time, 0, 0);
}

static DWORD WINAPI M_TimeGetTime(void)
{
    return M_Now((uintptr_t)__builtin_return_address(0));
}

static BOOL WINAPI M_QueryPerformanceCounter(LARGE_INTEGER *const count)
{
    count->QuadPart = (LONGLONG)M_Now((uintptr_t)__builtin_return_address(0))
        * M_COUNTS_PER_MS;
    return TRUE;
}

static void WINAPI M_GetSystemTimeAsFileTime(FILETIME *const out)
{
    const int64_t date = Game_GetDate(m_Clock.frame_rate, m_Clock.frames);
    const uint64_t time = (uint64_t)(M_FILETIME_1970 + date);
    out->dwLowDateTime = (DWORD)time;
    out->dwHighDateTime = (DWORD)(time >> 32);
}

// Gives the date in UTC, which is the local time too, as the time zone
// is UTC.
static void WINAPI M_GetSystemTime(SYSTEMTIME *const out)
{
    FILETIME time;
    M_GetSystemTimeAsFileTime(&time);
    FileTimeToSystemTime(&time, out);
}

static DWORD WINAPI M_GetTimeZoneInformation(TIME_ZONE_INFORMATION *const out)
{
    *out = (TIME_ZONE_INFORMATION) {};
    return TIME_ZONE_ID_UNKNOWN;
}

// Under Wine every peek is a round trip to wineserver, and a pacing loop
// peeks many times per frame.
static BOOL WINAPI M_PeekMessageA(
    const LPMSG msg, const HWND window, const UINT first, const UINT last,
    const UINT remove)
{
    if (m_Clock.emptied == m_Clock.frames + 1) {
        return FALSE;
    }
    const BOOL got = m_Clock.peek(msg, window, first, last, remove);
    if (!got) {
        m_Clock.emptied = m_Clock.frames + 1;
    }
    return got;
}

static BOOL WINAPI M_QueryPerformanceFrequency(LARGE_INTEGER *const frequency)
{
    frequency->QuadPart = 1000 * M_COUNTS_PER_MS;
    return TRUE;
}

bool Clock_Install(
    const HMODULE module, const double frame_rate,
    const CLOCK_RANGE *const pacing, const size_t count, const bool real_time)
{
    m_Clock.frame_rate = frame_rate;
    m_Clock.frame_ms = (LONG)ceil(1000.0 / frame_rate);
    m_Clock.pacing = pacing;
    m_Clock.pacing_count = count;
    m_Clock.real_time = real_time;
    m_Clock.time = M_Time(0);
    m_Clock.pacing_time = m_Clock.time;
    if (real_time) {
        timeBeginPeriod(1);
        QueryPerformanceFrequency(&m_Clock.real_frequency);
    }
    uintptr_t original;
    const bool time = Iat_Patch(
        module, "WINMM.dll", "timeGetTime", (uintptr_t)M_TimeGetTime,
        &original);
    const bool counter = Iat_Patch(
        module, "KERNEL32.dll", "QueryPerformanceCounter",
        (uintptr_t)M_QueryPerformanceCounter, &original);
    if (counter) {
        Iat_Patch(
            module, "KERNEL32.dll", "QueryPerformanceFrequency",
            (uintptr_t)M_QueryPerformanceFrequency, &original);
    }
    Iat_Patch(
        module, "KERNEL32.dll", "GetSystemTimeAsFileTime",
        (uintptr_t)M_GetSystemTimeAsFileTime, &original);
    Iat_Patch(
        module, "KERNEL32.dll", "GetSystemTime", (uintptr_t)M_GetSystemTime,
        &original);
    Iat_Patch(
        module, "KERNEL32.dll", "GetLocalTime", (uintptr_t)M_GetSystemTime,
        &original);
    Iat_Patch(
        module, "KERNEL32.dll", "GetTimeZoneInformation",
        (uintptr_t)M_GetTimeZoneInformation, &original);
    if (Iat_Patch(
            module, "USER32.dll", "PeekMessageA", (uintptr_t)M_PeekMessageA,
            &original)) {
        m_Clock.peek = (BOOL(WINAPI *)(LPMSG, HWND, UINT, UINT, UINT))original;
    }
    return time || counter;
}

bool Clock_Share(const HMODULE module)
{
    uintptr_t original = 0;
    return Iat_Patch(
        module, "WINMM.dll", "timeGetTime", (uintptr_t)M_TimeGetTime,
        &original);
}

// Sleeps until the frame clock's time since the first frame has passed in
// real time.
static void M_WaitReal(const LONG time)
{
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    if (m_Clock.frames == 1) {
        m_Clock.real_start = now;
        m_Clock.real_start_time = time;
        return;
    }
    const LONGLONG deadline = m_Clock.real_start.QuadPart
        + (LONGLONG)(LONG)((DWORD)time - (DWORD)m_Clock.real_start_time)
            * m_Clock.real_frequency.QuadPart / 1000;
    for (;; QueryPerformanceCounter(&now)) {
        if (now.QuadPart >= deadline) {
            return;
        }
        Sleep((DWORD)((deadline - now.QuadPart) * 1000
                      / m_Clock.real_frequency.QuadPart));
    }
}

void Clock_Advance(void)
{
    m_Clock.frames++;
    const LONG time = M_Time(m_Clock.frames);
    if (m_Clock.real_time) {
        M_WaitReal(time);
    }
    InterlockedExchange(&m_Clock.time, time);
    InterlockedExchange(&m_Clock.pacing_time, time);
}

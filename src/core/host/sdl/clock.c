#include "core/host/sdl/clock.h"

#include <SDL3/SDL.h>
#include <time.h>

#define NS_PER_SECOND 1000000000ULL
#define PERIOD_NS 500000000ULL
#define MAX_TICKS_PER_FRAME 4

static CLOCK m_Clock;
static TICK_RATE m_TickRate;
static bool m_TickRateMeasured;
static float m_MeasuredTickRate;
// Holds the wall clock, in microseconds, from when the host started.
static uint64_t m_StartUs;

void Clock_Init(CLOCK *const clock, const int rate, const int max_ticks)
{
    *clock = (CLOCK) {
        .rate = (uint64_t)rate,
        .max_ticks = max_ticks,
    };
}

int Clock_Advance(CLOCK *const clock, const uint64_t now_ns)
{
    if (!clock->started || now_ns < clock->last_ns) {
        clock->started = true;
        clock->last_ns = now_ns;
        clock->pending = 0;
        return 0;
    }

    clock->pending += (now_ns - clock->last_ns) * clock->rate;
    clock->last_ns = now_ns;

    uint64_t ticks = clock->pending / NS_PER_SECOND;
    clock->pending %= NS_PER_SECOND;
    if (ticks > (uint64_t)clock->max_ticks) {
        ticks = (uint64_t)clock->max_ticks;
    }
    return (int)ticks;
}

uint64_t Clock_NsUntilNextTick(const CLOCK *const clock)
{
    return (NS_PER_SECOND - clock->pending + clock->rate - 1) / clock->rate;
}

bool TickRate_Add(
    TICK_RATE *const meter, const int32_t ticks, const uint64_t now_ns,
    float *const rate)
{
    if (!meter->started || now_ns < meter->start_ns) {
        *meter = (TICK_RATE) { .start_ns = now_ns, .started = true };
    }
    meter->ticks += ticks;
    const uint64_t elapsed = now_ns - meter->start_ns;
    if (elapsed < PERIOD_NS) {
        return false;
    }
    *rate = (float)(meter->ticks / ((double)elapsed / (double)NS_PER_SECOND));
    meter->start_ns = now_ns;
    meter->ticks = 0;
    return true;
}

void SdlHost_StartClock(void)
{
    m_StartUs = SDL_GetTicksNS() / 1000;
    Clock_Init(&m_Clock, HOST_TICK_RATE, MAX_TICKS_PER_FRAME);
}

void SdlHost_SetTickRate(const int rate)
{
    Clock_Init(&m_Clock, rate, MAX_TICKS_PER_FRAME);
}

int SdlHost_AdvanceClock(void)
{
    const uint64_t now_ns = SDL_GetTicksNS();
    const int ticks = Clock_Advance(&m_Clock, now_ns);
    float tick_rate;
    if (TickRate_Add(&m_TickRate, ticks, now_ns, &tick_rate)) {
        m_TickRateMeasured = true;
        m_MeasuredTickRate = tick_rate;
    }
    return ticks;
}

void SdlHost_ClearTickRate(void)
{
    m_TickRateMeasured = false;
}

float SdlHost_GetTickProgress(void)
{
    const float t = (float)((double)m_Clock.pending / 1000000000.0);
    return t > 1.0f ? 1.0f : t;
}

uint64_t SdlHost_GetNsUntilNextTick(void)
{
    return Clock_NsUntilNextTick(&m_Clock);
}

uint64_t SdlHost_GetStartTime(void)
{
    return m_StartUs;
}

bool SdlHost_GetTickRate(float *const out)
{
    if (m_TickRateMeasured) {
        *out = m_MeasuredTickRate;
    }
    return m_TickRateMeasured;
}

uint64_t SdlHost_GetWallClock(void)
{
    return SDL_GetTicksNS() / 1000000;
}

int64_t SdlHost_GetDate(void)
{
    return (int64_t)time(nullptr);
}

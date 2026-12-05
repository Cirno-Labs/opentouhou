#include "th04/wait.h"

#include <string.h>

void Wait_Init(WAIT_CLOCK *const clock)
{
    memset(clock, 0, sizeof(*clock));
}

void Wait_Begin(WAIT_CLOCK *const clock, const uint16_t increment)
{
    clock->count1 = clock->count2 = 0;
    clock->increment = increment;
    clock->active = true;
}

void Wait_End(WAIT_CLOCK *const clock)
{
    clock->active = false;
}

bool Wait_HostTick(WAIT_CLOCK *const clock)
{
    clock->ticks++;
    return VSync_Advance(&clock->phase);
}

bool Wait_VSync(WAIT_CLOCK *const clock)
{
    clock->edges++;
    if (!clock->active) {
        return false;
    }
    const uint32_t sum = (uint32_t)clock->accumulator + clock->increment;
    clock->accumulator = (uint16_t)sum;
    if (sum > UINT16_MAX) {
        return false;
    }
    clock->count1 = (uint16_t)(clock->count1 + 1u);
    clock->count2 = (uint16_t)(clock->count2 + 1u);
    return true;
}

void Wait_ResetCount(WAIT_CLOCK *const clock)
{
    clock->count1 = 0;
}

void Wait_ResetCount2(WAIT_CLOCK *const clock)
{
    clock->count2 = 0;
}

void Wait_Delay(
    WAIT *const wait, WAIT_CLOCK *const clock, const uint16_t frames)
{
    memset(wait, 0, sizeof(*wait));
    wait->kind = WAIT_DELAY;
    wait->threshold = frames;
    Wait_ResetCount(clock);
}

void Wait_Next(WAIT *const wait, const WAIT_CLOCK *const clock)
{
    memset(wait, 0, sizeof(*wait));
    wait->kind = clock->active ? WAIT_COUNTER : WAIT_EDGE;
    wait->count = clock->count1;
    wait->edge = clock->edges;
}

void Wait_Poll(WAIT *const wait, const WAIT_CLOCK *const clock)
{
    memset(wait, 0, sizeof(*wait));
    wait->kind = WAIT_TICK;
    wait->tick = clock->ticks;
}

bool Wait_IsReady(const WAIT *const wait, const WAIT_CLOCK *const clock)
{
    switch (wait->kind) {
    case WAIT_READY:
        return true;
    case WAIT_DELAY:
        return clock->count1 >= wait->threshold;
    case WAIT_COUNTER:
        return clock->count1 != wait->count;
    case WAIT_EDGE:
        return clock->edges != wait->edge;
    case WAIT_TICK:
        return clock->ticks != wait->tick;
    }
    return false;
}

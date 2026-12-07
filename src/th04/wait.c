#include "th04/wait.h"

#include <string.h>

static WAIT_CLOCK m_Clock;

const WAIT_CLOCK *const g_WaitClock = &m_Clock;

void Wait_Init(void)
{
    memset(&m_Clock, 0, sizeof(m_Clock));
}

void Wait_Begin(const uint16_t increment)
{
    m_Clock.count1 = m_Clock.count2 = 0;
    m_Clock.increment = increment;
    m_Clock.active = true;
}

void Wait_End(void)
{
    m_Clock.active = false;
}

bool Wait_HostTick(void)
{
    m_Clock.ticks++;
    return VSync_Advance(&m_Clock.phase);
}

bool Wait_VSync(void)
{
    m_Clock.edges++;
    if (!m_Clock.active) {
        return false;
    }
    const uint32_t sum = (uint32_t)m_Clock.accumulator + m_Clock.increment;
    m_Clock.accumulator = (uint16_t)sum;
    if (sum > UINT16_MAX) {
        return false;
    }
    m_Clock.count1 = (uint16_t)(m_Clock.count1 + 1u);
    m_Clock.count2 = (uint16_t)(m_Clock.count2 + 1u);
    return true;
}

void Wait_ResetCount(void)
{
    m_Clock.count1 = 0;
}

void Wait_ResetCount2(void)
{
    m_Clock.count2 = 0;
}

void Wait_Delay(WAIT *const wait, const uint16_t frames)
{
    memset(wait, 0, sizeof(*wait));
    wait->kind = WAIT_DELAY;
    wait->threshold = frames;
    Wait_ResetCount();
}

void Wait_Next(WAIT *const wait)
{
    memset(wait, 0, sizeof(*wait));
    wait->kind = m_Clock.active ? WAIT_COUNTER : WAIT_EDGE;
    wait->count = m_Clock.count1;
    wait->edge = m_Clock.edges;
}

void Wait_Poll(WAIT *const wait)
{
    memset(wait, 0, sizeof(*wait));
    wait->kind = WAIT_TICK;
    wait->tick = m_Clock.ticks;
}

bool Wait_IsReady(const WAIT *const wait)
{
    switch (wait->kind) {
    case WAIT_READY:
        return true;
    case WAIT_DELAY:
        return m_Clock.count1 >= wait->threshold;
    case WAIT_COUNTER:
        return m_Clock.count1 != wait->count;
    case WAIT_EDGE:
        return m_Clock.edges != wait->edge;
    case WAIT_TICK:
        return m_Clock.ticks != wait->tick;
    }
    return false;
}

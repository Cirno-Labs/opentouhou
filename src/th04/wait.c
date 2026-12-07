#include "th04/wait.h"

#include <string.h>

static VSYNC_COUNTERS m_VSync;

const VSYNC_COUNTERS *const g_WaitVSync = &m_VSync;

void Wait_BeginApplication(void)
{
    memset(&m_VSync, 0, sizeof(m_VSync));
}

void Wait_BeginProgram(const uint16_t increment)
{
    m_VSync.count1 = m_VSync.count2 = 0;
    m_VSync.increment = increment;
    m_VSync.active = true;
}

void Wait_EndProgram(void)
{
    m_VSync.active = false;
}

bool Wait_HostTick(void)
{
    m_VSync.ticks++;
    return VSync_Advance(&m_VSync.phase);
}

bool Wait_VSync(void)
{
    m_VSync.edges++;
    if (!m_VSync.active) {
        return false;
    }
    const uint32_t sum = (uint32_t)m_VSync.accumulator + m_VSync.increment;
    m_VSync.accumulator = (uint16_t)sum;
    if (sum > UINT16_MAX) {
        return false;
    }
    m_VSync.count1 = (uint16_t)(m_VSync.count1 + 1u);
    m_VSync.count2 = (uint16_t)(m_VSync.count2 + 1u);
    return true;
}

void Wait_ResetFrame(void)
{
    m_VSync.count1 = 0;
}

void Wait_ResetCount2(void)
{
    m_VSync.count2 = 0;
}

uint16_t Wait_Frames(void)
{
    return m_VSync.count1;
}

void Wait_BeginEdge(VSYNC_WAIT *const wait)
{
    wait->edge = m_VSync.edges;
}

bool Wait_EdgeReady(const VSYNC_WAIT *const wait)
{
    return wait->edge != m_VSync.edges;
}

uint16_t Wait_Count2(void)
{
    return m_VSync.count2;
}

uint64_t Wait_HostTicks(void)
{
    return m_VSync.ticks;
}

void Wait_Delay(WAIT *const wait, const uint16_t frames)
{
    memset(wait, 0, sizeof(*wait));
    wait->kind = WAIT_DELAY;
    wait->threshold = frames;
    Wait_ResetFrame();
}

void Wait_Edge(WAIT *const wait)
{
    memset(wait, 0, sizeof(*wait));
    wait->kind = m_VSync.active ? WAIT_COUNTER : WAIT_EDGE;
    wait->count = m_VSync.count1;
    wait->edge = m_VSync.edges;
}

void Wait_Ticks(WAIT *const wait, const uint8_t ticks)
{
    memset(wait, 0, sizeof(*wait));
    wait->kind = WAIT_TICKS;
    wait->threshold = ticks;
    wait->since = m_VSync.ticks;
}

bool Wait_Ready(WAIT *const wait)
{
    switch (wait->kind) {
    case WAIT_READY:
        return true;
    case WAIT_DELAY:
        return m_VSync.count1 >= wait->threshold;
    case WAIT_COUNTER:
        return m_VSync.count1 != wait->count;
    case WAIT_EDGE:
        return m_VSync.edges != wait->edge;
    case WAIT_TICKS:
        return m_VSync.ticks - wait->since >= wait->threshold;
    }
    return false;
}

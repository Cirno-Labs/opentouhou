#include "th05/wait.h"

#include <string.h>

static VSYNC_CLOCK m_Clock;
static VSYNC_COUNTERS m_VSync;
const VSYNC_COUNTERS *const g_WaitVSync = &m_VSync;

// Host ticks since the application began.
static uint64_t m_Ticks;
// The program has installed its VSync handler.
static bool m_Installed;

void Wait_BeginApplication(void)
{
    memset(&m_Clock, 0, sizeof(m_Clock));
    memset(&m_VSync, 0, sizeof(m_VSync));
    m_Ticks = 0;
    m_Installed = false;
}

void Wait_BeginProgram(void)
{
    m_VSync.count1 = m_VSync.count2 = 0;
    m_Installed = true;
}

void Wait_EndProgram(void)
{
    m_Installed = false;
}

bool Wait_HostTick(void)
{
    m_Ticks++;
    return VSync_Advance(&m_Clock);
}

bool Wait_HandlerInstalled(void)
{
    return m_Installed;
}

void Wait_VSync(void)
{
    m_VSync.edges++;
    if (!m_Installed) {
        return;
    }
    m_VSync.count1 = (uint16_t)(m_VSync.count1 + 1u);
    m_VSync.count2 = (uint16_t)(m_VSync.count2 + 1u);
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
    VSyncWait_Begin(wait, m_VSync.edges);
}

bool Wait_EdgeReady(const VSYNC_WAIT *const wait)
{
    return VSyncWait_IsReady(wait, m_VSync.edges);
}

uint16_t Wait_Count2(void)
{
    return m_VSync.count2;
}

uint64_t Wait_HostTicks(void)
{
    return m_Ticks;
}

void Wait_Delay(WAIT *const wait, const uint16_t frames)
{
    memset(wait, 0, sizeof(*wait));
    wait->kind = WAIT_DELAY;
    wait->frames = frames;
    Wait_ResetFrame();
}

void Wait_Edge(WAIT *const wait)
{
    memset(wait, 0, sizeof(*wait));
    wait->kind = m_Installed ? WAIT_COUNTER : WAIT_EDGE;
    wait->count = m_VSync.count1;
    Wait_BeginEdge(&wait->edge);
}

void Wait_Ticks(WAIT *const wait, const uint8_t ticks)
{
    memset(wait, 0, sizeof(*wait));
    wait->kind = WAIT_TICKS;
    wait->ticks = ticks;
    wait->since = m_Ticks;
}

bool Wait_Ready(WAIT *const wait)
{
    switch (wait->kind) {
    case WAIT_READY:
        return true;
    case WAIT_DELAY:
        return m_VSync.count1 >= wait->frames;
    case WAIT_COUNTER:
        return m_VSync.count1 != wait->count;
    case WAIT_EDGE:
        return Wait_EdgeReady(&wait->edge);
    case WAIT_TICKS:
        return m_Ticks - wait->since >= wait->ticks;
    }
    return false;
}

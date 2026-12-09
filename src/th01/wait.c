#include "th01/wait.h"

#include "th01/display/video.h"

#include "pc98/vsync.h"

#include <string.h>

static VSYNC_CLOCK m_Clock;
static VSYNC_COUNTERS m_VSync;
const VSYNC_COUNTERS *const g_WaitVSync = &m_VSync;

// Host ticks since the application began.
static uint64_t m_Ticks;
static bool m_Masked;
static bool m_TickEdge;

void Wait_BeginApplication(void)
{
    memset(&m_Clock, 0, sizeof(m_Clock));
    memset(&m_VSync, 0, sizeof(m_VSync));
    m_Ticks = 0;
    m_Masked = false;
    m_TickEdge = false;
}

void Wait_BeginProgram(void)
{
    m_VSync.count1 = 1;
    m_VSync.count2 = 1;
    m_Masked = false;
}

bool Wait_HostTick(void)
{
    m_Ticks++;
    m_TickEdge = false;
    return VSync_Advance(&m_Clock);
}

bool Wait_TickEdge(void)
{
    return m_TickEdge;
}

void Wait_VSync(void)
{
    if (!m_Masked) {
        m_VSync.count1 = (uint16_t)(m_VSync.count1 + 1u);
        m_VSync.count2 = (uint16_t)(m_VSync.count2 + 1u);
    }
    m_VSync.edges++;
    m_TickEdge = true;
}

void Wait_Mask(const bool masked)
{
    m_Masked = masked;
}

void Wait_ResetFrame(void)
{
    m_VSync.count1 = 0;
}

uint16_t Wait_Frames(void)
{
    return m_VSync.count1;
}

uint64_t Wait_HostTicks(void)
{
    return m_Ticks;
}

void Wait_BeginEdge(VSYNC_WAIT *const wait)
{
    VSyncWait_Begin(wait, m_VSync.edges);
}

bool Wait_EdgeReady(const VSYNC_WAIT *const wait)
{
    return VSyncWait_IsReady(wait, m_VSync.edges);
}

bool Wait_DelayReady(const uint16_t frames)
{
    if (m_VSync.count1 < frames) {
        return false;
    }
    m_VSync.count1 = 0;
    return true;
}

void Wait_Delay(WAIT *const wait, const uint16_t frames)
{
    wait->kind = WAIT_DELAY;
    wait->frames = frames;
}

void Wait_Scroll(WAIT *const wait, const int16_t line)
{
    wait->kind = WAIT_SCROLL;
    wait->scroll = line;
    Wait_BeginEdge(&wait->edge);
}

void Wait_Ticks(WAIT *const wait, const uint8_t ticks)
{
    wait->kind = WAIT_TICKS;
    wait->since = m_Ticks;
    wait->ticks = ticks;
}

bool Wait_Ready(WAIT *const wait)
{
    switch (wait->kind) {
    case WAIT_READY:
        return true;
    case WAIT_DELAY:
        if (!Wait_DelayReady(wait->frames)) {
            return false;
        }
        break;
    case WAIT_SCROLL:
        if (!Wait_EdgeReady(&wait->edge)) {
            return false;
        }
        Video_SetScroll(wait->scroll);
        break;
    case WAIT_TICKS:
        if (m_Ticks - wait->since < wait->ticks) {
            return false;
        }
        break;
    }
    wait->kind = WAIT_READY;
    return true;
}

bool Wait_Idle(const WAIT *const wait)
{
    return wait->kind == WAIT_READY;
}

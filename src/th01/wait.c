#include "th01/wait.h"

#include "th01/display/video.h"

#include "core/base/assert.h"
#include "pc98/vsync.h"

#include <string.h>

static VSYNC_CLOCK m_Clock;
static VSYNC_COUNTERS m_VSync;
const VSYNC_COUNTERS *const g_WaitVSync = &m_VSync;

static bool m_Masked;

void Wait_BeginApplication(void)
{
    memset(&m_Clock, 0, sizeof(m_Clock));
    memset(&m_VSync, 0, sizeof(m_VSync));
    m_Masked = false;
}

void Wait_BeginProgram(void)
{
    m_VSync.count1 = 1;
    m_VSync.count2 = 1;
    m_Masked = false;
}

bool Wait_HostTick(void)
{
    return VSync_Advance(&m_Clock);
}

void Wait_VSync(void)
{
    if (!m_Masked) {
        m_VSync.count1 = (uint16_t)(m_VSync.count1 + 1u);
        m_VSync.count2 = (uint16_t)(m_VSync.count2 + 1u);
    }
    m_VSync.edges++;
}

void Wait_Mask(const bool masked)
{
    m_Masked = masked;
}

void Wait_ResetFrame(void)
{
    m_VSync.count1 = 0;
}

void Wait_BeginEdge(VSYNC_WAIT *const wait)
{
    wait->edge = m_VSync.edges;
}

bool Wait_EdgeReady(const VSYNC_WAIT *const wait)
{
    return wait->edge != m_VSync.edges;
}

bool Wait_DelayReady(const uint16_t frames)
{
    if (m_VSync.count1 < frames) {
        return false;
    }
    m_VSync.count1 = 0;
    return true;
}

bool Wait_Delay(WAIT *const wait, const uint16_t frames)
{
    if (Wait_DelayReady(frames)) {
        return true;
    }
    wait->kind = WAIT_DELAY;
    wait->frames = frames;
    return false;
}

bool Wait_Scroll(WAIT *const wait, const int16_t line)
{
    wait->kind = WAIT_SCROLL;
    wait->scroll = line;
    Wait_BeginEdge(&wait->edge);
    return false;
}

bool Wait_Ticks(WAIT *const wait, const uint64_t now, const uint8_t ticks)
{
    wait->kind = WAIT_TICKS;
    wait->since = now;
    wait->ticks = ticks;
    if (now - wait->since < ticks) {
        return false;
    }
    wait->kind = WAIT_IDLE;
    return true;
}

bool Wait_Ready(WAIT *const wait, const uint64_t now)
{
    switch (wait->kind) {
    case WAIT_IDLE:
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
        ASSERT(now >= wait->since);
        if (now - wait->since < wait->ticks) {
            return false;
        }
        break;
    }
    wait->kind = WAIT_IDLE;
    return true;
}

bool Wait_Idle(const WAIT *const wait)
{
    return wait->kind == WAIT_IDLE;
}

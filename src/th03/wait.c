#include "th03/wait.h"

#include "pc98/vsync.h"

#include <string.h>

static VSYNC_CLOCK m_Clock;
static VSYNC_COUNTERS m_VSync;

const VSYNC_COUNTERS *const g_WaitVSync = &m_VSync;

void Wait_BeginApplication(void)
{
    memset(&m_Clock, 0, sizeof(m_Clock));
    memset(&m_VSync, 0, sizeof(m_VSync));
}

void Wait_BeginProgram(void)
{
    m_VSync.count1 = m_VSync.count2 = 0;
}

bool Wait_HostTick(void)
{
    return VSync_Advance(&m_Clock);
}

void Wait_VSync(void)
{
    m_VSync.edges++;
    m_VSync.count1 = (uint16_t)(m_VSync.count1 + 1u);
    m_VSync.count2 = (uint16_t)(m_VSync.count2 + 1u);
}

void Wait_ResetFrame(void)
{
    m_VSync.count1 = 0;
}

void Wait_Cancel(WAIT *const wait)
{
    memset(wait, 0, sizeof(*wait));
}

void Wait_Delay(WAIT *const wait, const uint16_t frames)
{
    Wait_Cancel(wait);
    wait->kind = WAIT_DELAY;
    wait->frames = frames;
    Wait_ResetFrame();
}

void Wait_Key(WAIT *const wait)
{
    Wait_Delay(wait, 0);
    wait->kind = WAIT_KEY;
}

void Wait_Measure(
    WAIT *const wait, const uint16_t measure, const bool music,
    const uint16_t fallback_frames)
{
    if (music) {
        Wait_Cancel(wait);
    } else {
        Wait_Delay(wait, fallback_frames);
    }
    wait->kind = WAIT_MEASURE;
    wait->measure = measure;
    wait->music = music;
}

bool Wait_Ready(WAIT *const wait, const bool key, const uint16_t measure)
{
    switch (wait->kind) {
    case WAIT_READY:
        return true;
    case WAIT_DELAY:
        return m_VSync.count1 >= wait->frames;
    case WAIT_KEY:
        if (wait->sampled && m_VSync.count1 == 0) {
            return false;
        }
        wait->sampled = true;
        if (!wait->released && !key) {
            wait->released = true;
        } else if (wait->released && key) {
            wait->kind = WAIT_READY;
            return true;
        }
        Wait_ResetFrame();
        return false;
    case WAIT_MEASURE:
        return m_VSync.count1 >= wait->frames
            && (!wait->music || measure >= wait->measure);
    }
    return false;
}

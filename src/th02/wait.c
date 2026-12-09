#include "th02/wait.h"

#include "core/base/assert.h"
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

void Wait_ResetFrame(void)
{
    m_VSync.count1 = 0;
}

void Wait_VSync(void)
{
    m_VSync.edges++;
    m_VSync.count1 = (uint16_t)(m_VSync.count1 + 1u);
    m_VSync.count2 = (uint16_t)(m_VSync.count2 + 1u);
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

static void M_Begin(WAIT *const wait, const WAIT_KIND kind)
{
    memset(wait, 0, sizeof(*wait));
    wait->kind = kind;
}

static void M_Frames(WAIT *const wait, const uint16_t frames)
{
    wait->frames = frames;
    m_VSync.count1 = 0;
}

static void M_BeginKey(WAIT *const wait, const bool key)
{
    M_Begin(wait, WAIT_KEY);
    wait->key_frames_left = 2;
    wait->key_pending = key;
}

static bool M_Key(WAIT *const wait, const bool key)
{
    if (wait->key_phase == WAIT_KEY_DONE) {
        return true;
    }
    while (wait->key_frames < 2 && wait->key_frames < m_VSync.count1) {
        wait->key_frames++;
        if (Wait_StepKey(wait, key)) {
            return true;
        }
    }
    if (wait->key_frames == 2) {
        wait->key_frames = 0;
        M_Frames(wait, 2);
    }
    return false;
}

void Wait_Cancel(WAIT *const wait)
{
    wait->kind = WAIT_READY;
}

void Wait_Delay(WAIT *const wait, const uint16_t frames)
{
    M_Begin(wait, WAIT_DELAY);
    M_Frames(wait, frames);
}

void Wait_Edge(WAIT *const wait)
{
    M_Begin(wait, WAIT_COUNTER);
    wait->count = m_VSync.count1;
}

void Wait_Key(WAIT *const wait, const bool key)
{
    M_BeginKey(wait, key);
    M_Frames(wait, 2);
}

void Wait_KeyFrames(WAIT *const wait, const bool key)
{
    M_BeginKey(wait, key);
}

bool Wait_StepKey(WAIT *const wait, const bool key)
{
    ASSERT(
        wait->key_phase >= WAIT_KEY_RELEASE
        && wait->key_phase <= WAIT_KEY_DONE);
    if (wait->key_phase == WAIT_KEY_DONE) {
        return true;
    }
    ASSERT(wait->key_frames_left == 1 || wait->key_frames_left == 2);
    wait->key_frames_left--;
    if (wait->key_frames_left != 0) {
        return false;
    }
    const bool held = key;
    if (wait->key_phase == WAIT_KEY_RELEASE) {
        if (!wait->key_pending && !held) {
            wait->key_phase = WAIT_KEY_PRESS;
        }
    } else if (wait->key_pending || held) {
        wait->key_phase = WAIT_KEY_DONE;
        wait->key_pending = false;
        return true;
    }
    wait->key_frames_left = 2;
    wait->key_pending = held;
    return false;
}

void Wait_Fade(
    WAIT *const wait, const PALETTE_FADE_KIND kind, const int16_t speed)
{
    M_Begin(wait, WAIT_FADE);
    Palette_BeginFade(&wait->fade, kind, speed);
    wait->count = m_VSync.count1;
}

void Wait_Measure(
    WAIT *const wait, const uint16_t measure, const bool music,
    const uint16_t fallback_frames)
{
    M_Begin(wait, WAIT_MEASURE);
    wait->measure = measure;
    wait->music = music;
    M_Frames(wait, music ? 1 : fallback_frames);
}

static bool M_Ready(WAIT *const wait, const bool key, const uint16_t measure)
{
    switch (wait->kind) {
    case WAIT_READY:
        return true;
    case WAIT_DELAY:
        return m_VSync.count1 >= wait->frames;
    case WAIT_COUNTER:
        return m_VSync.count1 != wait->count;
    case WAIT_KEY:
        return M_Key(wait, key);
    case WAIT_FADE:
        if (m_VSync.count1 == wait->count) {
            return false;
        }
        if (Palette_FadeVSync(&wait->fade)) {
            return true;
        }
        wait->count = m_VSync.count1;
        return false;
    case WAIT_MEASURE:
        if (m_VSync.count1 < wait->frames) {
            return false;
        }
        if (wait->music && measure < wait->measure) {
            M_Frames(wait, 1);
            return false;
        }
        wait->kind = WAIT_DELAY;
        return true;
    }
    return false;
}

bool Wait_Ready(WAIT *const wait)
{
    return M_Ready(wait, false, 0);
}

bool Wait_KeyReady(WAIT *const wait, const bool key)
{
    return M_Ready(wait, key, 0);
}

bool Wait_MeasureReady(WAIT *const wait, const uint16_t measure)
{
    return M_Ready(wait, false, measure);
}

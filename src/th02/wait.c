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

static void M_Begin(WAIT *const wait, const WAIT_KIND kind)
{
    memset(wait, 0, sizeof(*wait));
    wait->kind = kind;
}

static void M_Frames(WAIT *const wait, const uint16_t frames)
{
    wait->count = frames;
    m_VSync.count1 = 0;
}

static void M_BeginKey(WAIT *const wait, const INPUT_SAMPLE *const input)
{
    M_Begin(wait, WAIT_KEY);
    wait->key_frames_left = 2;
    wait->key_pending = Input_HasWaitKey(input);
}

static bool M_Key(WAIT *const wait, const INPUT_SAMPLE *const input)
{
    if (wait->key_phase == WAIT_KEY_DONE) {
        return true;
    }
    while (wait->key_frames < 2 && wait->key_frames < m_VSync.count1) {
        wait->key_frames++;
        if (Wait_StepKey(wait, input)) {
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
    M_Begin(wait, WAIT_EDGE);
    wait->count = m_VSync.count1;
}

void Wait_Key(WAIT *const wait, const INPUT_SAMPLE *const input)
{
    M_BeginKey(wait, input);
    M_Frames(wait, 2);
}

void Wait_KeyFrames(WAIT *const wait, const INPUT_SAMPLE *const input)
{
    M_BeginKey(wait, input);
}

bool Wait_StepKey(WAIT *const wait, const INPUT_SAMPLE *const input)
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
    const bool held = Input_HasWaitKey(input);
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

void Wait_Measure(WAIT *const wait, const uint16_t measure, const bool music)
{
    M_Begin(wait, WAIT_MEASURE);
    wait->measure = measure;
    wait->music = music;
    M_Frames(wait, music ? 1 : 100);
}

bool Wait_Ready(
    WAIT *const wait, const INPUT_SAMPLE *const input, const uint16_t measure)
{
    switch (wait->kind) {
    case WAIT_READY:
        return true;
    case WAIT_DELAY:
        return m_VSync.count1 >= wait->count;
    case WAIT_EDGE:
        return m_VSync.count1 != wait->count;
    case WAIT_KEY:
        return M_Key(wait, input);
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
        if (m_VSync.count1 < wait->count) {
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

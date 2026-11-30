#include "th03/wait.h"

#include <string.h>

void Wait_BeginApplication(WAIT_CLOCK *const clock)
{
    memset(clock, 0, sizeof(*clock));
}

void Wait_BeginProgram(WAIT_CLOCK *const clock)
{
    clock->count1 = clock->count2 = 0;
}

bool Wait_HostTick(WAIT_CLOCK *const clock)
{
    return VSync_Advance(&clock->phase);
}

void Wait_VSync(WAIT_CLOCK *const clock)
{
    clock->edges++;
    clock->count1 = (uint16_t)(clock->count1 + 1u);
    clock->count2 = (uint16_t)(clock->count2 + 1u);
}

void Wait_ResetFrame(WAIT_CLOCK *const clock)
{
    clock->count1 = 0;
}

void Wait_Cancel(WAIT *const wait)
{
    memset(wait, 0, sizeof(*wait));
}

void Wait_Delay(
    WAIT *const wait, WAIT_CLOCK *const clock, const uint16_t frames)
{
    Wait_Cancel(wait);
    wait->kind = WAIT_DELAY;
    wait->frames = frames;
    Wait_ResetFrame(clock);
}

void Wait_Key(WAIT *const wait, WAIT_CLOCK *const clock)
{
    Wait_Delay(wait, clock, 0);
    wait->kind = WAIT_KEY;
}

void Wait_Measure(
    WAIT *const wait, WAIT_CLOCK *const clock, const uint16_t measure,
    const bool music, const uint16_t fallback_frames)
{
    if (music) {
        Wait_Cancel(wait);
    } else {
        Wait_Delay(wait, clock, fallback_frames);
    }
    wait->kind = WAIT_MEASURE;
    wait->measure = measure;
    wait->music = music;
}

bool Wait_Ready(
    WAIT *const wait, WAIT_CLOCK *const clock, const bool key,
    const uint16_t measure)
{
    switch (wait->kind) {
    case WAIT_READY:
        return true;
    case WAIT_DELAY:
        return clock->count1 >= wait->frames;
    case WAIT_KEY:
        if (wait->sampled && clock->count1 == 0) {
            return false;
        }
        wait->sampled = true;
        if (!wait->released && !key) {
            wait->released = true;
        } else if (wait->released && key) {
            wait->kind = WAIT_READY;
            return true;
        }
        Wait_ResetFrame(clock);
        return false;
    case WAIT_MEASURE:
        return clock->count1 >= wait->frames
            && (!wait->music || measure >= wait->measure);
    }
    return false;
}

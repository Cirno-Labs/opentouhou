#include "th10/frame_timer.h"

static bool M_IsFullSpeed(const float speed)
{
    return speed > 0.99f && speed < 1.01f;
}

void FrameTimer_Reset(FRAME_TIMER *const timer)
{
    timer->current = 0;
    timer->elapsed = 0.0f;
    timer->previous = -1;
}

void FrameTimer_Set(FRAME_TIMER *const timer, const int32_t frame)
{
    timer->current = frame;
    timer->previous = frame - 1;
    timer->elapsed = (float)frame;
}

void FrameTimer_Tick(FRAME_TIMER *const timer, const float speed)
{
    timer->previous = timer->current;
    if (M_IsFullSpeed(speed)) {
        timer->current++;
        timer->elapsed += 1.0f;
    } else {
        timer->elapsed += speed;
        timer->current = (int32_t)timer->elapsed;
    }
}

void FrameTimer_Advance(
    FRAME_TIMER *const timer, const float delta, const float speed)
{
    timer->previous = timer->current;
    if (M_IsFullSpeed(speed)) {
        timer->elapsed += delta;
    } else {
        timer->elapsed += delta * speed;
    }
    timer->current = (int32_t)timer->elapsed;
}

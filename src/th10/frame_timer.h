#pragma once

#include <stdint.h>

// Counts frames as one float total, as the original's FrameTimer, where
// stg/timer keeps an int count plus a fraction. `current` is the whole
// part, `previous` the count before the last tick or set.
typedef struct {
    int32_t previous;
    int32_t current;
    float elapsed;
} FRAME_TIMER;

// Starts counting from 0, with no previous count (-1).
void FrameTimer_Reset(FRAME_TIMER *timer);

// Sets the count to frame, with frame - 1 as the previous count.
void FrameTimer_Set(FRAME_TIMER *timer, int32_t frame);

// Advances by one frame at speed: by exactly 1 between 0.99 and 1.01, by
// speed otherwise.
void FrameTimer_Tick(FRAME_TIMER *timer, float speed);

// Adds delta frames, scaled by speed unless speed is between 0.99 and 1.01.
void FrameTimer_Advance(FRAME_TIMER *timer, float delta, float speed);

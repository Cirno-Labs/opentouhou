#pragma once

#include "core/base/types.h"

// Raised for a new stage's uint16_t time, which a subscriber may change.
#define STAGE_TIMER_EVENT_START "stage_timer/start"

typedef enum {
    STAGE_TIMER_IDLE,
    STAGE_TIMER_WAIT_HURRY,
    STAGE_TIMER_WAIT_UP,
} STAGE_TIMER_PHASE;

// The stage time and the hurry state after it runs out.
typedef struct {
    uint16_t time;
    uint16_t frames_since_hurry;
    uint8_t hurry_cycle;
    STAGE_TIMER_PHASE phase;
} STAGE_TIMER;

extern const STAGE_TIMER *const g_StageTimer;

// Clears the stage time and hurry history for a new gameplay run.
void StageTimer_Init(void);

// Redraws the HUD, first setting the stage time while timer_initialized is
// false.
void StageTimer_Redraw(
    bool first_stage, bool timer_initialized, int16_t route, int16_t bombs,
    uint32_t score, int16_t combo);

// Counts the time down by two. At zero it shows HARRY UP and then rains
// pellets. Returns false while a delay is pending.
bool StageTimer_TickAndPut(void);

// Adds 200 to the time, or 1000 once it ran out.
void StageTimer_ExtendAndPut(void);

#pragma once

#include "core/base/types.h"

typedef enum {
    OVERLAY_NONE,
    OVERLAY_ENTER,
    OVERLAY_LEAVE,
    OVERLAY_TITLES,
    OVERLAY_BOSS_TITLES,
} OVERLAY_KIND;

typedef enum {
    OVERLAY_NO_EVENT,
    OVERLAY_START_TITLES,
    OVERLAY_START_DEMO,
} OVERLAY_EVENT;

typedef enum {
    DEPARTURE_ORDINARY,
    DEPARTURE_FINAL,
    DEPARTURE_EXTRA_FINAL,
} DEPARTURE_ROUTE;

typedef enum {
    DEPARTURE_IDLE,
    DEPARTURE_RUNNING,
    DEPARTURE_DIALOGUE,
    DEPARTURE_DELAY,
    DEPARTURE_RESUMING_DIALOGUE,
    DEPARTURE_RESUMING_DELAY,
    DEPARTURE_ENDED,
} DEPARTURE_STATE;

typedef enum {
    TRANSITION_CONTINUE,
    TRANSITION_DIALOGUE,
    TRANSITION_BONUS,
    TRANSITION_ALL_CLEAR,
    TRANSITION_FADE,
    TRANSITION_NEXT_STAGE,
    TRANSITION_END_GAME,
    TRANSITION_END_EXTRA,
} TRANSITION_EVENT;

typedef struct {
    OVERLAY_KIND overlay;
    uint8_t overlay_time;
    DEPARTURE_ROUTE route;
    DEPARTURE_STATE departure;
    int16_t departure_frame;
} TRANSITION;

typedef struct {
    TRANSITION_EVENT event;
    int16_t tone;
    bool set_tone;
    bool add_graze;
    bool reset_homing;
} TRANSITION_STEP;

extern const TRANSITION *const g_Transition;

void Transition_Begin(void);
void Transition_End(void);
void Transition_SetOverlay(OVERLAY_KIND kind);

// Shares the entry clock, leaving it at 72 after entry completes.
void Transition_StartLeave(void);

// Updates TRAM once per admitted frame. Demo completion writes the original
// nine-glyph yellow blinking marker; ordinary completion starts titles.
OVERLAY_EVENT Transition_UpdateOverlay(bool demo);

// Begins an already selected departure. Boss/campaign dispatch owns Stage 5
// bad endings and Mugetsu's handoff, before selecting these clock routes.
void Transition_BeginDeparture(DEPARTURE_ROUTE route);

// Returns owned-state operations for gameplay to apply in order. Tone and
// graze precede dialogue; a blocked call repeats neither. FADE means the
// song fade at speed 10; NEXT_STAGE includes the following one-frame wait.
// End events return before incrementing the clock or resetting homing.
TRANSITION_STEP Transition_UpdateDeparture(void);

// Resumes after dialogue or the next-stage wait returns. The next update
// finishes the suspended frame. Extra's dialogue return keeps homing.
void Transition_ResumeDeparture(void);

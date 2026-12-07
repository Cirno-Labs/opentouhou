#pragma once

#include "th04/assets/loaders/fonts.h"
#include "th04/assets/loaders/sprites.h"
#include "th04/session.h"

#include "core/vfs.h"

typedef struct {
    DISSOLVE_MASKS masks;
    FONTS_TEXT stage_titles[8];
    FONTS_TEXT bgm_titles[17];
    FONTS_TEXT blank_row;
    uint8_t stage_widths[8];
    uint8_t bgm_widths[17];
} TRANSITION_ASSETS;

typedef enum {
    TRANSITION_POPUP_HISCORE,
    TRANSITION_POPUP_EXTEND,
    TRANSITION_POPUP_BONUS,
    TRANSITION_POPUP_FULL_POWER,
} TRANSITION_POPUP;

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

// Reads 2048 bytes from TXT.BB and 1024 from TXT2.BB in the main namespace,
// allowing trailing data. Resolves compiled title text once. Leaves out
// empty on failure and releases partial allocations.
RESULT Transition_Load(
    VFS *files, const TEXT_FONT *font, const ALLOCATOR *allocator,
    TRANSITION_ASSETS *out);
void Transition_Free(TRANSITION_ASSETS *assets, const ALLOCATOR *allocator);

void Transition_Begin(void);
void Transition_End(void);

// Borrows assets until replacement or End, before Free. Selects entry and
// disables the popup while retaining all process clocks and popup payload.
void Transition_StartStage(
    const TRANSITION_ASSETS *assets, STAGE stage, CHARACTER character);

// Replaces the foreground overlay without resetting its clocks.
void Transition_StartBossTitle(uint8_t bgm_title);
void Transition_StopOverlay(void);

void Transition_ClearText(void);
void Transition_CoverText(void);

// Shares the entry clock, leaving it at 72 after entry completes.
void Transition_StartLeave(void);

// Updates TRAM once per admitted frame. Demo completion writes the original
// nine-glyph yellow blinking marker; ordinary completion starts titles.
// Uses the current background scroll line for title masks when active.
OVERLAY_EVENT Transition_UpdateOverlay(bool demo, bool scroll_active);

// Invalidates title rows at the original tile-invalidation point.
void Transition_InvalidateTitles(void);

// Activates the requested popup without restarting its clock.
void Transition_ShowPopup(TRANSITION_POPUP popup);
void Transition_SetBonus(uint32_t points);

// Updates the popup separately, after the foreground overlay. New requests
// from the later score update wait until the following foreground pass.
void Transition_UpdatePopup(void);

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

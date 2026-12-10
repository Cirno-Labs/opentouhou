#pragma once

#include "th05/assets/loaders/font_assets.h"
#include "th05/assets/loaders/scripts.h"
#include "th05/assets/loaders/sprite_assets.h"
#include "th05/session.h"

#include "core/vfs.h"

// Runs the text overlays of the playfield: the fades into and out of a
// stage, the stage and song titles with their dissolve, the popups at the
// top of the playfield and the clock of a stage's departure after its
// boss falls.

// Holds the dissolve cels, the blank playfield row and the song titles of
// Stage 4's survivors, Mai's and Yuki's, loaded once.
typedef struct {
    DISSOLVE_MASKS masks;
    FONTS_TEXT blank_row;
    FONTS_TEXT survivor_songs[2];
    uint8_t survivor_song_widths[2];
} TRANSITION_ASSETS;

// Holds one stage's titles from its STD script, with their widths in
// half-width text columns.
typedef struct {
    FONTS_TEXT stage;
    FONTS_TEXT stage_song;
    FONTS_TEXT boss_song;
    uint8_t stage_width;
    uint8_t stage_song_width;
    uint8_t boss_song_width;
} TRANSITION_TITLES;

// Names the popups, in the original's order.
typedef enum {
    TRANSITION_POPUP_HISCORE,
    TRANSITION_POPUP_EXTEND,
    TRANSITION_POPUP_BONUS,
    TRANSITION_POPUP_FULL_POWER,
    TRANSITION_POPUP_DREAM_MAX,
} TRANSITION_POPUP;

// Names the foreground overlay that runs.
typedef enum {
    OVERLAY_NONE,
    OVERLAY_ENTER,
    OVERLAY_LEAVE,
    OVERLAY_TITLES,
    OVERLAY_BOSS_TITLES,
} OVERLAY_KIND;

// Reports what the end of the entry fade starts.
typedef enum {
    OVERLAY_NO_EVENT,
    OVERLAY_START_TITLES,
    OVERLAY_START_DEMO,
} OVERLAY_EVENT;

// Selects how a stage's departure ends: the next stage, the ending after
// Stage 6, or the ending after the Extra Stage.
typedef enum {
    DEPARTURE_ORDINARY,
    DEPARTURE_FINAL,
    DEPARTURE_EXTRA_FINAL,
} DEPARTURE_ROUTE;

// Names the states of the departure clock.
typedef enum {
    DEPARTURE_IDLE,
    DEPARTURE_RUNNING,
    DEPARTURE_DIALOGUE,
    DEPARTURE_DELAY,
    DEPARTURE_RESUMING_DIALOGUE,
    DEPARTURE_RESUMING_DELAY,
    DEPARTURE_ENDED,
} DEPARTURE_STATE;

// Names the operation that a departure frame asks gameplay to run.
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

// Holds the state that other modules read.
typedef struct {
    OVERLAY_KIND overlay;
    uint8_t overlay_time;
    DEPARTURE_ROUTE route;
    DEPARTURE_STATE departure;
    int16_t departure_frame;
} TRANSITION;

// Holds the operations of one departure frame, in the order gameplay
// applies them: tone, graze, score commit, stage score, then the event.
typedef struct {
    TRANSITION_EVENT event;
    int16_t tone;
    bool set_tone;
    bool add_graze;
    bool commit_score;
    bool record_stage_score;
    bool reset_homing;
} TRANSITION_STEP;

extern const TRANSITION *const g_Transition;

// Reads 2048 bytes from TXT1.BB and 1024 from TXT2.BB in the main
// namespace, allowing trailing data, and resolves the blank row. The
// allocator keeps all storage, including partial loads.
RESULT Transition_Load(
    VFS *files, const TEXT_FONT *font, const ALLOCATOR *allocator,
    TRANSITION_ASSETS *out);

// Resolves the three titles of a stage script. The allocator keeps all
// storage, including partial loads.
RESULT Transition_LoadTitles(
    const STAGE_SCRIPT *script, const TEXT_FONT *font,
    const ALLOCATOR *allocator, TRANSITION_TITLES *out);

// Starts the overlay state with the entry fade selected.
void Transition_Begin(void);

// Stops the overlays and forgets the borrowed assets.
void Transition_End(void);

// Borrows assets and titles until replacement or End. Selects entry and
// disables the popup while retaining all process clocks and popup payload.
void Transition_StartStage(
    const TRANSITION_ASSETS *assets, const TRANSITION_TITLES *titles,
    STAGE stage);

// Shows the boss song title. Replaces the foreground overlay without
// resetting its clocks.
void Transition_StartBossTitle(void);

// Shows the song title of Stage 4's survivor, Mai's or Yuki's, as the boss
// song from now on, as StartBossTitle does.
void Transition_StartSurvivorTitle(bool yuki);

// Stops the foreground overlay.
void Transition_StopOverlay(void);

// Fills the playfield's text cells with white spaces.
void Transition_ClearText(void);

// Fills the playfield's text cells with reversed black spaces, which hide
// the graphics below them.
void Transition_CoverText(void);

// Starts the fade out of the stage. Shares the entry clock, leaving it at
// 72 after entry completes.
void Transition_StartLeave(void);

// Updates TRAM once per admitted frame. Demo completion writes the
// nine-glyph yellow blinking marker; ordinary completion starts titles.
// The Extra demo shows its titles, so it passes demo as false. Uses the
// current background scroll line for title masks when active.
OVERLAY_EVENT Transition_UpdateOverlay(bool demo, bool scroll_active);

// Invalidates title rows at the original tile-invalidation point.
void Transition_InvalidateTitles(void);

// Activates the requested popup without restarting its clock.
void Transition_ShowPopup(TRANSITION_POPUP popup);

// Sets the points that the bonus popup shows.
void Transition_SetBonus(uint32_t points);

// Updates the popup separately, after the foreground overlay. New requests
// from the later score update wait until the following foreground pass.
void Transition_UpdatePopup(void);

// Begins an already selected departure on the boss's first frame after the
// explosion, which is departure frame 1. Boss dispatch selects the route.
void Transition_BeginDeparture(DEPARTURE_ROUTE route);

// Returns the operations for gameplay to apply in order. Frame 0 only
// sets the tone; frame 1 adds the graze and starts dialogue, except after
// Stage 6. A blocked call repeats neither. FADE means the song fade at
// speed 10; NEXT_STAGE includes the following one-frame wait. End events
// return before incrementing the clock or resetting homing.
TRANSITION_STEP Transition_UpdateDeparture(void);

// Resumes after dialogue or the next-stage wait returns. The next update
// finishes the suspended frame.
void Transition_ResumeDeparture(void);

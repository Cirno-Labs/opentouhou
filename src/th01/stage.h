#pragma once

// The current stage of the run: score, frame, boss, the card combo and
// flip cycle, and the flags that carry a stage clear into the next stage.
// Gameplay, the bosses and the route select change it through the verbs;
// the stage time belongs to timer.c (g_StageTimer).

#include "th01/assets/loaders/pellet_assets.h"
#include "th01/bosses/boss.h"
#include "th01/display/text.h"
#include "th01/player.h"
#include "th01/player/shots.h"
#include "th01/stage_objects.h"

typedef enum {
    STAGE_PELLET_1_AIMED = 12,
    STAGE_PELLET_2_SPREAD_WIDE_AIMED = 21,
    STAGE_PELLET_3_SPREAD_WIDE_AIMED = 23,
    STAGE_PELLET_4_SPREAD_WIDE_AIMED = 25,
    STAGE_PELLET_5_SPREAD_WIDE_AIMED = 27,
    STAGE_PELLET_1_RANDOM_NARROW_AIMED = 29,
} STAGE_PELLET_GROUP;

typedef struct {
    uint32_t score;
    uint32_t frame;
    BOSS boss;
    int16_t combo;
    int16_t maximum_combo;
    uint8_t flip_cycle;
    bool cleared;
    // True until the first stage transition of the session.
    bool first_stage;
    bool timer_initialized;
    bool game_cleared;
} STAGE_STATE;

typedef struct {
    bool active;
    bool waiting;
    bool boss;
} STAGE_ORB_COMPOSITE;

extern const STAGE_STATE *const g_Stage;

// Zeroes the stage for a new world, with first_stage set.
void Stage_Init(void);

// Starts a run's gameplay with the session score. Draw flip_cycle once per
// gameplay begin as MasterRng_Next(rng) % 60, not at each stage change.
void Stage_BeginRun(uint32_t score, uint8_t flip_cycle);

// Enters a stage with its boss, or BOSS_NONE.
void Stage_Enter(BOSS boss);

// Resets the stage frame and clears the boss when the stage is left.
void Stage_Leave(void);

// Zeroes the frame, the combo and the maximum combo when play is ready.
void Stage_Ready(void);

// Marks the timer as set for this stage and ends the first stage.
void Stage_StartFrames(void);

// Lets the next life set the time again for the stage.
void Stage_EndLife(void);

// Advances the stage frame counter by one.
void Stage_AdvanceFrame(void);

// Makes the next stage redraw the whole HUD, as the first one does.
void Stage_MarkFirstStage(void);

// Marks the stage as cleared.
void Stage_Clear(void);

// Moves on from a cleared stage; after a boss, the next one is drawn as a
// first stage.
void Stage_Advance(void);

// Marks the game as cleared after the final boss.
void Stage_FinishGame(void);

// Breaks the card combo.
void Stage_BreakCombo(void);

// Adds points to the score, wrapping in unsigned 32 bits.
void Stage_AddScore(uint32_t points);

// Validates all ten cached halfwidth score digits before simulation.
RESULT Stage_ValidateScoreFont(const GAME_TEXT_FONT *font);

// Hit-tests the cards against the Orb and bomb and starts their flips,
// updating score, combo and HUD. Cards are tested even inside portals.
void Stage_HitTestCards(void);

// Animates the cards and their score popups. Clearing the last card sets
// cleared and player.is_hit together, which means stage exit, not a miss.
void Stage_UpdateCards(const PTN *sprites, const GAME_TEXT_FONT *font);

// Updates bumpers, bars, turrets and portals; reset then clears them.
// Call with reset before abandoning a stage while the Orb is in a portal.
void Stage_UpdateObstacles(const PTN *sprites, bool reset);

// Zeroes the Orb composite state for a new world.
void StageOrb_Init(void);

// Runs the Orb composite through its frame delay: Begin moves the Orb,
// Resume continues when count1 is ready, then pellets_update and the cards.
// Keep the composite and its assets stable while suspended.
bool Stage_BeginOrbComposite(
    const PTN *sprites, const GAME_TEXT_FONT *font,
    const PELLET_ASSETS *pellet_assets);
bool Stage_ResumeOrbComposite(
    const PTN *sprites, const GAME_TEXT_FONT *font,
    const PELLET_ASSETS *pellet_assets);

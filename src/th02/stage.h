#pragma once

// The current stage: world state and scroll, the phases from scrolling
// through the boss fight to the clear, and the stage and music titles.
// gameplay.c runs the boss in the phases that it reads from g_Stage; the
// bosses set the world fields through the setters. Its tile and sprite
// assets and its eye backdrop belong to background.c and assets/sprites.c.

#include "th02/assets/loaders/scripts.h"
#include "th02/assets/loaders/sprites.h"
#include "th02/assets/loaders/stages.h"

typedef struct {
    uint32_t frame;
    uint32_t extra_boss_frames;
    uint16_t keys;
    int16_t midboss_row;
    uint8_t quit;
    uint8_t midboss_active;
    uint8_t progression;
    uint8_t slowdown;
} STAGE_WORLD;

typedef enum {
    STAGE_PHASE_SCROLL,
    STAGE_PHASE_ENTER,
    STAGE_PHASE_FIGHT,
    STAGE_PHASE_LEAVE,
    STAGE_PHASE_DONE,
} STAGE_PHASE;

typedef struct {
    STAGE_WORLD world;
    STAGE_PHASE phase;
    uint8_t index;
    bool reduce_effects;
} STAGE_STATE;

extern const STAGE_STATE *const g_Stage;

// Clears the stage state, once per run.
void Stage_Init(void);

// Begins stage 0..5: clears world and scroll, sets slowdown 1, the scroll
// rules and the midboss row, resets the hazards but keeps their payloads,
// and starts the titles, keeping titles bound until the stage ends. Demos
// show no music title.
void Stage_Begin(
    const STAGE_TITLE_ASSETS *titles, uint8_t stage, bool demo,
    bool reduce_effects);

// Sets the sensed input keys.
void Stage_SetKeys(uint16_t keys);

// Sets the slowdown frame count the next vsync wait reads.
void Stage_SetSlowdown(uint8_t frames);

// Sets the midboss trigger row.
void Stage_SetMidbossRow(int16_t row);

// Restarts the world frame counter.
void Stage_RestartFrames(void);

// Counts one more frame spent fighting the extra boss.
void Stage_CountExtraBossFrame(void);

// Requests the stage quit.
void Stage_Quit(void);

// Clears a pending stage quit.
void Stage_ClearQuit(void);

// Sets whether the midboss is active.
void Stage_SetMidbossActive(bool active);

// Advances the world frame counter by one.
void Stage_AdvanceFrame(void);

// Moves from SCROLL to ENTER once the scroll reaches the end of the map:
// sets progression 1, stops stage 3's weather and blacks
// out color 0 on stage 2.
void Stage_EnterBoss(void);

// Moves from ENTER to FIGHT once the boss is in: removes the enemies,
// stops their updates and stops tile cycling.
void Stage_FightBoss(void);

// Sets the progression from the boss result, or zero outside the fight.
void Stage_SetProgression(uint8_t progression);

// Moves from FIGHT to LEAVE once progression reaches 2, blacking out color
// 0 on stage 2.
void Stage_LeaveBoss(void);

// Moves from LEAVE to DONE once the defeat dialogue ends.
void Stage_ClearBoss(void);

// Invalidates enemies while stage scrolling or entrance dialogue is active.
void Stage_InvalidateEnemies(void);

// Updates the stage effects at their selected position before tile drawing.
void Stage_UpdateEffects(void);

// Updates enemies while stage scrolling or entrance dialogue is active.
void Stage_UpdateEnemies(
    const STAGE_DATA *data, const PATTERN_BANK *patterns, uint8_t rank);

// Shows a blinking gaiji label instead of a stage banner in demos.
void Stage_RevealTitle(void);

// Clears a normal banner once at world frame 160, retaining demo banners.
void Stage_UpdateTitle(uint32_t frame);

// Draws the music title at timer 1 and clears it at 160.
void Stage_UpdateMusicTitle(void);

// Restarts the music title timer for the boss theme.
void Stage_BeginBossTitle(void);

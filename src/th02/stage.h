#pragma once

// The current stage: world state and scroll, the boss-fight flow from
// entry to defeat, and the stage and music titles. Its tile and sprite
// assets and its eye backdrop belong to background.c and assets/sprites.c.

#include "th02/assets/scripts.h"
#include "th02/assets/sprites.h"
#include "th02/assets/stages.h"
#include "th02/background.h"
#include "th02/bosses/boss.h"

typedef struct {
    uint32_t frame;
    uint32_t extra_boss_frames;
    uint16_t keys;
    uint16_t vsync_count;
    int16_t midboss_row;
    uint8_t quit;
    uint8_t midboss_active;
    uint8_t progression;
    uint8_t slowdown;
} STAGE_WORLD;

typedef struct {
    STAGE_WORLD world;
    STAGE_SCROLL scroll;
    uint8_t index;
    bool reduce_effects;
} STAGE_STATE;

extern const STAGE_STATE *const g_Stage;

typedef enum {
    STAGE_FLOW_WAIT,
    STAGE_FLOW_RUNNING,
    STAGE_FLOW_CLEARED,
    STAGE_FLOW_BOSS_STARTED,
} STAGE_FLOW_RESULT;

// Clears the stage state, once per run.
void Stage_Init(void);

// Begins a stage, resetting hazards and effects but keeping weather,
// particle records and hazard payloads.
void Stage_Begin(uint8_t stage, bool reduce_effects);

// Clears world and scroll for a new stage.
void Stage_Reset(void);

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

// Sets the vsync frame count carried between waits.
void Stage_SetVSyncCount(uint16_t count);

// Clears the pending row-change flag.
void Stage_ClearRowChange(void);

// Sets whether the midboss is active.
void Stage_SetMidbossActive(bool active);

// Advances the world frame counter by one.
void Stage_AdvanceFrame(void);

// Sets the boss fight progression.
void Stage_SetProgression(uint8_t progression);

// Zeros the scroll line and address; talk resets them at stage entry.
void Stage_ResetScrollPosition(void);

// Sets the front and back pages to 1 and 0; gameplay resets them at stage
// entry.
void Stage_ResetPages(void);

// Sets the scroll rules and clears progression at stage entry.
void Stage_BeginFlow(uint8_t stage, bool reduce_effects);

// Enters the boss after the page swap; returns BOSS_STARTED once when the
// entrance completes.
STAGE_FLOW_RESULT Stage_EnterBoss(
    PATTERN_BANK *patterns, const BOSS_ASSETS *assets, const BOSS_MUSIC *music,
    const TH02_SESSION *session, const TH02_INPUT *input);

void Stage_InvalidateBoss(uint8_t stage, bool reduce_effects);

// Invalidates enemies while stage scrolling or entrance dialogue is active.
void Stage_InvalidateEnemies(void);

// Updates the stage effects at their selected position before tile drawing.
void Stage_UpdateEffects(void);

// Updates enemies while stage scrolling or entrance dialogue is active.
void Stage_UpdateEnemies(
    const STAGE_DATA *data, const PATTERN_BANK *patterns, uint8_t rank);

// Runs one boss frame during the fight, setting progression from its
// result; WAIT suspends the stage.
STAGE_FLOW_RESULT Stage_UpdateBoss(
    PATTERN_BANK *patterns, const BOSS_ASSETS *assets, const BOSS_MUSIC *music,
    TH02_SESSION *session, const TH02_INPUT *input);

// Runs the defeat dialogue once, before the stage bonus.
STAGE_FLOW_RESULT Stage_EndBoss(
    PATTERN_BANK *patterns, const BOSS_ASSETS *assets, const BOSS_MUSIC *music,
    const TH02_SESSION *session, const TH02_INPUT *input);

// Starts the titles of stage 0..5, keeping assets bound until the stage
// ends; demos show no music title.
void Stage_BeginTitle(
    const STAGE_TITLE_ASSETS *assets, uint8_t stage, bool demo);

// Shows a blinking gaiji label instead of a stage banner in demos.
void Stage_RevealTitle(void);

// Clears a normal banner once at world frame 160, retaining demo banners.
void Stage_UpdateTitle(uint32_t frame);

// Draws the music title at timer 1 and clears it at 160.
void Stage_UpdateMusicTitle(void);

// Restarts the music title timer for the boss theme.
void Stage_BeginBossTitle(void);

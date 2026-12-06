#pragma once

#include "th01/settings.h"

// Raised when a new run starts from the opening, after its session begins;
// data is the SESSION, which a subscriber may change.
#define PROGRAM_EVENT_START "program/start"

#define SESSION_HISTORY_COUNT 4

typedef enum {
    SESSION_ROUTE_MAKAI,
    SESSION_ROUTE_JIGOKU,
} SESSION_ROUTE;

typedef enum {
    SESSION_END_NONE,
    SESSION_END_MAKAI,
    SESSION_END_JIGOKU,
} SESSION_END;

typedef enum {
    SESSION_START,
    SESSION_CONTINUE,
} SESSION_BEGIN;

typedef struct {
    SETTINGS settings;
    uint32_t score;
    uint32_t highest_score;
    uint32_t frame_rand;
    // Retains the last life-exit checkpoint for the ending RNG seed.
    uint32_t exit_rand;
    // High score list leader and live HUD maximum; highest_score tracks the
    // run.
    uint32_t table_high_score;
    uint32_t high_score;
    int32_t continues_total;
    int32_t bonus_per_stage[SESSION_HISTORY_COUNT];
    uint16_t continues_per_group[SESSION_HISTORY_COUNT];
    uint16_t point_value;
    int16_t stage_id;
    int16_t lives;
    // The life count that survives a Continue or a program switch.
    int8_t resident_lives;
    int16_t bombs;
    int16_t pellet_speed;
    uint8_t route;
    SESSION_END ending;
} SESSION;

extern const SESSION *const g_Session;

// Zeroes the session.
void Session_Init(void);

// Starts a credit with the current settings and the frame_rand that the
// opening counted. Start clears run history; Continue keeps stage, route
// and histories but clears score. Call Session_Init once before the first
// Start.
void Session_Begin(SESSION_BEGIN begin, const SETTINGS *settings);

// Maps the current stage and route to one of seven cached stage groups.
// Requires a normal stage ID in 0..19 and route in 0..1.
uint8_t Session_GetStageGroup(void);

// Stores the score, the bombs and the pellet speed of the run.
void Session_Store(uint32_t score, int16_t bombs, int16_t pellet_speed);

// Counts one Continue for the run and for the group of the stage.
void Session_CountContinue(void);

// Stores the current lives as the resident lives.
void Session_StoreResidentLives(void);

// Sets the resident lives to the starting lives of the settings.
void Session_ResetResidentLives(void);

// Prepares the stage restart after Continue: clears the point value, sets
// the pellet speed and restores the lives from the resident lives.
void Session_Restart(int16_t pellet_speed);

// Counts one Continue, raises the highest score to score and clears the
// score.
void Session_Continue(uint32_t score);

// Clears the score, the highest score and the Continue counts.
void Session_ClearHistory(void);

// Clears the ending and returns to the first stage.
void Session_ClearProgress(void);

// Raises PROGRAM_EVENT_START with the session.
void Session_Announce(void);

// Sets the route that the player chose after stage 5.
void Session_ChooseRoute(uint8_t route);

// Sets frame_rand to seed, as the opening starts.
void Session_Reseed(uint32_t seed);

// Counts a frame of the opening or the run into frame_rand, wrapping at
// 2^32.
void Session_AdvanceFrame(void);

// Keeps frame_rand as the seed of the ending.
void Session_KeepExitRand(void);

void Session_AdvanceStage(void);
void Session_LoseLife(void);
void Session_AddLife(void);

// Raises the highest score of the run to score if it is higher.
void Session_RaiseHighest(uint32_t score);

// Raises the high score that the HUD shows to score if it is higher.
void Session_RaiseHighScore(uint32_t score);

// Sets the leader of the difficulty's high score list.
void Session_SetTableHighScore(uint32_t score);

// Shows the leader of the high score list as the high score.
void Session_ShowTableHighScore(void);

// Raises the point value by 1000 below 10000 and by 10000 above, up to
// 65530.
void Session_RaisePointValue(void);
void Session_ClearPointValue(void);

// Stores the bonus of one stage of the scene.
void Session_StoreStageBonus(int32_t stage, int32_t bonus);

// Stores the Continue total as the count of one stage group.
void Session_StoreGroupContinues(int32_t group);

// Sets the ending from the route after the final boss.
void Session_FinishStory(void);

#pragma once

#include "core/base/result.h"

#include <stdint.h>

// Runs stage setup, demo timing and pause gating, and drives the session's
// score counting each frame.

// Holds the state of the game being played.
typedef struct {
    int32_t stage_frames;

    struct {
        bool playing; // neither menu is open
        int32_t demo_frames;
        int32_t demo_fade_frame; // the calc on which the demo fades out
        char replay_path[0x200];
    } mode;

} GAME_MANAGER;

extern const GAME_MANAGER *const g_GameManager;

// Sets the game manager up as the game starts: zeroed, with game time
// unfrozen and the playfield reset.
void GameManager_Reset(void);

// Adds the update element (priority 4).
// Resets the stage frame count, advances the stage number and starts
// the stage. Unless the stage before was cleared, also initializes a
// new game. Returns failure when setup fails.
RESULT GameManager_Register(void);

// Removes the update element and the gameplay modules, releases the enemy
// scripts and ends the replay stage.
void GameManager_Remove(void);

// Sets the replay that the next game in replay mode plays.
void GameManager_SetReplay(const char *path);

// Sets the demo replay at path up for the next game and starts counting
// its calcs. The demo fades out on calc fade_frame and returns to the title
// 120 calcs later.
void GameManager_StartDemo(const char *path, int32_t fade_frame);

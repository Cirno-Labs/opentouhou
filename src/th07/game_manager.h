#pragma once

#include "th07/saves.h"

#include "core/base/result.h"

#include <stdint.h>

// Runs stage setup, demo timing, pause gating and the calcs that slow
// playback and slow mode drop, and drives the session's score counting
// each frame.

// Holds the state of the game being played.
typedef struct {
    int32_t stage_frames;

    struct {
        bool playing; // neither menu is open
        int32_t demo_frames;
        int32_t demo_fade_frame; // the calc on which the demo fades out
        char replay_path[0x200];
        // Set on a calc that slow mode drops. The next calc adds its
        // buttons to those of the dropped calc.
        bool calc_dropped;
        uint32_t drop_frames; // counts the calcs of slow playback and slow mode
    } mode;

} GAME_MANAGER;

extern const GAME_MANAGER *const g_GameManager;

// Sets the game manager up as the game starts: zeroed, with the
// playfield reset.
void GameManager_Reset(void);

// Adds the update element (priority 2).
// Adding resets the game speed to 1, advances the stage number and
// starts the stage. Unless the stage before was cleared, also
// initializes a new game, with the random numbers that the original's
// checksum setup draws. Returns failure when setup fails.
RESULT GameManager_Register(void);

// Removes the update element and the gameplay modules, releases the enemy
// scripts and ends the replay stage. Caps the score at 999,999,999 tens
// and shows it in full.
void GameManager_Remove(void);

// Sets the replay that the next game in replay mode plays.
void GameManager_SetReplay(const char *path);

// Sets the demo replay at path up for the next game and starts counting
// its calcs. The demo fades out on calc fade_frame and returns to the title
// 120 calcs later.
void GameManager_StartDemo(const char *path, int32_t fade_frame);

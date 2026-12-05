#pragma once

#include "core/base/result.h"

#include <stdint.h>

// Runs stage setup, demo timing and pause gating, and drives the session's
// score counting each frame.

// Holds the state of the game being played.
typedef struct {
    int32_t stage_frames;

    struct {
        uint8_t paused; // 0, 1 while the pause menu opens, 2 while it is open
        bool in_continue_menu; // open, or opens at the start of the next calc
        bool playing; // neither menu is open
        int32_t demo_frames;
        char replay_path[0x200];
    } mode;

} GAME_MANAGER;

extern GAME_MANAGER g_GameManager;

// Sets gm up for a new game: zeroed, unfrozen, with the playfield reset.
void GameManager_Reset(GAME_MANAGER *gm);

// Adds the update element (priority 4) and draw element (priority 2).
// Resets the stage frame count, advances the stage number and starts
// the stage. Unless the stage before was cleared, also initializes a
// new game. Returns failure when setup fails.
RESULT GameManager_Register(void);

// Removes both elements and the gameplay modules, releases the enemy
// scripts and ends the replay stage.
void GameManager_Remove(void);

#pragma once

#include "th07/saves.h"

#include "core/base/result.h"

#include <stdint.h>

// Runs stage setup, pause gating, demo timing and the calcs that slow
// playback and slow mode drop, and drives the session's score counting
// each frame. Unported modules have explicit stand-ins. The depth clear
// and the loading screen come with their presentation modules.

// Holds the state of the game being played.
typedef struct {
    int32_t stage_frames;

    struct {
        uint8_t paused; // 0, 1 while the pause menu opens, 2 while it is open
        bool in_continue_menu; // open, or opens at the start of the next calc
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

extern GAME_MANAGER g_GameManager;

// Sets gm up as the game starts: zeroed, with the playfield reset.
void GameManager_Reset(GAME_MANAGER *gm);

// Adds the update element (priority 2) and draw element (priority 2).
// Adding resets the game speed to 1, advances the stage number and
// starts the stage. Unless the stage before was cleared, also
// initializes a new game, with the random numbers that the original's
// checksum setup draws. Returns failure when setup fails.
RESULT GameManager_Register(void);

// Removes both elements and the gameplay modules, releases the enemy
// scripts and ends the replay stage. Caps the score at 999,999,999 tens
// and shows it in full.
void GameManager_Remove(void);

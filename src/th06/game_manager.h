#pragma once

#include "th06/saves.h"

#include "core/base/result.h"

#include <stdint.h>

// Runs stage setup, demo timing and pause gating, and drives the session's
// score counting each frame.

// Holds the state of the game being played.
typedef struct {
    int32_t stage_frames;

    struct {
        uint8_t paused; // 0, 1 while the pause menu opens, 2 while it is open
        bool in_continue_menu;
        bool playing; // neither menu is open
        bool next_stage; // a stage ends or begins as the next of the game
        int32_t demo_frames;
        char replay_path[0x200];
    } mode;

    struct {
        SPELL_CARD_RECORD spell_cards[64];
        CLEAR_RECORD clears[4];
        PRACTICE_RECORD practice[4][6][4];
    } records;
} GAME_MANAGER;

extern GAME_MANAGER g_GameManager;

// Sets gm up for a new game: zeroed, unfrozen, with the playfield reset.
void GameManager_Reset(GAME_MANAGER *gm);

// Returns whether shot of character opens the Extra stage: a clear of
// Normal, Hard or Lunatic without continues. A clear of Easy and a clear
// with continues do not count.
bool GameManager_IsExtraUnlocked(int32_t character, int32_t shot);

// Returns whether any shot of any character opens the Extra stage.
bool GameManager_IsAnyExtraUnlocked(void);

// Adds the update element (priority 4) and draw element (priority 2).
// Resets the stage frame count, advances the stage number and starts
// the stage. Outside mode.next_stage, also initializes a new game.
// Returns failure when setup fails.
RESULT GameManager_Register(void);

// Removes both elements and the gameplay modules, releases the enemy
// scripts and ends the replay stage.
void GameManager_Remove(void);

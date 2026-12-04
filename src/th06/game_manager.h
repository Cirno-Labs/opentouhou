#pragma once

#include "th06/anm.h"
#include "th06/saves.h"

#include "core/base/result.h"
#include "core/math/vec.h"

#include <stdint.h>

// Runs stage setup, demo timing and pause gating, and drives the session's
// score counting each frame. Camera calculations run headless.

// A rectangle in play-area pixels.
typedef struct {
    float x;
    float y;
    float width;
    float height;
} PLAY_RECT;

// Holds the state of the game being played.
typedef struct {
    int32_t stage_frames;

    struct {
        bool frozen; // an enemy script stops the gameplay timers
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

    // The play area moves while ScreenEffect_Shake runs, and gameplay
    // reads it then too: the respawn position, GameManager_IsInPlayArea.
    PLAY_RECT play_area;
    PLAY_RECT player_area; // where the player may move

    struct {
        float distance;
        float offset_x;
        float offset_y;
        float zoom;
        VIEWPORT viewport;
        MAT4 view;
        MAT4 projection;
    } camera;
} GAME_MANAGER;

extern GAME_MANAGER g_GameManager;

// Sets gm up for a new game: zeroed, with the play area at 32, 16,
// 384 x 448.
void GameManager_Reset(GAME_MANAGER *gm);

// Returns whether a box centered at x, y lies at least partly inside the
// play area.
bool GameManager_IsInPlayArea(float x, float y, float width, float height);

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

// Sets the camera matrices from camera.viewport, offset and zoom, with
// the far plane at 10000 + extra_far. Updates camera.distance.
void GameManager_SetUpCamera(float extra_far);

// Sets the camera matrices without offset or zoom.
void GameManager_SetUpFixedCamera(float extra_far);

// Returns the current gameplay camera without changing its state.
ANM_DRAW GameManager_GetDrawContext(void);

// Returns screen coordinates clipped and depth-mapped by the camera viewport.
ANM_DRAW GameManager_GetScreenDrawContext(void);

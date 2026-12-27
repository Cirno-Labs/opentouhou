#pragma once

#include "core/base/result.h"

#include <stdint.h>

// Holds what the menus over a stopped scene share, from pause.anm: their
// sprites, the copy of the play area behind them, and the cursor with its
// input delay and exit timer. One menu shows at a time.

typedef enum {
    RESULT_MENU_PAUSE, // resume, retry, quit
    RESULT_MENU_FAILED, // retry, quit, save replay
    RESULT_MENU_CLEARED, // retry, next scene, return, save replay
    // The menus over a scene that a replay plays.
    RESULT_MENU_PAUSE_PLAYBACK, // resume, replay, end
    RESULT_MENU_FAILED_PLAYBACK, // replay, end
    RESULT_MENU_CLEARED_PLAYBACK, // replay, end
} RESULT_MENU_KIND;

// The frames that a menu shows after its choice before it acts.
#define RESULT_MENU_EXIT_FRAMES 8

// Loads pause.anm and clears the menus' sprites, which stay from one menu
// to the next until ResultMenu_Remove.
RESULT ResultMenu_Load(void);

// Removes pause.anm and the sprites.
void ResultMenu_Remove(void);

// Opens the menu of kind with count choices and the cursor on current: the
// game runs at full speed while it shows, ResultMenu_MakeCopy copies the
// play area into pause.anm's first texture, and the copy's and the title's
// sprites start.
void ResultMenu_Open(RESULT_MENU_KIND kind, int32_t current, int32_t count);

// Shows the menu of kind again over the copy that ResultMenu_Open made,
// as the save replay screens leave: its title starts again and the cursor
// is on current of count choices, with the input delay. The speed stays.
void ResultMenu_Reopen(RESULT_MENU_KIND kind, int32_t current, int32_t count);

// Gives the game back the speed that it had as the menu opened.
void ResultMenu_Close(void);

// Starts the sprite of the open menu's choice.
void ResultMenu_StartChoice(int32_t choice);

// Makes the cursor skip choice and dims its sprite.
void ResultMenu_DisableChoice(int32_t choice);

// Moves the cursor over the choices with up and down once the menu has
// shown for 10 frames, brightening the one under it. Returns whether the
// menu still ignores input.
bool ResultMenu_UpdateCursor(void);

// Puts the cursor on choice and starts the exit timer.
void ResultMenu_Choose(int32_t choice);

// Fades out the titles and the choices.
void ResultMenu_FadeOut(void);

// Fades out the titles, the choices and the copies of the play area.
void ResultMenu_FadeOutAll(void);

// Makes the copy that ResultMenu_Open asked for, from the frame drawn
// since.
void ResultMenu_MakeCopy(void);

// Steps the started sprites and the timer.
void ResultMenu_Step(void);

// Draws the started sprites.
void ResultMenu_Draw(void);

// Returns the choice under the cursor.
int32_t ResultMenu_GetChoice(void);

// Returns the frames since the menu opened or since its choice.
int32_t ResultMenu_GetFrames(void);

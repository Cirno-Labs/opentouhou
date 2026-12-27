#pragma once

#include "th095/anm.h"
#include "th095/frame_timer.h"

#include "core/base/result.h"

#include <stdint.h>

// Holds what the menus over a stopped scene share, from pause.anm: their
// sprites, the copy of the play area behind them, and the cursor with its
// input delay and exit timer. One menu shows at a time.

// Holds pause.anm.
#define RESULT_MENU_ANM_SLOT 10

// pause.anm's scripts, one per VM: the copies of the play area, then the
// menus' titles and choices in their cursor order.
typedef enum {
    RESULT_MENU_VM_PAUSE_CAPTURE = 0,
    RESULT_MENU_VM_FAILED_CAPTURE = 1,
    RESULT_MENU_VM_CLEARED_CAPTURE = 2,
    RESULT_MENU_VM_PAUSE_TITLE = 3,
    RESULT_MENU_VM_PAUSE_RESUME = 4, // then retry and quit
    RESULT_MENU_VM_FAILED_TITLE = 7,
    RESULT_MENU_VM_FAILED_RETRY = 8, // then quit and save replay
    RESULT_MENU_VM_CLEARED_TITLE = 11,
    RESULT_MENU_VM_CLEARED_RETRY = 12, // then next scene, return, save replay
    RESULT_MENU_VM_COUNT = 21,
} RESULT_MENU_VM;

// The frames that a menu shows after its choice before it acts.
#define RESULT_MENU_EXIT_FRAMES 8

#define RESULT_MENU_NO_DISABLED -1

typedef struct {
    int32_t current;
    int32_t previous;
    int32_t count;
    int32_t disabled; // a choice the cursor skips, or RESULT_MENU_NO_DISABLED
} RESULT_MENU_CURSOR;

typedef struct {
    ANM_VM vms[RESULT_MENU_VM_COUNT];
    bool started[RESULT_MENU_VM_COUNT];
    // Counts the frames since the menu opened or since its choice.
    FRAME_TIMER timer;
    RESULT_MENU_CURSOR cursor;
} RESULT_MENU;

extern const RESULT_MENU *const g_ResultMenu;

// Loads pause.anm and clears the menus' sprites, which stay from one menu
// to the next until ResultMenu_Remove.
RESULT ResultMenu_Load(void);

// Removes pause.anm and the sprites.
void ResultMenu_Remove(void);

// Opens a menu of count choices with the cursor on current: the game runs
// at full speed while it shows, ResultMenu_MakeCopy copies the play area
// into pause.anm's first texture, and the copy's and the title's VMs
// start.
void ResultMenu_Open(
    RESULT_MENU_VM capture, RESULT_MENU_VM title, int32_t current,
    int32_t count);

// Gives the game back the speed that it had as the menu opened.
void ResultMenu_Close(void);

// Starts the VM of vm's script.
void ResultMenu_StartVm(RESULT_MENU_VM vm);

// Makes the cursor skip the choice from first and dims its sprite.
void ResultMenu_DisableChoice(RESULT_MENU_VM first, int32_t choice);

// Moves the cursor over the choices from first with up and down once the
// menu has shown for 10 frames, brightening the one under it. Returns
// whether the menu still ignores input.
bool ResultMenu_UpdateCursor(RESULT_MENU_VM first);

// Puts the cursor on choice and starts the exit timer.
void ResultMenu_Choose(int32_t choice);

// Fades out the VMs from first.
void ResultMenu_FadeOutFrom(RESULT_MENU_VM first);

// Makes the copy that ResultMenu_Open asked for, from the frame drawn
// since.
void ResultMenu_MakeCopy(void);

// Steps the started VMs and the timer.
void ResultMenu_Step(void);

// Draws the started VMs.
void ResultMenu_Draw(void);

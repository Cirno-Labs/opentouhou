#pragma once

#include "th095/anm.h"
#include "th095/frame_timer.h"

#include "core/math/vec.h"

#include <stdint.h>

// Holds the state that the title and the scenes pushed over it share: the
// screen, its phase and timer, the cursor and its way back, and
// title.anm's sprites by script.

// The ANM slots of title.anm and title_v.anm.
#define MENU_ANM_SLOT 11
#define MENU_V_ANM_SLOT 12

// Counts the title.anm scripts whose sprites the menus keep.
#define MENU_SCRIPT_COUNT 154

// Bounds the cursor's way back.
#define MENU_CURSOR_DEPTH 16

// Names title.anm's scripts that more than one screen uses.
typedef enum : int32_t {
    MENU_SCRIPT_LOGO = 0x19,
    MENU_SCRIPT_SUBTITLE = 0x1a,
    MENU_SCRIPT_COPYRIGHT = 0x1b,
    MENU_SCRIPT_STREAK = 0x1c,
    MENU_SCRIPT_GRAIN_TOP = 0x64,
    MENU_SCRIPT_GRAIN_BOTTOM = 0x65,
    // Each background is two sprites side by side, the right one following
    // the left.
    MENU_SCRIPT_BACKGROUND_LEFT = 0x66,
    MENU_SCRIPT_BACKGROUND_RIGHT = 0x67,
    MENU_SCRIPT_SUBMENU_LEFT = 0x68,
    MENU_SCRIPT_SUBMENU_RIGHT = 0x69,
} MENU_SCRIPT;

// title.anm's texture that the help pages and the music room's tune names
// are written into.
#define MENU_CONTENT_TEXTURE ANM_SLOT_TEXTURE(MENU_ANM_SLOT, 13)

// Names the screens, by the scene that runs them.
typedef enum : int32_t {
    MENU_SCREEN_ENTER = 0,
    MENU_SCREEN_MAIN = 1,
    MENU_SCREEN_SELECT = 2,
    MENU_SCREEN_REPLAYS = 3,
    MENU_SCREEN_LEAVE = 4,
    MENU_SCREEN_LAUNCH_STAGE = 5,
    MENU_SCREEN_LAUNCH_REPLAY = 6,
    MENU_SCREEN_OPTIONS = 7,
    MENU_SCREEN_MUSIC_ROOM = 8,
    MENU_SCREEN_HELP = 9,
} MENU_SCREEN;

// Holds a cursor over count entries and the selections and counts of the
// menus it came from.
typedef struct {
    int32_t selection;
    int32_t previous; // the selection before this calc's moves
    int32_t count;
    int32_t way_back_selection[MENU_CURSOR_DEPTH];
    int32_t way_back_count[MENU_CURSOR_DEPTH];
    int32_t depth;
} MENU_CURSOR;

typedef struct {
    MENU_SCREEN screen;
    int32_t phase;
    FRAME_TIMER timer; // counts the calcs of the phase
    // Counts the calcs since the title began: a streak rises every 5, and
    // the option menu previews the sound effects' volume every 40.
    FRAME_TIMER title_timer;
    MENU_CURSOR cursor;
    ANM_ID sprites[MENU_SCRIPT_COUNT]; // by title.anm script
    ANM_ID version; // title_v.anm's sprite
} MENU;

extern const MENU *const g_Menu;

// Clears the screen, the timers, the cursor and the sprites, as the title
// begins.
void Menu_Clear(void);

// Shows screen from its first phase, with the timer at 0.
void Menu_SetScreen(MENU_SCREEN screen);

// Goes to phase of the screen, with the timer at 0.
void Menu_SetPhase(int32_t phase);

// Sets the timer of the phase to calc.
void Menu_SetTimer(int32_t calc);

// Goes to phase of the screen and keeps the timer.
void Menu_ContinuePhase(int32_t phase);

// Ends the calc of the screen that ran, as the last step of the title's
// calc: puts each right half of a background beside its left half, in its
// color, starts a streak every 5 calcs of the title timer and steps both
// timers at the game speed.
void Menu_EndScreen(void);

// Starts title.anm's script on a new sprite and keeps it under that
// script, in place of the sprite that it kept before.
void Menu_Spawn(int32_t script);

// Like Menu_Spawn, with the sprite at pos on the screen.
void Menu_SpawnAt(int32_t script, VEC3 pos);

// Starts title_v.anm's version sprite.
void Menu_SpawnVersion(void);

// Removes the sprite of script at once.
void Menu_Remove(int32_t script);

// Returns the VM of script's sprite, or nullptr when it ended.
ANM_VM *Menu_Find(int32_t script);

// Sends interrupt to the sprite of script.
void Menu_Interrupt(int32_t script, int16_t interrupt);

// Sends interrupt to title_v.anm's version sprite.
void Menu_InterruptVersion(int16_t interrupt);

// Opens the background, the heading of script and the dimmed logos of a
// menu over the title.
void Menu_EnterSubmenu(int32_t heading);

// Takes the title's background and logos back from a menu over the title,
// and ends its heading of script.
void Menu_LeaveSubmenu(int32_t heading);

// Sets the count of entries.
void Menu_SetCount(int32_t count);

// Puts the cursor on entry, held between 0 and the last entry.
void Menu_Select(int32_t entry);

// Moves the cursor by delta entries, wrapping at the ends.
void Menu_MoveCursorBy(int32_t delta);

// Moves the cursor one entry back while up repeats and one forward while
// down repeats, and returns whether it moved.
bool Menu_MoveCursor(void);

// Like Menu_MoveCursor, on presses only.
bool Menu_MoveCursorOnPress(void);

// Keeps the selection and count on the way back.
void Menu_Push(void);

// Takes the selection and count back from the way back.
void Menu_Pop(void);

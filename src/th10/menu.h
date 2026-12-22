#pragma once

#include "th10/anm.h"
#include "th10/frame_timer.h"

#include <stdint.h>

// Holds the state that the title and the scenes pushed over it share: the
// screen, its phase and timer, the cursor and its way back, and
// title.anm's sprites by script.

// The ANM slots of title.anm and title_v.anm.
#define MENU_ANM_SLOT 0x19
#define MENU_V_ANM_SLOT 0x1a

// Counts title.anm's scripts, which name the menu's sprites.
#define MENU_SCRIPT_COUNT 195

// Bounds the cursor's way back and its disabled entries.
#define MENU_CURSOR_DEPTH 16

// Names the screens. Each scene runs the screens of its own menus.
typedef enum : int32_t {
    MENU_SCREEN_ENTER = 0,
    MENU_SCREEN_OPENING = 1,
    MENU_SCREEN_MAIN = 2,
    MENU_SCREEN_LEAVE = 3,
    MENU_SCREEN_OPTIONS = 4,
    MENU_SCREEN_KEY_CONFIG = 5,
    MENU_SCREEN_DIFFICULTY = 6,
    MENU_SCREEN_CHARACTER = 7,
    MENU_SCREEN_SHOT_TYPE = 8,
    MENU_SCREEN_PRACTICE_STAGE = 9,
    MENU_SCREEN_LAUNCH_REPLAY = 10,
    MENU_SCREEN_SPELL_RECORD = 11,
    MENU_SCREEN_REPLAYS = 12,
    MENU_SCREEN_LAUNCH_STAGE = 13,
    MENU_SCREEN_MUSIC_ROOM = 14,
    MENU_SCREEN_NAME_ENTRY = 15,
    MENU_SCREEN_REPLAY_SAVE = 16,
} MENU_SCREEN;

// Holds a cursor over count entries, the entries it skips and the
// selections and counts of the menus it came from.
typedef struct {
    int32_t selection;
    int32_t previous; // the selection before this calc's moves
    int32_t count;
    int32_t way_back_selection[MENU_CURSOR_DEPTH];
    int32_t way_back_count[MENU_CURSOR_DEPTH];
    int32_t depth;
    int32_t disabled[MENU_CURSOR_DEPTH];
    int32_t disabled_count;
    // Stops at the ends, where it otherwise moves past an end to the other
    // one. The name entry sets it, and it stays set for every later menu.
    bool clamp;
} MENU_CURSOR;

typedef struct {
    MENU_SCREEN screen;
    int32_t phase;
    FRAME_TIMER timer; // counts the calcs of the phase
    MENU_CURSOR cursor;
    ANM_ID sprites[MENU_SCRIPT_COUNT]; // by title.anm script
    // The difficulty before Extra replaced it, which leaving Extra's
    // select restores.
    int32_t saved_difficulty;
    // A screen ran in this calc, so the title's own update skips it.
    bool ran;
} MENU;

extern const MENU *const g_Menu;

// Clears the screen, the cursor and the sprites, as the title begins.
void Menu_Clear(void);

// Allows the next screen to run, at the start of a calc.
void Menu_BeginCalc(void);

// Shows screen from its first phase, with the timer at 0.
void Menu_SetScreen(MENU_SCREEN screen);

// Goes to phase of the screen, with the timer at 0.
void Menu_SetPhase(int32_t phase);

// Steps the timer at the game speed and marks that a screen ran, at the
// end of each screen's calc.
void Menu_EndScreen(void);

void Menu_SaveDifficulty(int32_t difficulty);

// Starts title.anm's script on a new sprite in the title's layer and keeps
// it under that script.
void Menu_Spawn(int32_t script);

// Returns whether the sprite of script still runs.
bool Menu_IsShown(int32_t script);

// Sends interrupt to the sprite of script and its children.
void Menu_Interrupt(int32_t script, int16_t interrupt);

// Like Menu_Interrupt, and steps each at once.
void Menu_InterruptNow(int32_t script, int16_t interrupt);

// Ends the sprite of script with interrupt 1 and forgets it.
void Menu_Release(int32_t script);

// Returns the VM that runs title.anm's script child among the sprite of
// script and its children, or nullptr.
ANM_VM *Menu_FindChild(int32_t script, int32_t child);

// Sets the count of entries.
void Menu_SetCount(int32_t count);

// Puts the cursor on entry, or on the last one past the count.
void Menu_Select(int32_t entry);

// Makes the cursor skip entry until the next push or pop.
void Menu_Disable(int32_t entry);

void Menu_SetClamp(bool clamp);

// Moves the cursor by delta entries, past the disabled ones, wrapping or
// stopping at the ends.
void Menu_MoveCursorBy(int32_t delta);

// Moves the cursor one entry back while up repeats and one forward while
// down repeats, and returns whether it moved.
bool Menu_MoveCursor(void);

// Moves the cursor one entry back while left repeats and one forward while
// right repeats, and returns whether it moved.
bool Menu_MoveCursorLR(void);

// Keeps the selection and count on the way back, and allows every entry.
void Menu_Push(void);

// Takes the selection and count back from the way back, and allows every
// entry.
void Menu_Pop(void);
